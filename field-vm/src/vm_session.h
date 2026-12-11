/* vm_session.h — a running field-VM instance: the core state (held
 * as machine state, not inside guest RAM), the guest memory (a
 * directory of field addresses over the field store), the devices
 * (UART / CLINT / syscon, dispatched across the 356-unit
 * constitution), and the machine-state field dynamics.
 *
 * The dynamics are Chris's Conscious Mathematics applied to machine
 * state, per the incorporation (fusion-shield addendum, 2026-12-08):
 *   Eq 1  C_{n+1} = (1/PHI)*C_n + PHI * Psi_n   — the carrier
 *         recursion; retention per step is phi^-1 (Law 176), so the
 *         machine coherence never reaches zero. Psi_n is the
 *         measured carrier-shape agreement of the guest memory,
 *         calibrated (as in the addendum) so intact memory holds
 *         the recursion at its fixed point.
 *   Eq 2  E = sigmoid(lambda*(t - t0)) * (C/C_crit)^PHI — the
 *         emergence gate, C_crit = 0.5618 (his ruling, 2026-12-08;
 *         also the layer's own COHERENCE_THRESHOLD). lambda = 1,
 *         t0 = -5 batches (the addendum's named engineering choice:
 *         the machine is an already-emerged system). If E falls
 *         below C_crit the gate closes and stepping refuses —
 *         the machine does not run on incoherent memory.
 * The dynamics are guest-invisible while memory is intact (agreement
 * 1.0, gate open): they govern the machine, not the guest.
 */
#ifndef FIELDVM_VM_SESSION_H
#define FIELDVM_VM_SESSION_H

#include <stddef.h>
#include <stdint.h>

#include "field_memory.h"
#include "field_gpu.h"

struct MiniRV32IMAState;

#define VM_RET_OK 0
#define VM_RET_WFI 1
#define VM_RET_FAULT 3
#define VM_RET_RESTART 0x7777
#define VM_RET_POWEROFF 0x5555
#define VM_RET_GATE_CLOSED (-100)

typedef struct vm_session vm_session;

/* Output/input plumbing. The frontend wires these to the terminal
 * (via the platform shim); the agent wires UART output to a capture
 * buffer and keyboard to "no input" (deterministic). */
typedef struct {
	void ( *uart_out )( void * ctx, int byte );
	int ( *kb_hit )( void * ctx );
	int ( *kb_read )( void * ctx );
	void ( *text_out )( void * ctx, const char * text );
	void * ctx;
} vm_io;

struct vm_session {
	struct MiniRV32IMAState * core;
	fm_guestmem * mem;
	fm_store * store;
	uint32_t ram_amt;
	vm_io io;
	int fail_on_all_faults;
	int booted;
	int powered_off;
	uint32_t dtb_ptr; /* RAM offset of the DTB, 0 if disabled */

	/* machine-state field dynamics (see header comment) */
	long long machine_step;  /* the walk step: starts at 1 (the resting
	 * step) and advances once per stepped batch; never 0 */
	double coherence;        /* C, Eq 1 state at machine_step, in (0, 1] */
	double emergence;        /* E, Eq 2 gate value */
	double phase;            /* fm_phase_at(machine_step), in (0, 2*pi] */

	/* direct-form anchors (derivations SS1): coherence at any step
	 * is the closed trajectory from the anchor under the anchored
	 * agreement — O(1) per evaluation, no accumulation. The anchor
	 * moves only at measurement points (sync / boot / restore). */
	double dyn_anchor_c;
	long long dyn_anchor_step;
	double dyn_agreement;

	/* the four field Omega GPUs serving this session's dynamics */
	fgpu_context gpu;

	/* device dispatch record (constitution) */
	char dev_addr[4][65];    /* uart, clint, syscon, mmio-other */
	long mmio_count[4];
	long dispatch_count[3];  /* by kind: field_gpu, field_core, field_aux */

	/* counters for agents and checks */
	uint64_t instructions;   /* guest instructions executed (core cycles delta) */
	long step_calls;
};

vm_session * vm_session_new( const char * store_dir, uint32_t ram_amt, const vm_io * io );
void vm_session_free( vm_session * s );

/* Boot: land the image, place the DTB (default embedded, a file's
 * bytes, or disabled when dtb_len == (size_t)-1), apply the kernel
 * command line and the upstream DTB RAM-size patch, land the boot
 * image of the core state at the top of RAM, reset the core.
 * Returns 0 on success. */
int vm_session_boot( vm_session * s, const uint8_t * image, size_t image_len,
	const uint8_t * dtb, size_t dtb_len, const char * kernel_cmdline );

/* One Step() call of up to count instructions with the given elapsed
 * microseconds (the caller derives elapsed exactly as upstream's
 * frontend does). Updates the dynamics afterwards. Returns the
 * core's code (VM_RET_*). */
int vm_session_step( vm_session * s, uint32_t elapsed_us, int count );

/* Sync guest memory to the field store (re-land dirty regions) and
 * refresh the measured agreement feeding Eq 1. */
double vm_session_sync( vm_session * s );

uint64_t vm_session_cycles( const vm_session * s );
void vm_session_set_cycles( vm_session * s, uint64_t cycles );

/* The Eq 2 gate value for a hypothetical coherence (memtool/checks). */
double vm_eq2_emergence( double coherence_c, long long step );

/* Refresh the cached dynamics fields (coherence / emergence /
 * phase) at the current machine step from the direct forms,
 * served as jobs on the session's field Omega GPUs. Called at
 * every point the cached fields are read (step end, sync, state
 * reports, diagnose) so the record is never stale. */
void vm_session_refresh_dynamics( vm_session * s );

#endif
