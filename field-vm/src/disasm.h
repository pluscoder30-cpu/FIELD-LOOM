/* disasm.h — the agent protocol's `disasm` trace/diagnose tool.
 *
 * Backed by Zydis 4.1.1 (amalgamated distribution, MIT, vendored
 * in src/zydis/ — see PROVENANCE.md there). This is a diagnose
 * surface only: no core calls it in its execution path; it is
 * invoked once per `disasm` protocol command, on explicit bytes
 * or on bytes read out of a live session's memory.
 */
#ifndef FIELDVM_DISASM_H
#define FIELDVM_DISASM_H

#include <stddef.h>
#include <stdint.h>

#define FV_DISASM_MAX_INSNS 256

typedef struct {
	uint64_t address; /* runtime address the bytes were decoded at */
	unsigned length;  /* instruction length in bytes */
	char mnemonic[32]; /* e.g. "mov" (lowercase, Zydis spelling) */
	char text[128];    /* full Intel-syntax text, e.g. "mov eax, 0x19" */
} fv_disasm_insn;

/* Decode up to FV_DISASM_MAX_INSNS instructions from bytes[0..len)
 * as x86 code of the given mode (16, 32 or 64) at runtime address
 * `address`, advancing until the bytes run out or a decode fails.
 * Returns the number of instructions decoded (>= 1), 0 if the
 * first bytes do not decode, or -1 for a bad mode. A decode
 * failure after at least one good instruction ends the listing
 * there (the caller sees the count that decoded). */
int fv_disasm( const uint8_t * bytes, size_t len, uint64_t address, int mode,
	fv_disasm_insn * out, int max_out );

#endif
