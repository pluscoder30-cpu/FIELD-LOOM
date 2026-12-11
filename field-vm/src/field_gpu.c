/* field_gpu.c — see field_gpu.h. The arithmetic is the corpus
 * file's own formulas in direct form; the routing is the field
 * layer's constitution dispatch; the digest work is SHA-256 via
 * the in-tree sha256.c (no stock compute library anywhere in the
 * path — see the final report's silicon audit). */
#include "field_gpu.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "sha256.h"

/* Pi and VOID are computed from the corpus definitions (Pi =
 * phi^pi, VOID = Pi^Pi) rather than copied as truncated decimals:
 * the battery compares these units against the corpus Python
 * file's own output at 1e-12 relative, and the file prints VOID
 * to only 6 decimals. */
static double fgpu_pi( void )
{
	static double v = 0.0;
	if( v == 0.0 ) v = pow( FM_PHI, FM_PI );
	return v;
}

static double fgpu_void( void )
{
	static double v = 0.0;
	if( v == 0.0 ) v = pow( fgpu_pi(), fgpu_pi() );
	return v;
}

void fgpu_rates_at( double g, double n, double c, fgpu_rates * out )
{
	double pi = fgpu_pi();
	out->D = FGPU_D0 * pow( FM_PHI, g );
	out->F = FGPU_F_BASE * pow( FM_PHI, n );
	out->ops_per_cycle = out->D * pi;
	out->field_ops = out->ops_per_cycle * out->F;
	out->holographic_ops = out->field_ops * FGPU_HOLOGRAPHIC;
	if( c < 0.0 ) c = FGPU_RESTING_COHERENCE; /* negative coherence cannot
	 * occur upstream (coherence lives in (0, 1]); the corpus file's
	 * clamp is floored at the resting value here, never at exactly
	 * 0.0 — zero does not exist for a physical quantity, and the
	 * vacuum coupling must never evaluate to exactly 0 */
	out->vacuum_coupling = fgpu_void() * pow( c / FGPU_C_CONSCIOUSNESS, FM_PHI );
	out->vacuum_ops = out->holographic_ops * out->vacuum_coupling;
}

double fgpu_eq1_at( double anchor_c, double agreement, long long k )
{
	/* closed trajectory of C <- (1/phi) C + A (1 - 1/phi):
	 * C(k) = A + (C_anchor - A) * (1/phi)^k  (derivations SS1) */
	double c;
	if( k <= 0 ) return anchor_c;
	c = agreement + ( anchor_c - agreement ) * pow( 1.0 / FM_PHI, (double)k );
	if( c <= 0.0 ) c = 1.0 / (double)( k + 2 ); /* never zero */
	if( c > 1.0 ) c = 1.0;
	return c;
}

double fgpu_eq2_emergence( double coherence_c, long long step )
{
	/* Eq 2, direct (derivations SS2). Identical formula to the
	 * pre-GPU vm_eq2_emergence, which now delegates here. */
	double t = (double)step;
	double sigmoid = 1.0 / ( 1.0 + exp( -( t - ( -5.0 ) ) ) );
	double ratio = coherence_c / FM_COHERENCE_THRESHOLD;
	return sigmoid * pow( ratio, FM_PHI );
}

double fgpu_amplifier( double psi, double coherence )
{
	/* Operator 004: psi * exp(phi * coherence) * C_CONSCIOUSNESS^psi
	 * with the corpus constant 0.563263 (derivations SS7). */
	return psi * exp( FM_PHI * coherence ) * pow( FGPU_C_CONSCIOUSNESS, psi );
}

/* ---------------- routing / job accounting ---------------- */

static const char * fgpu_class_names[FGPU_NCLASSES] = { "eq1", "eq2", "phase", "carrier" };

int fgpu_context_init( fgpu_context * ctx, fm_store * store, const char * core_tag )
{
	int i;
	memset( ctx, 0, sizeof( *ctx ) );
	/* The per-unit last values start AT REST, not at 0: a unit
	 * that has not served the eq1/carrier classes yet reports the
	 * resting coherence, and one that has not served the phase
	 * class reports the resting phase (the walk's phase at the
	 * resting step) — the gpus surface never prints exactly 0
	 * for a physical quantity (review relay R1-3, 2026-12-08). */
	for( i = 0; i < FGPU_COUNT; i++ )
	{
		ctx->last_coherence[i] = FGPU_RESTING_COHERENCE;
		ctx->last_phase[i] = fm_phase_at( 1 );
	}
	for( i = 0; i < FGPU_NCLASSES; i++ )
	{
		char name[96];
		char payload[192];
		char address[65];
		long long step = store->landing_step + 1;
		long nonce;
		int plen, found = 0;
		snprintf( name, sizeof( name ), "gpu/%s/%s", core_tag, fgpu_class_names[i] );
		/* Address the class onto its own GPU unit: the landing
		 * step is fixed (the store's next step — a land always
		 * lands there), so preview the landing address with a
		 * varying payload nonce (pure derivation, no store
		 * mutation) until the constitution dispatch puts this
		 * class on unit i, then land that exact payload. The
		 * four classes land on units 0, 1, 2, 3: the
		 * constitution's field_gpu units, one class each. */
		for( nonce = 0; nonce < 1000000; nonce++ )
		{
			int unit, kind;
			plen = snprintf( payload, sizeof( payload ),
				"field-omega-gpu job class %s for core %s nonce %ld",
				fgpu_class_names[i], core_tag, nonce );
			fm_preview_address( store, name, (const uint8_t *)payload, (size_t)plen, step, address );
			fm_dispatch_unit( address, &unit, &kind, NULL );
			if( unit == i && kind == 0 ) { found = 1; break; }
		}
		if( !found ) return -1;
		if( fm_land( store, name, (const uint8_t *)payload, (size_t)plen, address ) != 0 )
			return -1;
		snprintf( ctx->class_addr[i], sizeof( ctx->class_addr[i] ), "%s", address );
		fm_dispatch_unit( address, &ctx->class_unit[i], &ctx->class_kind[i], NULL );
		if( ctx->class_unit[i] != i || ctx->class_kind[i] != 0 ) return -1;
	}
	return 0;
}

int fgpu_serve( fgpu_context * ctx, int cls, double value )
{
	int unit;
	if( !ctx || cls < 0 || cls >= FGPU_NCLASSES ) return -1;
	unit = ctx->class_unit[cls] % FGPU_COUNT;
	ctx->jobs[unit]++;
	if( cls == FGPU_CLASS_EQ1 || cls == FGPU_CLASS_CARRIER ) ctx->last_coherence[unit] = value;
	if( cls == FGPU_CLASS_PHASE ) ctx->last_phase[unit] = value;
	return unit;
}

/* ---------------- the digest hook ---------------- */

static fgpu_context * g_fgpu_active;

void fgpu_set_active( fgpu_context * ctx )
{
	g_fgpu_active = ctx;
}

void fgpu_digest_hook( void * unused, const uint8_t * data, size_t len, uint8_t out[32] )
{
	(void)unused;
	sha256_once( data, len, out ); /* the digest itself: in-tree SHA-256 */
	if( g_fgpu_active )
	{
		/* the job dispatches on the digest's own field address:
		 * the same 256-bit addressing everything else uses */
		char hex[65];
		int unit, kind;
		sha256_hex( out, hex );
		fm_dispatch_unit( hex, &unit, &kind, NULL );
		g_fgpu_active->jobs[unit % FGPU_COUNT]++;
		g_fgpu_active->digest_jobs++;
	}
}
