#if defined(__riscv) && !defined(__riscv_flen) && __riscv_xlen == 32 && defined(__GNUC__) && !defined(__clang__)
// Newlib's RV32 jmp_buf is 304 B (sized for FP + 64-bit slots); __builtin_setjmp only needs 20 B
static void *out_of_memory[5];
#define OOM_SETJMP()  __builtin_setjmp(out_of_memory)
#define OOM_LONGJMP() __builtin_longjmp(out_of_memory, 1)
#else
#include <setjmp.h>
static jmp_buf out_of_memory;
#define OOM_SETJMP()  setjmp(out_of_memory)
#define OOM_LONGJMP() longjmp(out_of_memory, 1)
#endif
#include <string.h>

// Match wasm3's own build (firmware compiles wasm3 with -UDEBUG so DEBUG fields
// in M3Compilation/M3Function are absent there)
#undef DEBUG
#include "wasm3.h"
#include "m3_env.h"
#include "m3_validate.h"

#include "anim.h"
#include "arena.h"

// Three times what the most expensive built-in animation needs. A module that
// spends it all on the cheapest instructions keeps the CPU for about 2.7
// million instructions.
#define FUEL_PER_FRAME  (1000ull * M3_GAS_UNITS_PER_GAS)
#define FUEL_FOR_START  FUEL_PER_FRAME
#define MAX_MODULE_BYTES 4096
// Linear memory a module may declare, which takes a page size below 64 KB
#define MAX_MEMORY_BYTES 1024

// Built-in single-result block types normally allocated by m3_NewEnvironment().
// wasm3 only reads these nodes and prepends new ones in front of them, so they
// can live in flash instead of the arena.
#define RET_TYPE(name, prev, idx, rets, t) \
	static const M3FuncType name = { \
		.next = (IM3FuncType)(prev), \
		.numRets = (rets), \
		.canonicalIndex = (idx), \
		.types = { (t) }, \
	}

RET_TYPE(ret_none,      NULL,           0, 0, c_m3Type_none);
RET_TYPE(ret_i32,       &ret_none,      1, 1, c_m3Type_i32);
RET_TYPE(ret_i64,       &ret_i32,       2, 1, c_m3Type_i64);
RET_TYPE(ret_f32,       &ret_i64,       3, 1, c_m3Type_f32);
RET_TYPE(ret_f64,       &ret_f32,       4, 1, c_m3Type_f64);
RET_TYPE(ret_funcref,   &ret_f64,       5, 1, c_m3Type_funcref);
RET_TYPE(ret_externref, &ret_funcref,   6, 1, c_m3Type_externref);
RET_TYPE(ret_exnref,    &ret_externref, 7, 1, c_m3Type_exnref);
RET_TYPE(ret_contref,   &ret_exnref,    8, 1, c_m3Type_contref);

#undef RET_TYPE

static void init_environment(M3Environment *env)
{
	memset(env, 0, sizeof(*env));
	env->funcTypes = (IM3FuncType)&ret_contref;
	env->numFuncTypes = 9;
	env->retFuncTypes[c_m3Type_none]      = (IM3FuncType)&ret_none;
	env->retFuncTypes[c_m3Type_i32]       = (IM3FuncType)&ret_i32;
	env->retFuncTypes[c_m3Type_i64]       = (IM3FuncType)&ret_i64;
	env->retFuncTypes[c_m3Type_f32]       = (IM3FuncType)&ret_f32;
	env->retFuncTypes[c_m3Type_f64]       = (IM3FuncType)&ret_f64;
	env->retFuncTypes[c_m3Type_funcref]   = (IM3FuncType)&ret_funcref;
	env->retFuncTypes[c_m3Type_externref] = (IM3FuncType)&ret_externref;
	env->retFuncTypes[c_m3Type_exnref]    = (IM3FuncType)&ret_exnref;
	env->retFuncTypes[c_m3Type_contref]   = (IM3FuncType)&ret_contref;
}

static IM3Runtime runtime;
static IM3Function frame_fn;
static const uint16_t *front;
static uint16_t *back;
static uint32_t rand_state = 0x2545f491;
static uint32_t last_fuel;

static int on_display(uint32_t x, uint32_t y)
{
	return x < ANIM_COLS && y < ANIM_ROWS;
}

