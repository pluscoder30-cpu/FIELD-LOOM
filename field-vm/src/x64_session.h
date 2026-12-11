/* x64_session.h — a running x86_64 instance of the field VM: the
 * second core. The RISC-V core (vm_session.h) is untouched; this
 * core shares the field store, the 356-unit constitution
 * dispatch, the field Omega GPUs and the Eq 1 / Eq 2 machine-state
 * dynamics (same anchored direct-form model, same 0.5618 gate).
 *
 * The core is blink (jart/blink), vendored in src/blink/ and
 * converted behind the glue (blink/fieldvm_glue.h): nonlinear
 * page-table memory only, guest page chunks from the session
 * arena, guest exit as a machine halt. Guest memory's canonical
 * residence is the field store: every committed guest page is
 * landed at sync points under "x64/page/<va-hex>", and this
 * session holds the directory of their field addresses —
 * addressing only, the holographic model, same as the RISC-V
 * core. Between sync points pages live in arena frames (the
 * resolution-cache family, named divergence in the report).
 *
 * Verified scope (stated plainly): statically-linked x86_64 Linux
 * ELF user programs under blink's interpreter, run in instruction
 * budgets. Not an x86_64 OS/kernel boot. See the README.
 */
#ifndef FIELDVM_X64_SESSION_H
#define FIELDVM_X64_SESSION_H

#include <stddef.h>
#include <stdint.h>

#include "field_memory.h"
#include "field_gpu.h"
#include "blink/fieldvm_glue.h"

#define X64_RET_RUNNING 0
#define X64_RET_EXITED 1
#define X64_RET_FAULT 2
#define X64_RET_GATE_CLOSED 3

typedef struct {
	uint64_t va;
	char address[65];
} x64_page_ref;

struct x64_session {
	fm_store * store;
	fv_machine * mach;
	fgpu_context gpu;
	int booted;
	int exited;
	int exit_code;
	int halt_code;
	char image_address[65];
	char * staging_path;

	/* the page directory: addressing only */
	x64_page_ref * pages;
	size_t npages, cappages;
	size_t restore_written, restore_skipped; /* last FVX1 restore */
	int huge_pages;

	/* machine-state field dynamics (anchored direct form,
	 * identical model to the RISC-V session) */
	long long machine_step;
	double coherence;
	double emergence;
	double phase;
	double dyn_anchor_c;
	long long dyn_anchor_step;
	double dyn_agreement;
	double last_agreement;

	/* dispatch record (constitution) */
	long dispatch_count[3];  /* by kind: field_gpu, field_core, field_aux */
	uint64_t syscalls;
	uint64_t instructions;
	long step_calls;

	/* console capture (drained from the guest's pipe) */
	uint8_t * out;
	size_t out_len, out_cap;
};

typedef struct x64_session x64_session;

x64_session * x64_session_new( const char * store_dir );
void x64_session_free( x64_session * s );

/* Boot a statically-linked x86_64 ELF (image bytes). Lands the
 * image in the field, stages it for blink's loader, loads it,
 * and takes the first page directory at a sync. Returns 0 on
 * success, -2 if the image is not an x86_64 ELF. */
int x64_session_boot( x64_session * s, const uint8_t * image, size_t image_len );

/* Run up to budget instructions. Advances the dynamics once per
 * call (the step-call convention, as the RISC-V session). Returns
 * X64_RET_*; *executed receives the instructions executed. */
int x64_session_run( x64_session * s, uint64_t budget, uint64_t * executed );

/* Land every committed guest page in the field store, refresh
 * the measured agreement, re-anchor the dynamics. Returns the
 * measured agreement. */
double x64_session_sync( x64_session * s );

/* Refresh cached coherence / emergence / phase from the direct
 * forms at the current step (GPU-served). */
void x64_session_refresh( x64_session * s );

/* Guest memory access by raw guest virtual address (no
 * normalisation: x86_64 addressing is its own). 0 on success. */
int x64_session_read( x64_session * s, uint64_t va, uint8_t * out, size_t len );
int x64_session_write( x64_session * s, uint64_t va, const uint8_t * in, size_t len );

/* Snapshot payload (magic FVX1), landed by the caller. */
int x64_session_serialize( x64_session * s, uint8_t ** out, size_t * out_len );
int x64_session_deserialize( x64_session * s, const uint8_t * payload, size_t len );

#endif
