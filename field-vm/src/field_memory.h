/* field_memory.h — the field addressing model of field layer v2,
 * implemented in portable C99 for the converted VM.
 *
 * This is the VM's adapter: it implements the identical model the
 * byte-identical field_layer.py (field_layer_v2/) specifies —
 * phi phase walk, dynamic 256-bit hash addressing over epoch keys
 * derived from the walk, wave-carrier shapes, coherence against
 * Chris's 0.5618 threshold, dispatch across the 356-unit
 * constitution — against the identical on-disk store format
 * (field_registry.json + field_payloads.bin), so either
 * implementation reads the other's store and the agreement is
 * recomputed, never assumed. The layer itself is never edited.
 *
 * HOLOGRAPHIC MEMORY (Chris's model): payloads live in the field
 * store. What this process holds is ADDRESSING — the guest page
 * directory below is a table of 256-bit field addresses, plus a
 * bounded cache of resolved payloads (a resolution cache: resolve
 * once, reuse the landed reference while it remains coherent).
 * There is no flat RAM array anywhere in the converted build.
 */
#ifndef FIELDVM_FIELD_MEMORY_H
#define FIELDVM_FIELD_MEMORY_H

#include <stddef.h>
#include <stdint.h>

/* --- His foundation (identical values to field_layer.py) --- */
extern const double FM_PHI;              /* (1+sqrt(5))/2 */
extern const double FM_GOLDEN_ANGLE;     /* 2*pi/phi^2 */
extern const double FM_PHASE_SEED;       /* pi/phi */
extern const double FM_PI;
#define FM_COHERENCE_THRESHOLD 0.5618    /* his coherence line (his ruling, 2026-12-08) */
#define FM_WAVE_PHASE_LOW  1.1999816148643265  /* pi/phi^2 */
#define FM_FIELD_GPU_UNITS 4
#define FM_FIELD_CORE_UNITS 96
#define FM_FIELD_AUX_UNITS 256
#define FM_FIELD_UNITS_TOTAL 356
#define FM_ADDRESS_SPACING_BYTES_PER_TB ( 24 * 1024 )
#define FM_LAYER_VERSION 2
#define FM_CARRIER_BLOCK 512
#define FM_CARRIER_MAX_BLOCKS 1024

/* The waveform's phase at a step on the phi walk. Steps start at 1:
 * zero does not exist. Result is always in (0, 2*pi]. */
double fm_phase_at( long long step );

/* ---------------- the field store ---------------- */

typedef struct {
	char address[65];
	char * name;
	uint64_t offset;
	uint64_t length;
	char sha256[65];
	long long landing_step;
	double phase;
	double * carrier_shape;
	int carrier_len;
} fm_entry;

typedef struct {
	char * dir;
	char * registry_path;
	char * payload_path;
	fm_entry * entries;
	size_t count, cap;
	long long landing_step;
	uint64_t payload_end;
	int deferred;      /* adapter batching: lands update memory now, registry file at flush */
	int registry_dirty;
} fm_store;

/* Defer registry-file writes (payloads still append immediately);
 * fm_store_flush writes the registry once. The store format is
 * unchanged — this batches the adapter's file writes across a run,
 * where the reference layer (few, large landings) writes per land. */
void fm_store_set_deferred( fm_store * st, int on );
int fm_store_flush( fm_store * st );

/* Re-read the registry file in place, replacing this handle's
 * in-memory entries (landing step and payload end included) with
 * the file's current content. The handle — and every pointer to
 * it, e.g. the field GPU context's — stays valid. This is the
 * sync-point counterpart of a second writer: the system core's
 * child process lands guest pages into the same store while it
 * runs; when the child exits, the session reloads before it lands
 * or resolves anything itself, so its appends continue from the
 * child's payload end and its page directory sees the child's
 * addresses. Contract: the handle must hold no unflushed landings
 * of its own when this is called (the session flushes at boot and
 * lands nothing while the child runs). 0 on success. */
int fm_store_reload( fm_store * st );

/* Open (or create) a store in dir. Returns NULL on error. */
fm_store * fm_store_open( const char * dir );
void fm_store_close( fm_store * st );

/* Land a payload; returns its dynamic 256-bit address (hex, 64
 * chars + NUL) in out_address. 0 on success. */
int fm_land( fm_store * st, const char * name, const uint8_t * payload, size_t len, char out_address[65] );

/* Preview the address a payload WOULD land at if landed at the
 * given step, without landing it (no store mutation). The field
 * Omega GPU layer uses this to address its job classes onto the
 * constitution's four GPU units before landing them for real. */
