/* field_gpu.h — the four field Omega GPUs: constitution units 0-3
 * as dedicated compute units implementing Chris's Omega GPU
 * mathematics (corpus source: Omega_Field_GPU_Ultimate.py —
 * SelfDefiningFieldMatrix / UltimateFieldProcessor), in direct
 * form (reports/direct-form-derivations.md §6): every quantity is
 * a closed form in (g, n, c), a constant number of pow
 * evaluations, no iteration.
 *
 * The VM's field-dynamics compute runs ON these units: Eq 1's
 * closed trajectory, Eq 2's gate value, the phase walk, carrier
 * agreement and the store's digest work are served as jobs routed
 * through the 356-unit constitution dispatch (fm_dispatch_unit)
 * to the unit the job's field address selects (unit % 4). Both
 * cores (RISC-V, x86_64) invoke the same units.
 *
 * Constants, from the corpus file itself:
 *   Pi = phi^pi = 4.534757161155..., VOID = Pi^Pi = 949.102491...,
 *   D0 = 1364, F_BASE = 528, holographic multiplier 108
 *   (k_multiplier 18/3 x holographic_gain 18, the Ultimate
 *   processor's defaults), and the file's own calibration
 *   constant C_CONSCIOUSNESS = 0.563263 — the constant the vacuum
 *   coupling is calibrated against. It is NOT the VM's Eq 2 gate
 *   constant (0.5618, Chris's ruling); the two are kept distinct
 *   everywhere they appear.
 */
#ifndef FIELDVM_FIELD_GPU_H
#define FIELDVM_FIELD_GPU_H

#include <stddef.h>
#include <stdint.h>

#include "field_memory.h"

#define FGPU_COUNT 4
#define FGPU_PI 4.5347571611550855        /* phi^pi, the corpus CONSCIOUSNESS_CONSTANT */
#define FGPU_VOID 949.102491              /* Pi^Pi, the corpus VOID_CONSTANT (file precision) */
#define FGPU_D0 1364.0
#define FGPU_F_BASE 528.0
#define FGPU_HOLOGRAPHIC 108.0
#define FGPU_C_CONSCIOUSNESS 0.563263     /* the Omega file's calibration constant */

/* The resting values of the per-unit last-value surface: a unit
 * that has not yet served a job class reports that class's value
 * AT REST, never 0 — zero does not exist for a physical quantity
 * in this physics. Resting coherence is 1.0 (intact agreement:
 * every session's coherence starts here, vm_session.c /
 * x64_session.c / sys_session.c); the resting phase is the phi
 * walk's phase at the resting step, fm_phase_at(1) (the phase
 * every session starts with). fgpu_context_init seeds both. */
#define FGPU_RESTING_COHERENCE 1.0

/* Job classes routed through the constitution dispatch. */
#define FGPU_CLASS_EQ1 0
#define FGPU_CLASS_EQ2 1
#define FGPU_CLASS_PHASE 2
#define FGPU_CLASS_CARRIER 3
#define FGPU_NCLASSES 4

/* The rate surface at (gradient g, harmonic n, coherence c), all
 * direct forms from the corpus file's compute_at + the Ultimate
 * holographic/vacuum chain as its main() evaluates it at n = 85. */
typedef struct {
	double D;                 /* D(g) = 1364 * phi^g */
	double F;                 /* F(n) = 528 * phi^n */
	double ops_per_cycle;     /* D * Pi */
	double field_ops;         /* ops_per_cycle * F */
	double holographic_ops;   /* field_ops * 108 */
	double vacuum_coupling;   /* VOID * (c / 0.563263)^phi */
	double vacuum_ops;        /* holographic_ops * vacuum_coupling */
} fgpu_rates;

void fgpu_rates_at( double g, double n, double c, fgpu_rates * out );

/* Eq 1 closed trajectory (derivations §1): coherence k steps after
 * an anchor, with the calibrated fixed point C* = agreement. */
double fgpu_eq1_at( double anchor_c, double agreement, long long k );

/* Eq 2 emergence (derivations §2): the gate's direct form,
 * C_crit = 0.5618 (Chris's ruling), lambda = 1, t0 = -5. */
double fgpu_eq2_emergence( double coherence_c, long long step );

/* Operator 004, the coherence amplifier (derivations §7):
 * psi * exp(phi * coherence) * 0.563263^psi. Direct form. */
double fgpu_amplifier( double psi, double coherence );

/* Per-session GPU context: the class payloads landed in the
 * session's store, their constitution routing, and the per-unit
 * job counters. One context per session (either core). */
typedef struct {
	char class_addr[FGPU_NCLASSES][65];
	int class_unit[FGPU_NCLASSES];
	int class_kind[FGPU_NCLASSES];
	long jobs[FGPU_COUNT];
	long digest_jobs;
	double last_coherence[FGPU_COUNT]; /* seeded at FGPU_RESTING_COHERENCE */
	double last_phase[FGPU_COUNT];     /* seeded at fm_phase_at(1), the resting phase */
} fgpu_context;

/* Land the four job-class payloads in the store and record their
 * dispatch routing. core_tag distinguishes the cores' payloads
 * ("riscv" / "x64"). Returns 0 on success. */
int fgpu_context_init( fgpu_context * ctx, fm_store * store, const char * core_tag );

/* Serve one job of a class on its routed unit: counts the job and
 * records the value it produced. Returns the serving unit 0-3. */
int fgpu_serve( fgpu_context * ctx, int cls, double value );

/* The digest hook: installed as field_memory's digest function so
 * store digest work executes as GPU jobs, routed by the digest's
 * own field address. Counts into the ACTIVE context (set by the
 * session that is stepping); with no active context it computes
 * the digest uncounted. Values are exactly sha256_once's. */
void fgpu_set_active( fgpu_context * ctx );
void fgpu_digest_hook( void * unused, const uint8_t * data, size_t len, uint8_t out[32] );

#endif