m3ApiRawFunction(host_set)
{
	m3ApiGetArg(uint32_t, x)
	m3ApiGetArg(uint32_t, y)
	m3ApiGetArg(uint32_t, on)
	if (on_display(x, y))
		back[x] = on ? back[x] | (1u << y) : back[x] & ~(1u << y);
	m3ApiSuccess();
}

m3ApiRawFunction(host_get)
{
	m3ApiReturnType(uint32_t)
	m3ApiGetArg(uint32_t, x)
	m3ApiGetArg(uint32_t, y)
	m3ApiReturn(on_display(x, y) ? (front[x] >> y) & 1 : 0);
}

m3ApiRawFunction(host_rand)
{
	m3ApiReturnType(uint32_t)
	// xorshift32
	rand_state ^= rand_state << 13;
	rand_state ^= rand_state >> 17;
	rand_state ^= rand_state << 5;
	m3ApiReturn(rand_state);
}

static const struct {
	const char *name;
	u8 rets;
	u8 args;
	M3RawCall fn;
} host_api[] = {
	{ "set",  0, 3, host_set },
	{ "get",  1, 2, host_get },
	{ "rand", 1, 0, host_rand },
};

static int match_i32_sig(IM3FuncType ft, u8 rets, u8 args)
{
	if (!ft || ft->numRets != rets || ft->numArgs != args)
		return 0;
	for (u16 i = 0; i < rets + args; i++)
		if (ft->types[i] != c_m3Type_i32)
			return 0;
	return 1;
}

// Match badge.* imports before m3_LoadModule so import strings can be freed
// and the trailing functions array compacted before code pages are allocated.
static M3Result match_host_imports(IM3Module module)
{
	for (u32 i = 0; i < module->numFunctions; i++) {
		M3Function *f = &module->functions[i];
		if (!f->import.moduleUtf8 || !f->import.fieldUtf8)
			continue;
		if (strcmp(f->import.moduleUtf8, "badge") != 0)
			continue;
		for (unsigned k = 0; k < sizeof(host_api) / sizeof(host_api[0]); k++) {
			if (strcmp(f->import.fieldUtf8, host_api[k].name) != 0)
				continue;
			if (!match_i32_sig(f->funcType, host_api[k].rets, host_api[k].args))
				return m3Err_functionSignatureMismatch;
			// Stash 1-based host_api index in constants (unused on imports)
			f->constants = (void *)(uintptr_t)(k + 1);
			break;
		}
	}
	return m3Err_none;
}

static M3Result bind_host_imports(IM3Module module)
{
	for (u32 i = 0; i < module->numFunctions; i++) {
		M3Function *f = &module->functions[i];
		uintptr_t idx = (uintptr_t)f->constants;
		if (!f->wasm && idx) {
			f->constants = NULL;
			M3Result r = CompileRawFunction(module, f, (const void *)host_api[idx - 1].fn, NULL);
			if (r)
				return r;
		}
	}
	return m3Err_none;
}

static int is_frame_fn(IM3Function f)
{
	return m3_GetArgCount(f) == 1 && m3_GetArgType(f, 0) == c_m3Type_i32
		&& m3_GetRetCount(f) == 0;
}

