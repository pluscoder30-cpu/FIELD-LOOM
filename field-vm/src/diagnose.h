/* diagnose.h — the staged boot diagnosis: one structured JSON
 * report an agent can act on without guessing.
 *
 * Stages, in order: layer_integrity, field_store_open,
 * registry_sync, eq2_gate, boot_image_landing,
 * dispatch_self_check, first_steps_execution, console_path.
 * Each stage reports pass/fail with its measured values and, on
 * failure, a stable reason code and a plain detail line.
 *
 * The diagnosis never disturbs a live session: store stages read
 * the store on disk through their own handle, and the boot/steps
 * stages run against a throwaway probe store beside the real one
 * (created and removed by the diagnosis). No wall-clock fields:
 * same inputs, same report.
 */
#ifndef FIELDVM_DIAGNOSE_H
#define FIELDVM_DIAGNOSE_H

#include <stddef.h>
#include <stdint.h>

#include "vm_session.h"

/* A live session on one of the OTHER cores (x86_64 / x86_64sys),
 * described for the diagnosis when the RISC-V session is not the
 * booted one. The probe stages are RISC-V-shaped; without this,
 * those stages reported "no machine is booted" while an x86_64 or
 * Shuttle machine was booted and running — a false statement from
 * a diagnostic tool (found by the 2026-12-08 harness check). The
 * descriptor lets the session-dependent stages answer for the
 * machine that is actually live: the Eq 2 gate evaluates its real
 * coherence/step, and the probe stages skip BY NAME, the same
 * treatment a wrong-core probe image already got. */
typedef struct {
	const char * core; /* "x86_64" or "x86_64sys" */
	double coherence;
	double emergence;
	long long machine_step;
	uint64_t instructions; /* x86_64: instructions; x86_64sys: completed runs */
	uint64_t console_bytes;
} diag_live_other;

/* Run the diagnosis. live may be NULL (no booted machine).
 * image_path / image+image_len identify the boot image to probe
 * (either may be absent; image bytes win over the path). ram_amt
 * is the probe machine's RAM. other describes a live session on
 * another core when live is NULL (may itself be NULL). Returns a
 * malloc'd JSON string (caller frees); *out_ok is 1 iff no stage
 * failed. */
char * vm_diagnose_json( const char * store_dir, vm_session * live,
	const char * image_path, const uint8_t * image, size_t image_len,
	uint32_t ram_amt, const diag_live_other * other, int * out_ok );

/* CLI entry: field-vm diagnose [--store DIR] [--image PATH]
 * [--ram BYTES]. Prints the report; exit 0 iff no stage failed. */
int diagnose_main( int argc, char ** argv );

#endif