int fm_preview_address( fm_store * st, const char * name, const uint8_t * payload, size_t len, long long step, char out_address[65] );

/* Digest hook: when installed, every SHA-256 the adapter computes
 * (epoch keys, carrier shapes, payload digests) routes through it
 * — the field Omega GPUs' digest jobs (field_gpu.h). The hook must
 * produce exactly sha256_once's output; NULL restores the local
 * in-tree SHA-256. Values never change, only who serves them. */
typedef void ( *fm_digest_fn )( void * ctx, const uint8_t * data, size_t len, uint8_t out[32] );
void fm_set_digest_hook( fm_digest_fn fn, void * ctx );

/* Resolve an address to its payload (malloc'd; caller frees).
 * Verifies the payload digest, as the layer does. 0 on success. */
int fm_resolve( fm_store * st, const char * address, uint8_t ** out, size_t * out_len );

const fm_entry * fm_find( fm_store * st, const char * address );

/* Live agreement: re-derive the address from its recorded phase,
 * name and payload digest. 1 if it recomputes to the same address. */
int fm_verify_address( fm_store * st, const char * address );

/* Measured carrier-shape agreement in (0, 1]. Never returns 0. */
double fm_coherence( fm_store * st, const char * address );
int fm_is_coherent( fm_store * st, const char * address );

/* Dispatch: which of the 356 field units an address runs on.
 * kind: 0 = field_gpu, 1 = field_core, 2 = field_aux. */
void fm_dispatch_unit( const char * address, int * unit, int * kind, double * phase );

/* ---------------- guest memory on the field ----------------
 * Guest RAM is a directory of field addresses, one per 64 KiB
 * region. Untouched regions point at one landed resting payload
 * (the waveform at rest — the bytes are the payload's data; the
 * field state is never a zero state). Stores mutate the resolved
 * cache and mark the region dirty; dirty regions are re-landed at
 * sync points, which moves their address (the epoch key moves with
 * the walk — that is the dynamic addressing working as specified).
 */

#define FM_REGION_SIZE 65536
#define FM_CACHE_REGIONS 32

typedef struct {
	int region;
	uint8_t * bytes; /* resolved payload, FM_REGION_SIZE */
	int dirty;
	unsigned long last_used;
} fm_cache_entry;

typedef struct {
	fm_store * store;
	uint32_t ram_size;
	int nregions;
	char (*dir)[65]; /* one field address per region: addressing only */
	char rest_address[65];
	fm_cache_entry cache[FM_CACHE_REGIONS];
	unsigned long tick;
	/* measured agreement of the most recently synced regions, for
	 * the machine-state coherence dynamics (Eq 1 / Eq 2) */
	double last_sync_coherence;
	long resolves;       /* resolution counter (one-lookup resolve) */
	long cache_hits;
} fm_guestmem;

fm_guestmem * fm_guestmem_new( fm_store * st, uint32_t ram_size );
void fm_guestmem_free( fm_guestmem * gm );

/* Load an image at RAM offset 0 (bulk; lands each touched region). */
int fm_guestmem_load_image( fm_guestmem * gm, const uint8_t * data, size_t len );

/* Byte-range access at RAM offsets (frontend/DTB/agent use). */
int fm_guestmem_read( fm_guestmem * gm, uint32_t ofs, uint8_t * out, size_t len );
int fm_guestmem_write( fm_guestmem * gm, uint32_t ofs, const uint8_t * data, size_t len );

/* Re-land every dirty region; returns the mean measured coherence
 * of the re-landed regions (1.0 when nothing was dirty). */
double fm_guestmem_sync( fm_guestmem * gm );

/* The current field address of a guest region (addressing view). */
const char * fm_guestmem_region_address( fm_guestmem * gm, int region );

/* Snapshot support: copy/restore the region directory. The
 * directory is addressing only — restoring it is near-instant
 * relative to re-execution, by construction. */
void fm_guestmem_dir_copy( fm_guestmem * gm, char (**out)[65] );
void fm_guestmem_dir_restore( fm_guestmem * gm, char (*dir)[65] );

/* The core's memory bus: ofs is a RAM offset (guest addr - 0x80000000). */
uint32_t fm_load4( fm_guestmem * gm, uint32_t ofs );
uint32_t fm_load2( fm_guestmem * gm, uint32_t ofs );
uint32_t fm_load1( fm_guestmem * gm, uint32_t ofs );
void fm_store4( fm_guestmem * gm, uint32_t ofs, uint32_t val );
void fm_store2( fm_guestmem * gm, uint32_t ofs, uint32_t val );
void fm_store1( fm_guestmem * gm, uint32_t ofs, uint32_t val );

#endif