static M3Result load(const uint8_t *wasm, uint32_t len)
{
	M3Environment env;
	IM3Module module;
	M3Result r;

	if (len > MAX_MODULE_BYTES)
		return m3Err_wasmMalformed;
	init_environment(&env);
	runtime = m3_NewRuntime(&env, 0, NULL);
	// Drop the empty stub stack right away and back the value stack with
	// runtime->compilation: EvaluateExpression uses its own stack-allocated
	// M3Runtime during m3_LoadModule, and no Wasm code runs during compilation.
	arena_free(runtime->originStack);
	runtime->originStack = runtime->stack = &runtime->compilation;
	// Keep 4 trailing guard slots as m3_NewRuntime does, and an even slot
	// count so maxStack stays 64-bit aligned.
	runtime->numStackSlots = ((sizeof(runtime->compilation) / sizeof(m3slot_t)) - 4u) & ~1u;

	// Armed before compiling, so every function body gets metered
	m3_SetResourceLimit(runtime, c_m3Limit_GasUnits, FUEL_FOR_START);
	m3_SetResourceLimit(runtime, c_m3Limit_MemoryBytes, MAX_MEMORY_BYTES);

	if ((r = m3_ParseModule(&env, &module, wasm, len)))
		return r;

	// Validate up front so ValCtx and declaredFuncs can be freed before loading
	module->runtime = runtime;
	for (u32 i = 0; i < module->numFunctions; i++) {
		if (module->functions[i].wasm && (r = ValidateFunction(&module->functions[i])))
			return r;
	}
	module->runtime = NULL;
	arena_free(runtime->validator);
	runtime->validator = NULL;
	arena_free(module->declaredFuncs);
	module->declaredFuncs = NULL;
	m3_SetValidation(runtime, false);

	// Resolve "frame" and match host imports, then free all name metadata and
	// compact module->functions before m3_LoadModule creates pointers into it.
	frame_fn = v_FindFunction(module, (void *)"frame");
	if (!frame_fn)
		return m3Err_functionLookupFailed;
	if (!is_frame_fn(frame_fn))
		return m3Err_functionSignatureMismatch;
	u32 frame_idx = (u32)(frame_fn - module->functions);

	if ((r = match_host_imports(module)))
		return r;

	for (u32 i = 0; i < module->numExports; i++)
		arena_free((void *)module->exports[i].name);
	arena_free(module->exports);
	module->exports = NULL;
	module->numExports = 0;

	for (u32 i = 0; i < module->numFunctions; i++) {
		M3Function *f = &module->functions[i];
		for (u16 j = 0; j < f->numNames; j++) {
			if (f->names[j] != f->import.fieldUtf8)
				arena_free((void *)f->names[j]);
			f->names[j] = NULL;
		}
		f->numNames = 0;
		arena_free((void *)f->import.moduleUtf8);
		arena_free((void *)f->import.fieldUtf8);
		f->import.moduleUtf8 = NULL;
		f->import.fieldUtf8 = NULL;
	}

	module->functions = arena_compact_last(module->functions);
	frame_fn = &module->functions[frame_idx];

	// The runtime owns the module from here on, also when loading fails
	if ((r = m3_LoadModule(runtime, module)))
		return r;
	if ((r = bind_host_imports(module)))
		return r;
	if ((r = m3_CompileModule(module)))
		return r;
	if (!frame_fn->compiled)
		return m3Err_functionImportMissing;

	// Compilation is done; clear scratch before execution uses it as the stack,
	// and clear pointers to the stack-allocated M3Environment before returning.
	memset(&runtime->compilation, 0, sizeof(runtime->compilation));
	runtime->environment = NULL;
	module->environment = NULL;
	return m3_RunStart(module);
}

static anim_status_t status_of(M3Result r)
{
	if (!r)
		return ANIM_OK;
	if (r == m3Err_trapOutOfGas)
		return ANIM_OUT_OF_FUEL;
	return strncmp(r, "[trap]", 6) ? ANIM_REJECTED : ANIM_TRAPPED;
}

// The runtime never sees an allocation fail: running out of memory jumps
// straight back to the entry point that was called, which then drops the
// whole arena. None of the runtime's own error and cleanup paths for that
// case run, so there is no half built state for them to trip over.
void arena_exhausted(void)
{
	OOM_LONGJMP();
}

void anim_unload(void)
{
	arena_reset();
	runtime = NULL;
	frame_fn = NULL;
}

anim_status_t anim_load(const uint8_t *wasm, uint32_t len)
{
	uint16_t blank[ANIM_COLS];
	volatile anim_status_t status = ANIM_REJECTED;

	anim_unload();
	// A start function may already call the host API
	memset(blank, 0, sizeof(blank));
	front = back = blank;
	if (!OOM_SETJMP())
		status = status_of(load(wasm, len));
	front = back = NULL;
	if (status != ANIM_OK)
		anim_unload();
	return status;
}

anim_status_t anim_frame(uint32_t t_ms, const uint16_t *prev, uint16_t *next)
{
	volatile anim_status_t status = ANIM_REJECTED;

	if (!frame_fn)
		return status;

	front = prev;
	back = next;
	memset(next, 0, ANIM_COLS * sizeof(*next));
	if (!OOM_SETJMP()) {
		m3_SetResourceLimit(runtime, c_m3Limit_GasUnits, FUEL_PER_FRAME);
		status = status_of(m3_CallV(frame_fn, t_ms));
		last_fuel = m3_GetResourceUsage(runtime, c_m3Limit_GasUnits) / M3_GAS_UNITS_PER_GAS;
	}
	if (status != ANIM_OK)
		anim_unload();
	return status;
}

uint32_t anim_last_fuel(void)
{
	return last_fuel;
}

uint32_t anim_memory_used(void)
{
	return arena_peak();
}
