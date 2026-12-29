// Wrapper around wasm3's m3_core.c that replaces its ~80 verbose error
// message strings with compact constants. anim.c only checks for NULL,
// m3Err_trapOutOfGas, and the "[trap]" prefix; the full prose is never shown.

#include "m3_config.h"
#include "wasm3.h"

static const char err_generic[] = "e";
static const char err_trap[]    = "[trap]";
static const char err_gas[]     = "[trap]g";
static const char err_exn[]     = "[trap]e";
static const char err_pend[]    = "p";
static const char err_susp[]    = "s";

const M3Result m3Err_none                           = NULL;

const M3Result m3Err_mallocFailed                   = err_generic;
const M3Result m3Err_incompatibleWasmVersion        = err_generic;
const M3Result m3Err_wasmMalformed                  = err_generic;
const M3Result m3Err_misorderedWasmSection          = err_generic;
const M3Result m3Err_wasmUnderrun                   = err_generic;
const M3Result m3Err_wasmOverrun                    = err_generic;
const M3Result m3Err_wasmMissingInitExpr            = err_generic;
const M3Result m3Err_lebOverflow                    = err_generic;
const M3Result m3Err_missingUTF8                    = err_generic;
const M3Result m3Err_wasmSectionUnderrun            = err_generic;
const M3Result m3Err_wasmSectionOverrun             = err_generic;
const M3Result m3Err_invalidTypeId                  = err_generic;
const M3Result m3Err_tooManyMemorySections          = err_generic;
const M3Result m3Err_tooManyArgsRets                = err_generic;

const M3Result m3Err_moduleNotLinked                = err_generic;
const M3Result m3Err_moduleAlreadyLinked            = err_generic;
const M3Result m3Err_functionLookupFailed           = err_generic;
const M3Result m3Err_tagLookupFailed                = err_generic;
const M3Result m3Err_functionImportMissing          = err_generic;
const M3Result m3Err_unknownImport                  = err_generic;
const M3Result m3Err_incompatibleImportType         = err_generic;
const M3Result m3Err_malformedFunctionSignature     = err_generic;
const M3Result m3Err_functionSignatureMismatch      = err_generic;

const M3Result m3Err_noCompiler                     = err_generic;
const M3Result m3Err_unknownOpcode                  = err_generic;
const M3Result m3Err_restrictedOpcode               = err_generic;
const M3Result m3Err_functionStackOverflow          = err_generic;
const M3Result m3Err_functionStackUnderrun          = err_generic;
const M3Result m3Err_mallocFailedCodePage           = err_generic;
const M3Result m3Err_settingImmutableGlobal         = err_generic;
const M3Result m3Err_typeMismatch                   = err_generic;
const M3Result m3Err_typeCountMismatch              = err_generic;

const M3Result m3Err_unknownType                    = err_generic;
const M3Result m3Err_unknownLabel                   = err_generic;
const M3Result m3Err_unknownLocal                   = err_generic;
const M3Result m3Err_unknownGlobal                  = err_generic;
const M3Result m3Err_unknownFunction                = err_generic;
const M3Result m3Err_unknownTable                   = err_generic;
const M3Result m3Err_unknownTag                     = err_generic;
const M3Result m3Err_unknownMemory                  = err_generic;
const M3Result m3Err_unknownDataSegment             = err_generic;
const M3Result m3Err_unknownElemSegment             = err_generic;
const M3Result m3Err_dataCountRequired              = err_generic;
const M3Result m3Err_invalidAlignment               = err_generic;
const M3Result m3Err_invalidAtomicAlignment         = err_generic;
const M3Result m3Err_undeclaredFuncRef              = err_generic;

const M3Result m3Err_missingCompiledCode            = err_generic;
const M3Result m3Err_wasmMemoryOverflow             = err_generic;
const M3Result m3Err_globalMemoryNotAllocated       = err_generic;
const M3Result m3Err_globaIndexOutOfBounds          = err_generic;
const M3Result m3Err_argumentCountMismatch          = err_generic;
const M3Result m3Err_argumentTypeMismatch           = err_generic;
const M3Result m3Err_globalLookupFailed             = err_generic;
const M3Result m3Err_globalTypeMismatch             = err_generic;
const M3Result m3Err_globalNotMutable               = err_generic;
const M3Result m3Err_memoryGuardsUnavailable        = err_generic;

const M3Result m3Err_memoryLimitExceeded            = err_generic;
const M3Result m3Err_tableLimitExceeded             = err_generic;
const M3Result m3Err_continuationLimitExceeded      = err_generic;
const M3Result m3Err_resourceLimitBelowUsage        = err_generic;
const M3Result m3Err_resourceLimitNotSupported      = err_generic;
const M3Result m3Err_unknownResourceLimit           = err_generic;

const M3Result m3Err_trapOutOfBoundsMemoryAccess    = err_trap;
const M3Result m3Err_trapUnalignedAtomic            = err_trap;
const M3Result m3Err_trapExpectedSharedMemory       = err_trap;
const M3Result m3Err_trapWaitForever                = err_trap;
const M3Result m3Err_trapDivisionByZero             = err_trap;
const M3Result m3Err_trapIntegerOverflow            = err_trap;
const M3Result m3Err_trapIntegerConversion          = err_trap;
const M3Result m3Err_trapIndirectCallTypeMismatch   = err_trap;
const M3Result m3Err_trapTableIndexOutOfRange       = err_trap;
const M3Result m3Err_trapTableElementIsNull         = err_trap;
const M3Result m3Err_trapNullReference              = err_trap;
const M3Result m3Err_trapNullFunctionRef            = err_trap;
const M3Result m3Err_trapTableOutOfBounds           = err_trap;
const M3Result m3Err_trapWasiExit                   = err_trap;
const M3Result m3Err_trapExit                       = err_trap;
const M3Result m3Err_trapAbort                      = err_trap;
const M3Result m3Err_trapUnreachable                = err_trap;
const M3Result m3Err_trapUnsupportedInstruction     = err_trap;
const M3Result m3Err_trapStackOverflow              = err_trap;
const M3Result m3Err_trapOutOfGas                   = err_gas;
const M3Result m3Err_trapUncaughtException          = err_exn;
const M3Result m3Err_trapContinuationConsumed       = err_trap;
const M3Result m3Err_trapNullContinuationRef        = err_trap;
const M3Result m3Err_trapUnhandledControlTag        = err_trap;

const M3Result m3Err_pendingException               = err_pend;
const M3Result m3Err_continuationSuspended          = err_susp;

// wasm3.h is already guarded, so m3_core.c skips its verbose error definitions
#include "m3_core.c"
