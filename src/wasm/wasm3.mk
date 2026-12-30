# How wasm3 is built, for the firmware and for the tests alike

WASM3_DIR ?= lib/wasm3/source

WASM3_SOURCES = $(addprefix $(WASM3_DIR)/, \
	m3_bind.c m3_code.c m3_compile.c m3_env.c m3_exec.c \
	m3_function.c m3_info.c m3_module.c m3_parse.c m3_validate.c)

# Integer-only core WebAssembly: every proposal and all floating point is off.
# The limits are small because the firmware has about 3 KB of stack: compiling
# takes 144 bytes of it per nested block, and calls nest until d_m3MaxNativeStack
# is used. Both stay below 2 KB this way.
WASM3_DEFS = \
-Dd_m3HasFloat=0 \
-Dd_m3NoFloatDynamic=0 \
-Dd_m3HasRefTypes=0 \
-Dd_m3HasExtendedConst=0 \
-Dd_m3HasMultiMemory=0 \
-Dd_m3HasMemory64=0 \
-Dd_m3HasCompactImports=0 \
-Dd_m3HasWideArithmetic=0 \
-Dd_m3HasAtomics=0 \
-Dd_m3HasExceptionHandling=0 \
-Dd_m3HasTypedRefs=0 \
-Dd_m3HasStackSwitching=0 \
-Dd_m3HasSnapshots=0 \
-Dd_m3FoldSetLocal=0 \
-Dd_m3VerboseErrorMessages=0 \
-Dd_m3CodePageAlignSize=512 \
-Dd_m3MaxFunctionStackHeight=64 \
-Dd_m3ValCtrlDepth=12 \
-Dd_m3MaxConstantTableSize=12 \
-Dd_m3MaxDuplicateFunctionImpl=1 \
-Dd_m3MaxNativeStack=1536 \
-Dd_m3NativeStackMargin=256 \
-DM3_THREAD_LOCAL=

# For wasm3's own sources only: its memory comes from the arena, see arena.h
WASM3_ALLOC = -Dcalloc=arena_calloc -Drealloc=arena_realloc -Dfree=arena_free
