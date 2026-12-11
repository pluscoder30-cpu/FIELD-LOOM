/* agent.c — the agent protocol: JSON lines over stdin/stdout.
 *
 * One JSON object per line in, one JSON object per line out.
 * Errors are structured: {"ok":false,"error":{"code":...,"message":...}}.
 * No wall-clock fields anywhere: same inputs, same outputs.
 *
 * Commands: boot, run, state, read, write, read_field, sync,
 *           snapshot, restore, batch, stats, diagnose, disasm, halt,
 *           console_input, console_read (x86_64sys console only),
 *           gpus.
 * See the README's "Agent use" section for a worked session and
 * AGENT-MANUAL.md for the full operator's manual.
 *
 * The daemon is persistent: boot once, then any number of commands
 * against the resident machine — no restart, no re-boot per call.
 * "batch" carries many commands in one call and returns one
 * combined result. Runs are step-batched: one "run" call executes
 * up to N instructions and returns state once.
 *
 * One handler, one driver (agent.h): this file's stdin/stdout
 * daemon feeds the handler against the resident session.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "agent.h"
#include "diagnose.h"
#include "disasm.h"
#include "field_gpu.h"
#include "field_memory.h"
#include "fjson.h"
#define MINIRV32WARN( ... ) /* keep upstream's GNU-form default from being defined */
#include "mini-rv32ima.h" /* declarations only: the core state layout */
#include "platform_shim.h"
#include "vm_session.h"
#include "x64_session.h"
#include "syscore/sys_session.h"

/* ---------- io wiring: UART and text go to a capture buffer ---------- */

typedef struct {
	uint8_t * buf;
	size_t len, cap;
} capture;

static capture g_cap;

static int cap_reserve( size_t extra )
{
	if( g_cap.len + extra > g_cap.cap )
	{
		size_t nc = g_cap.cap ? g_cap.cap * 2 : 4096;
		while( nc < g_cap.len + extra ) nc *= 2;
		g_cap.buf = (uint8_t *)realloc( g_cap.buf, nc );
		if( !g_cap.buf ) return -1;
		g_cap.cap = nc;
	}
	return 0;
}

static void agent_uart_out( void * ctx, int byte )
{
	(void)ctx;
	if( cap_reserve( 1 ) == 0 ) g_cap.buf[g_cap.len++] = (uint8_t)byte;
}

static void agent_text_out( void * ctx, const char * text )
{
	size_t n = strlen( text );
	(void)ctx;
	if( cap_reserve( n ) == 0 ) { memcpy( g_cap.buf + g_cap.len, text, n ); g_cap.len += n; }
}

static int agent_kb_hit( void * ctx ) { (void)ctx; return 0; } /* no input, ever: deterministic */
static int agent_kb_read( void * ctx ) { (void)ctx; return -1; }

/* ---------- helpers ---------- */

static vm_session * g_sess;
static x64_session * g_x64;
static sys_session * g_sys;
static int g_booted;
static int g_core; /* 0 = riscv32 (default), 1 = x86_64, 2 = x86_64sys */

/* The RISC-V run-time ledger. The frontend grants the guest timer
 * from a single accumulator carried across the whole run (main.c's
 * lastTime): elapsed = total cycles since the run began, minus what
 * was already granted as time. cmd_run originally re-based that
 * accumulator on every call, discarding the un-granted tail of the
 * last chunk at each call boundary (up to 1024 cycles of guest time
 * per call), so the guest's clock — and every guest behaviour that
 * reads it — depended on how the operator partitioned the same
 * budget into run calls. The ledger lives in the session instead:
 * set at boot and re-based at restore (the two points where the
 * guest's own state is (re)started), so partitioned and single-call
 * runs of the same budget are the same run. */
static uint64_t g_time_base;    /* session cycles when the ledger was (re)based */
static uint64_t g_time_granted; /* cycles already granted as elapsed time since then */

/* The step grid. The frontend steps in fixed 1024-instruction calls
 * from the start of the run; the guest's timer traps and WFI idles
 * land on that grid, so a step boundary anywhere else shifts every
 * later trap and grant point (measured: a 576-instruction remainder
 * chunk at a 1M call boundary moved a printk timestamp by exactly
 * one chunk, 1024us, and the final PC with it). cmd_run therefore
 * keeps the session's granted-budget total and sizes each call's
 * first step to complete the current 1024 block: the step-call
 * sequence is the frontend's grid no matter how the operator
 * partitions the budget. Reset at boot and at restore, with the
 * ledger. */
static uint64_t g_budget_total; /* budget granted since boot/restore */

/* The split-block ledger (MC-F2 fix, 2026-12-09). The core latches
 * the guest-visible cycle counter (CSR cyclel) at step-call
 * granularity: it syncs cyclel to the executed count at every
 * step call's end, and a guest rdcycle inside a call reads the
 * value latched at that call's start. The frontend's calls are
 * whole 1024 blocks, so in the reference a rdcycle anywhere in a
 * block reads the block-start value. A block split by an
 * operator's run-call boundary breaks that twice over: the tail
 * call's end latches cyclel mid-block, and the continuation call
 * would let the guest read the split-point value. While a split
 * block is open, agent.c therefore rewinds cyclel to the block's
 * start value before each continuation step (the guest reads
 * block-start throughout the block, as in the reference) and
 * repairs cyclel to the true total at each segment's end (state
 * at every call boundary is the true total). g_split_exec
 * accumulates the block's true cyclel advance segment by segment
 * (executions plus any phantom advance applied inside it), so
 * the repair is exact however the block was segmented. Saved
 * and restored with snapshots, cleared at boot and at restore
 * (a restore re-bases the grid; the restored timeline starts a
 * fresh block at the snapshot's true cyclel). */
static int g_split_open; /* a block is split and not yet complete */
static uint64_t g_split_start; /* cyclel at the split block's start */
static uint64_t g_split_exec; /* the split block's true cyclel advance so far */

/* The spent block (MC-F2 fix, 2026-12-09). A step call that
 * returns early — its prologue took the timer trap (zero
 * instructions executed), a trap broke out of its instruction
 * loop, or the guest executed WFI — spends its whole call in
 * the frontend: that flip's budget is gone and execution
 * resumes at the next flip. Under the agent's grid the same
 * must hold for a block an operator's budget split: once a
 * chunk of the block returns early, the block's remaining
 * budget is spent too — a continuation stepped there would run
 * inside the same block's budget, ahead of the unsplit run
 * (measured both ways: a handler entered 498 cycles early
 * after a prologue trap, and a trap delivered mid-block that
 * the unsplit run delivered at the next block). While this
 * flag is set, continuation chunks of the block are counted
 * and skipped without a step call; it clears when the block
 * completes in budget space, at the next canonical chunk, at
 * boot, and at restore (which re-bases the grid). With spent
 * blocks suppressed, a stepped continuation never sees the
 * WFI bit already set: the echo return an earlier design
 * deferred as a credit cannot occur. */
static int g_block_spent; /* the current block's call returned early */

/* The store directory: $FIELD_STORE_DIR, then the default. One
 * resolution, used by boot, diagnose and the boot-failure
 * diagnosis alike. */
static const char * agent_store_dir( void )
{
	const char * sd;
	sd = getenv( "FIELD_STORE_DIR" );
	if( !sd || !sd[0] ) sd = "./field-vm-store";
	return sd;
}

typedef struct {
	char name[64];
	char address[65];
	int core; /* 0 = riscv32 (FVS1), 1 = x86_64 (FVX1), 2 = x86_64sys (FVSYS1) */
	int split_open; /* riscv32 only: split-block ledger at snapshot time (MC-F2) */
	uint64_t split_start;
	uint64_t split_exec;
} snap_slot;
#define MAX_SNAPS 64
static snap_slot g_snaps[MAX_SNAPS];
static int g_nsnap;

static char * read_line( FILE * f )
{
	size_t cap = 4096, len = 0;
	char * buf = (char *)malloc( cap );
	int c;
	if( !buf ) return NULL;
	while( ( c = fgetc( f ) ) != EOF )
	{
		if( c == '\n' ) break;
		if( len + 2 > cap ) { cap *= 2; buf = (char *)realloc( buf, cap ); if( !buf ) return NULL; }
		buf[len++] = (char)c;
	}
	if( c == EOF && len == 0 ) { free( buf ); return NULL; }
	buf[len] = 0;
	return buf;
}

static uint8_t * read_whole_file( const char * path, size_t * out_len )
{
	FILE * f = fopen( path, "rb" );
	long n;
	uint8_t * buf;
	if( !f ) return NULL;
	fseek( f, 0, SEEK_END );
	n = ftell( f );
	fseek( f, 0, SEEK_SET );
	buf = (uint8_t *)malloc( (size_t)n ? (size_t)n : 1 );
	if( !buf ) { fclose( f ); return NULL; }
	if( n > 0 && fread( buf, 1, (size_t)n, f ) != (size_t)n ) { free( buf ); fclose( f ); return NULL; }
	fclose( f );
	*out_len = (size_t)n;
	return buf;
}

/* Guest memory commands take a RAM offset, or a guest physical
 * address (>= 0x80000000), which is normalised to the offset. */
static uint32_t guest_offset( uint64_t addr )
{
	if( addr >= 0x80000000ull ) addr -= 0x80000000ull;
	return (uint32_t)addr;
}

static int parse_u64( const fj_value * v, uint64_t * out )
{
	if( !v ) return -1;
	if( v->type == FJ_NUM ) { *out = (uint64_t)v->num; return 0; }
	if( v->type == FJ_STR )
	{
		char * end;
		unsigned long long x = strtoull( v->str, &end, 0 );
		if( end == v->str ) return -1;
		*out = (uint64_t)x;
		return 0;
	}
	return -1;
}

static void err_resp( fj_buf * out, const char * code, const char * message )
{
	fj_buf_add( out, "{\"ok\":false,\"error\":{\"code\":" );
	fj_buf_add_json_string( out, code );
	fj_buf_add( out, ",\"message\":" );
	fj_buf_add_json_string( out, message );
	fj_buf_add( out, "}}" );
}

/* The live session on another core, described for the diagnosis
 * (diagnose.h): NULL when the RISC-V session is the live one or
 * nothing is booted. The cached dynamics are refreshed first,
 * exactly as the diagnosis refreshes the RISC-V session's. */
static const diag_live_other * agent_diag_other( void )
{
	static diag_live_other o;
	if( g_core == 1 && g_x64 )
	{
		x64_session_refresh( g_x64 );
		o.core = "x86_64";
		o.coherence = g_x64->coherence;
		o.emergence = g_x64->emergence;
		o.machine_step = g_x64->machine_step;
		o.instructions = g_x64->instructions;
		o.console_bytes = (uint64_t)g_x64->out_len;
		return &o;
	}
	if( g_core == 2 && g_sys )
	{
		sys_session_refresh( g_sys );
		o.core = "x86_64sys";
		o.coherence = g_sys->coherence;
		o.emergence = g_sys->emergence;
		o.machine_step = g_sys->machine_step;
		o.instructions = g_sys->instructions;
		o.console_bytes = (uint64_t)g_sys->out_len;
		return &o;
	}
	return NULL;
}

/* A boot failure never returns a bare error: the response carries
 * the staged diagnosis (see diagnose.h), so the failing stage and
 * its reason travel with the failure. The diagnosis is read-only
 * against the live session and probes in a throwaway store. */
static void err_resp_diag( fj_buf * out, const char * code, const char * message,
	const char * image_path, const uint8_t * image, size_t image_len, uint64_t ram )
{
	const char * store_dir = agent_store_dir();
	int ok = 0;
	char * diag;
	diag = vm_diagnose_json( store_dir, g_booted ? g_sess : NULL, image_path, image, image_len, (uint32_t)ram, agent_diag_other(), &ok );
	(void)ok;
	fj_buf_add( out, "{\"ok\":false,\"error\":{\"code\":" );
	fj_buf_add_json_string( out, code );
	fj_buf_add( out, ",\"message\":" );
	fj_buf_add_json_string( out, message );
	fj_buf_add( out, "},\"diagnosis\":" );
	fj_buf_add( out, diag ? diag : "{}" );
	fj_buf_add( out, "}" );
	free( diag );
}

static void add_state_fields( fj_buf * out, vm_session * s )
{
	int i;
	char tmp[512];
	fj_buf_add( out, ",\"pc\":" );
	snprintf( tmp, sizeof( tmp ), "%llu", (unsigned long long)s->core->pc );
	fj_buf_add( out, tmp );
	fj_buf_add( out, ",\"regs\":[" );
	for( i = 0; i < 32; i++ )
	{
		snprintf( tmp, sizeof( tmp ), "%s%llu", i ? "," : "", (unsigned long long)s->core->regs[i] );
		fj_buf_add( out, tmp );
	}
	fj_buf_add( out, "]" );
	snprintf( tmp, sizeof( tmp ), ",\"cycles\":\"%llu\"", (unsigned long long)vm_session_cycles( s ) );
	fj_buf_add( out, tmp );
	snprintf( tmp, sizeof( tmp ), ",\"mstatus\":%llu,\"mie\":%llu,\"mip\":%llu,\"mepc\":%llu,\"mtval\":%llu,\"mcause\":%llu,\"mtvec\":%llu,\"mscratch\":%llu",
		(unsigned long long)s->core->mstatus, (unsigned long long)s->core->mie,
		(unsigned long long)s->core->mip, (unsigned long long)s->core->mepc,
		(unsigned long long)s->core->mtval, (unsigned long long)s->core->mcause,
		(unsigned long long)s->core->mtvec, (unsigned long long)s->core->mscratch );
	fj_buf_add( out, tmp );
	snprintf( tmp, sizeof( tmp ), ",\"coherence\":%.17g,\"emergence\":%.17g,\"phase\":%.17g,\"machine_step\":%lld,\"powered_off\":%s",
		s->coherence, s->emergence, s->phase, s->machine_step, s->powered_off ? "true" : "false" );
	fj_buf_add( out, tmp );
}

static void add_uart_field( fj_buf * out )
{
	fj_buf_add( out, ",\"uart_hex\":" );
	fj_buf_add_json_string( out, "" );
	out->len -= 1; /* drop only the closing quote: stream hex into the open string */
	{
		static const char * hexd = "0123456789abcdef";
		size_t i;
		for( i = 0; i < g_cap.len; i++ )
		{
			char pair[3];
			pair[0] = hexd[g_cap.buf[i] >> 4];
			pair[1] = hexd[g_cap.buf[i] & 15];
			pair[2] = 0;
			fj_buf_add( out, pair );
		}
	}
	fj_buf_add( out, "\"" );
	{
		char tmp[48];
		snprintf( tmp, sizeof( tmp ), ",\"uart_len\":%lu", (unsigned long)g_cap.len );
		fj_buf_add( out, tmp );
	}
	g_cap.len = 0;
}

/* ---------- x86_64 core: state / console fields ---------- */

static void add_state_fields_x64( fj_buf * out, x64_session * s )
{
	int i;
	char tmp[512];
	x64_session_refresh( s );
	fj_buf_add( out, ",\"core\":\"x86_64\"" );
	snprintf( tmp, sizeof( tmp ), ",\"rip\":%llu", (unsigned long long)fv_machine_ip( s->mach ) );
	fj_buf_add( out, tmp );
	fj_buf_add( out, ",\"regs\":[" );
	for( i = 0; i < 16; i++ )
	{
		snprintf( tmp, sizeof( tmp ), "%s%llu", i ? "," : "", (unsigned long long)fv_machine_reg( s->mach, i ) );
		fj_buf_add( out, tmp );
	}
	fj_buf_add( out, "]" );
	snprintf( tmp, sizeof( tmp ), ",\"flags\":%llu,\"instructions\":%llu,\"syscalls\":%llu",
		(unsigned long long)fv_machine_flags( s->mach ),
		(unsigned long long)s->instructions, (unsigned long long)s->syscalls );
	fj_buf_add( out, tmp );
	snprintf( tmp, sizeof( tmp ), ",\"coherence\":%.17g,\"emergence\":%.17g,\"phase\":%.17g,\"machine_step\":%lld,\"powered_off\":%s,\"exited\":%s,\"exit_code\":%d",
		s->coherence, s->emergence, s->phase, s->machine_step,
		s->exited ? "true" : "false", s->exited ? "true" : "false", s->exit_code );
	fj_buf_add( out, tmp );
}

static void add_uart_field_x64( fj_buf * out, x64_session * s )
{
	fj_buf_add( out, ",\"uart_hex\":" );
	fj_buf_add_json_string( out, "" );
	out->len -= 1;
	{
		static const char * hexd = "0123456789abcdef";
		size_t i;
		for( i = 0; i < s->out_len; i++ )
		{
			char pair[3];
			pair[0] = hexd[s->out[i] >> 4];
			pair[1] = hexd[s->out[i] & 15];
			pair[2] = 0;
			fj_buf_add( out, pair );
		}
	}
	fj_buf_add( out, "\"" );
	{
		char tmp[48];
		snprintf( tmp, sizeof( tmp ), ",\"uart_len\":%lu", (unsigned long)s->out_len );
		fj_buf_add( out, tmp );
	}
	s->out_len = 0;
}

/* ---------- the field Omega GPUs: status ---------- */

/* The "gpus" response body for whichever session is resident:
 * per-unit jobs / coherence / phase, the class routing, and the
 * constitution rate surface at the session's coherence. */
static void add_gpus_fields( fj_buf * out, fgpu_context * gpu, double coherence )
{
	int i;
	char tmp[1024];
	fgpu_rates r;
	fgpu_rates_at( 0.0, 85.0, coherence, &r );
	fj_buf_add( out, ",\"gpus\":{\"count\":4,\"units\":[" );
	for( i = 0; i < FGPU_COUNT; i++ )
	{
		snprintf( tmp, sizeof( tmp ), "%s{\"index\":%d,\"jobs\":%ld,\"coherence\":%.17g,\"phase\":%.17g}",
			i ? "," : "", i, gpu->jobs[i], gpu->last_coherence[i], gpu->last_phase[i] );
		fj_buf_add( out, tmp );
	}
	fj_buf_add( out, "],\"classes\":[" );
	{
		static const char * names[FGPU_NCLASSES] = { "eq1", "eq2", "phase", "carrier" };
		for( i = 0; i < FGPU_NCLASSES; i++ )
		{
			snprintf( tmp, sizeof( tmp ), "%s{\"class\":\"%s\",\"unit\":%d,\"kind\":\"field_gpu\",\"address\":\"%s\"}",
				i ? "," : "", names[i], gpu->class_unit[i], gpu->class_addr[i] );
			fj_buf_add( out, tmp );
		}
	}
	snprintf( tmp, sizeof( tmp ), "],\"digest_jobs\":%ld,\"rates_at\":{\"g\":0,\"n\":85,\"coherence\":%.17g,\"D\":%.17g,\"F\":%.17g,\"field_ops\":%.17g,\"holographic_ops\":%.17g,\"vacuum_coupling\":%.17g,\"vacuum_ops\":%.17g}}",
		gpu->digest_jobs, coherence, r.D, r.F, r.field_ops, r.holographic_ops, r.vacuum_coupling, r.vacuum_ops );
	fj_buf_add( out, tmp );
}

/* ---------- snapshot payload (x86_64 core) ---------- */
/* The FVX1 payload is assembled by the session (x64_session.h);
 * landing and the slot table are shared with the RISC-V path. */

static int do_snapshot_x64( const char * name, fj_buf * out )
{
	x64_session * s = g_x64;
	uint8_t * payload = NULL;
	size_t payload_len = 0;
	char address[65];
	char nm[160];

	x64_session_sync( s );
	if( x64_session_serialize( s, &payload, &payload_len ) != 0 || !payload )
	{
		free( payload );
		err_resp( out, "store_error", "snapshot serialization failed" );
		return -1;
	}
	snprintf( nm, sizeof( nm ), "snapshot/%s", name );
	if( fm_land( s->store, nm, payload, payload_len, address ) != 0 )
	{
		free( payload );
		err_resp( out, "store_error", "snapshot landing failed" );
		return -1;
	}
	free( payload );
	fm_store_flush( s->store );
	if( g_nsnap < MAX_SNAPS )
	{
		snprintf( g_snaps[g_nsnap].name, sizeof( g_snaps[0].name ), "%s", name );
		snprintf( g_snaps[g_nsnap].address, sizeof( g_snaps[0].address ), "%s", address );
		g_snaps[g_nsnap].core = 1;
		g_nsnap++;
	}
	fj_buf_add( out, "{\"ok\":true,\"snapshot\":" );
	fj_buf_add_json_string( out, name );
	fj_buf_add( out, ",\"address\":" );
	fj_buf_add_json_string( out, address );
	{
		char tmp[64];
		snprintf( tmp, sizeof( tmp ), ",\"pages\":%lu}", (unsigned long)s->npages );
		fj_buf_add( out, tmp );
	}
	return 0;
}

static int do_restore_x64( const char * name, fj_buf * out )
{
	x64_session * s = g_x64;
	const char * address = NULL;
	int i, slot_core = -1;
	uint8_t * payload;
	size_t payload_len;

	for( i = 0; i < g_nsnap; i++ )
		if( strcmp( g_snaps[i].name, name ) == 0 ) { address = g_snaps[i].address; slot_core = g_snaps[i].core; }
	if( !address ) { err_resp( out, "no_snapshot", "no snapshot with that name in this session" ); return -1; }
	if( slot_core != 1 ) { err_resp( out, "bad_snapshot", slot_core == 2 ? "that snapshot belongs to the x86_64sys core" : "that snapshot belongs to the riscv32 core" ); return -1; }
	payload = NULL;
	if( fm_resolve( s->store, address, &payload, &payload_len ) != 0 || !payload )
	{
		free( payload );
		err_resp( out, "bad_snapshot", "snapshot payload missing or corrupt" );
		return -1;
	}
	if( x64_session_deserialize( s, payload, payload_len ) != 0 )
	{
		free( payload );
		err_resp( out, "bad_snapshot", "snapshot payload does not restore (the x86_64 machine must be booted from the same image first)" );
		return -1;
	}
	free( payload );
	{
		char tmp[128];
		fj_buf_add( out, "{\"ok\":true,\"restored\":" );
		fj_buf_add_json_string( out, name );
		snprintf( tmp, sizeof( tmp ), ",\"pages_written\":%lu,\"pages_skipped_readonly\":%lu",
			(unsigned long)s->restore_written, (unsigned long)s->restore_skipped );
		fj_buf_add( out, tmp );
	}
	add_state_fields_x64( out, s );
	fj_buf_add( out, "}" );
	return 0;
}

/* ---------- snapshot payload ---------- */
/* magic "FVS1" | u32 ram | u32 nregions | core state bytes |
 * i64 machine_step | f64 coherence | f64 emergence | u64 instructions |
 * nregions x 65-byte addresses | u8 flags (bit0: powered_off).
 * Landed in the field store.
 * The flags byte was added 2026-12-10 (battery-library finding
 * BL-F1): the payload originally carried no power-off latch, so a
 * restore after the guest had powered off rewound pc/regs/memory
 * but left the session latched off — the restored machine reported
 * powered_off and executed 0 steps. Legacy payloads (no flags
 * byte) still restore: their latch reads as a running machine,
 * the state every pre-fix snapshot was taken to preserve (the
 * x86_64 path's restore likewise rewinds its exited latch). */

static int do_snapshot( const char * name, fj_buf * out )
{
	vm_session * s = g_sess;
	size_t nregions, payload_len, off, i;
	uint8_t * payload;
	char address[65];
	uint32_t v32;

	vm_session_sync( s );
	nregions = (size_t)s->mem->nregions;
	payload_len = 4 + 4 + 4 + sizeof( struct MiniRV32IMAState ) + 8 + 8 + 8 + 8 + nregions * 65 + 1;
	payload = (uint8_t *)malloc( payload_len );
	if( !payload ) { err_resp( out, "oom", "out of memory" ); return -1; }
	off = 0;
	memcpy( payload + off, "FVS1", 4 ); off += 4;
	v32 = s->ram_amt; memcpy( payload + off, &v32, 4 ); off += 4;
	v32 = (uint32_t)nregions; memcpy( payload + off, &v32, 4 ); off += 4;
	memcpy( payload + off, s->core, sizeof( struct MiniRV32IMAState ) ); off += sizeof( struct MiniRV32IMAState );
	memcpy( payload + off, &s->machine_step, 8 ); off += 8;
	memcpy( payload + off, &s->coherence, 8 ); off += 8;
	memcpy( payload + off, &s->emergence, 8 ); off += 8;
	memcpy( payload + off, &s->instructions, 8 ); off += 8;
	{
		char (*addrs)[65] = NULL;
		fm_guestmem_dir_copy( s->mem, &addrs );
		for( i = 0; i < nregions; i++ ) { memcpy( payload + off, addrs[i], 65 ); off += 65; }
		free( addrs );
	}
	payload[off++] = s->powered_off ? 1 : 0; /* flags byte (BL-F1) */
	{
		char nm[160];
		snprintf( nm, sizeof( nm ), "snapshot/%s", name );
		if( fm_land( s->store, nm, payload, payload_len, address ) != 0 )
		{
			free( payload );
			err_resp( out, "store_error", "snapshot landing failed" );
			return -1;
		}
	}
	free( payload );
	fm_store_flush( s->store );
	if( g_nsnap < MAX_SNAPS )
	{
		snprintf( g_snaps[g_nsnap].name, sizeof( g_snaps[0].name ), "%s", name );
		snprintf( g_snaps[g_nsnap].address, sizeof( g_snaps[0].address ), "%s", address );
		g_snaps[g_nsnap].core = 0;
		g_snaps[g_nsnap].split_open = g_split_open;
		g_snaps[g_nsnap].split_start = g_split_start;
		g_snaps[g_nsnap].split_exec = g_split_exec;
		g_nsnap++;
	}
	fj_buf_add( out, "{\"ok\":true,\"snapshot\":" );
	fj_buf_add_json_string( out, name );
	fj_buf_add( out, ",\"address\":" );
	fj_buf_add_json_string( out, address );
	{
		char tmp[64];
		snprintf( tmp, sizeof( tmp ), ",\"regions\":%lu}", (unsigned long)nregions );
		fj_buf_add( out, tmp );
	}
	return 0;
}

static int do_restore( const char * name, fj_buf * out )
{
	vm_session * s = g_sess;
	const char * address = NULL;
	int i, slot_core = -1;
	int slot_split_open = 0;
	uint64_t slot_split_start = 0, slot_split_exec = 0;
	uint8_t * payload;
	size_t payload_len, off;
	uint32_t v32, nregions;
	char (*addrs)[65];

	for( i = 0; i < g_nsnap; i++ )
		if( strcmp( g_snaps[i].name, name ) == 0 ) { address = g_snaps[i].address; slot_core = g_snaps[i].core; slot_split_open = g_snaps[i].split_open; slot_split_start = g_snaps[i].split_start; slot_split_exec = g_snaps[i].split_exec; }
	if( !address ) { err_resp( out, "no_snapshot", "no snapshot with that name in this session" ); return -1; }
	if( slot_core != 0 ) { err_resp( out, "bad_snapshot", slot_core == 2 ? "that snapshot belongs to the x86_64sys core" : "that snapshot belongs to the x86_64 core" ); return -1; }
	payload = NULL;
	if( fm_resolve( s->store, address, &payload, &payload_len ) != 0 || !payload || payload_len < 12 || memcmp( payload, "FVS1", 4 ) != 0 )
	{
		free( payload );
		err_resp( out, "bad_snapshot", "snapshot payload missing or corrupt" );
		return -1;
	}
	off = 4;
	memcpy( &v32, payload + off, 4 ); off += 4;
	if( v32 != s->ram_amt ) { free( payload ); err_resp( out, "bad_snapshot", "snapshot RAM size differs from this machine" ); return -1; }
	memcpy( &nregions, payload + off, 4 ); off += 4;
	{
		size_t base_len = 4 + 4 + 4 + sizeof( struct MiniRV32IMAState ) + 8 + 8 + 8 + 8 + (size_t)nregions * 65;
		if( payload_len != base_len && payload_len != base_len + 1 )
		{
			free( payload );
			err_resp( out, "bad_snapshot", "snapshot payload size mismatch" );
			return -1;
		}
	}
	memcpy( s->core, payload + off, sizeof( struct MiniRV32IMAState ) ); off += sizeof( struct MiniRV32IMAState );
	memcpy( &s->machine_step, payload + off, 8 ); off += 8;
	memcpy( &s->coherence, payload + off, 8 ); off += 8;
	memcpy( &s->emergence, payload + off, 8 ); off += 8;
	memcpy( &s->instructions, payload + off, 8 ); off += 8;
	addrs = (char (*)[65])malloc( (size_t)nregions * 65 );
	for( i = 0; (uint32_t)i < nregions; i++ ) { memcpy( addrs[i], payload + off, 65 ); off += 65; }
	/* flags byte (BL-F1): present in payloads landed since the fix;
	 * legacy payloads carry none and read as a running machine */
	s->powered_off = ( off < payload_len ) ? ( payload[off] & 1 ) : 0;
	free( payload );
	fm_guestmem_dir_restore( s->mem, addrs ); /* addressing only: near-instant, cache dropped */
	free( addrs );
	/* re-anchor the direct-form dynamics at the restored point:
	 * the trajectory continues from the restored coherence under
	 * the session's last measured agreement until the next sync
	 * measures afresh (the pre-direct-form restore semantics) */
	s->dyn_anchor_c = s->coherence;
	s->dyn_anchor_step = s->machine_step >= 1 ? s->machine_step : 1;
	s->dyn_agreement = s->mem->last_sync_coherence;
	vm_session_refresh_dynamics( s );
	/* the guest's state (timer included) was rewound to the
	 * snapshot: re-base the run-time ledger at the restored point,
	 * as a fresh run from this state would start its own */
	g_time_base = vm_session_cycles( s );
	g_time_granted = 0;
	g_budget_total = 0;
	g_split_open = slot_split_open; /* the snapshot's split-block ledger (MC-F2) */
	g_split_start = slot_split_start;
	g_split_exec = slot_split_exec;
	g_block_spent = 0; /* the grid re-bases at a restore; no block is mid-spend */
	fj_buf_add( out, "{\"ok\":true,\"restored\":" );
	fj_buf_add_json_string( out, name );
	add_state_fields( out, s );
	fj_buf_add( out, "}" );
	return 0;
}

/* ---------- command dispatch ---------- */
/* Returns 1 if the daemon should exit (halt). */
static int handle_command( const fj_value * cmd, fj_buf * out );


/* ---------- x86_64sys core: state / console fields ---------- */

static void add_state_fields_sys( fj_buf * out, sys_session * s )
{
	char tmp[512];
	sys_session_refresh( s );
	fj_buf_add( out, ",\"core\":\"x86_64sys\"" );
	fj_buf_add( out, ",\"firmware\":" );
	fj_buf_add_json_string( out, s->firmware_name );
	snprintf( tmp, sizeof( tmp ), ",\"pages\":%lu,\"phy_reads\":%llu,\"phy_writes\":%llu,\"port_inp\":%llu,\"port_outp\":%llu,\"mmio\":%llu",
		(unsigned long)s->npages,
		(unsigned long long)s->phy_reads, (unsigned long long)s->phy_writes,
		(unsigned long long)s->port_inp, (unsigned long long)s->port_outp,
		(unsigned long long)s->mmio_count );
	fj_buf_add( out, tmp );
	snprintf( tmp, sizeof( tmp ), ",\"ram_mb\":%u", s->ram_mb );
	fj_buf_add( out, tmp );
	fj_buf_add( out, ",\"halt_marker\":" );
	fj_buf_add_json_string( out, s->halt_marker );
	fj_buf_add( out, ",\"media\":" );
	fj_buf_add_json_string( out, s->media_cdrom ? "cdrom" : "disk" );
	snprintf( tmp, sizeof( tmp ), ",\"coherence\":%.17g,\"emergence\":%.17g,\"phase\":%.17g,\"machine_step\":%lld,\"powered_off\":%s,\"exited\":%s,\"exit_code\":%d",
		s->coherence, s->emergence, s->phase, s->machine_step,
		s->halted ? "true" : "false", s->halted ? "true" : "false", s->halted ? 0 : 0 );
	fj_buf_add( out, tmp );
}

static void add_uart_field_sys( fj_buf * out, sys_session * s )
{
	fj_buf_add( out, ",\"uart_hex\":" );
	fj_buf_add_json_string( out, "" );
	out->len -= 1;
	{
		static const char * hexd = "0123456789abcdef";
		size_t i;
		for( i = 0; i < s->out_len; i++ )
		{
			char pair[3];
			pair[0] = hexd[s->out[i] >> 4];
			pair[1] = hexd[s->out[i] & 15];
			pair[2] = 0;
			fj_buf_add( out, pair );
		}
	}
	fj_buf_add( out, "\"" );
	{
		char tmp[48];
		snprintf( tmp, sizeof( tmp ), ",\"uart_len\":%lu", (unsigned long)s->out_len );
		fj_buf_add( out, tmp );
	}
	s->out_len = 0;
}

/* ---------- snapshot payload (x86_64sys core) ---------- */

static int do_snapshot_sys( const char * name, fj_buf * out )
{
	sys_session * s = g_sys;
	uint8_t * payload = NULL;
	size_t payload_len = 0;
	char address[65];
	char nm[160];

	sys_session_sync( s );
	if( sys_session_serialize( s, &payload, &payload_len ) != 0 || !payload )
	{
		free( payload );
		err_resp( out, "store_error", "snapshot serialization failed" );
		return -1;
	}
	snprintf( nm, sizeof( nm ), "snapshot/%s", name );
	if( fm_land( s->store, nm, payload, payload_len, address ) != 0 )
	{
		free( payload );
		err_resp( out, "store_error", "snapshot landing failed" );
		return -1;
	}
	free( payload );
	fm_store_flush( s->store );
	if( g_nsnap < MAX_SNAPS )
	{
		snprintf( g_snaps[g_nsnap].name, sizeof( g_snaps[0].name ), "%s", name );
		snprintf( g_snaps[g_nsnap].address, sizeof( g_snaps[0].address ), "%s", address );
		g_snaps[g_nsnap].core = 2;
		g_nsnap++;
	}
	fj_buf_add( out, "{\"ok\":true,\"snapshot\":" );
	fj_buf_add_json_string( out, name );
	fj_buf_add( out, ",\"address\":" );
	fj_buf_add_json_string( out, address );
	{
		char tmp[64];
		snprintf( tmp, sizeof( tmp ), ",\"pages\":%lu}", (unsigned long)s->npages );
		fj_buf_add( out, tmp );
	}
	return 0;
}

static int do_restore_sys( const char * name, fj_buf * out )
{
	sys_session * s = g_sys;
	const char * address = NULL;
	int i, slot_core = -1;
	uint8_t * payload;
	size_t payload_len;

	for( i = 0; i < g_nsnap; i++ )
		if( strcmp( g_snaps[i].name, name ) == 0 ) { address = g_snaps[i].address; slot_core = g_snaps[i].core; }
	if( !address ) { err_resp( out, "no_snapshot", "no snapshot with that name in this session" ); return -1; }
	if( slot_core != 2 ) { err_resp( out, "bad_snapshot", slot_core == 1 ? "that snapshot belongs to the x86_64 core" : "that snapshot belongs to the riscv32 core" ); return -1; }
	payload = NULL;
	if( fm_resolve( s->store, address, &payload, &payload_len ) != 0 || !payload )
	{
		free( payload );
		err_resp( out, "bad_snapshot", "snapshot payload missing or corrupt" );
		return -1;
	}
	if( sys_session_deserialize( s, payload, payload_len ) != 0 )
	{
		free( payload );
		err_resp( out, "bad_snapshot", "snapshot payload does not restore (the x86_64sys machine must be booted from the same image first)" );
		return -1;
	}
	free( payload );
	fj_buf_add( out, "{\"ok\":true,\"restored\":" );
	fj_buf_add_json_string( out, name );
	add_state_fields_sys( out, s );
	fj_buf_add( out, "}" );
	return 0;
}

/* boot for the x86_64sys core: the image is a bootable disk image,
 * taken BY PATH (the boot command for this core takes the disk
 * image path). */
static int cmd_boot_sys( const fj_value * cmd, fj_buf * out )
{
	const fj_value * v;
	const char * image_path = NULL;
	const char * halt_marker = NULL;
	double ram_bytes = 0;
	int media_cdrom = 0;
	int firmware = SYS_FW_BOCHS_BIOS;

	if( ( v = fj_obj_get( cmd, "image" ) ) && v->type == FJ_STR )
		image_path = v->str;
	else
	{
		err_resp( out, "bad_request", "boot for core \"x86_64sys\" needs \"image\" (the disk image path)" );
		return 0;
	}
	/* guest sizing and endpoint (2026-12-09 guest-stage work):
	 * "ram" is guest RAM in BYTES (as on the riscv32 boot);
	 * the Shuttle takes it in whole MiB for its bochsrc megs:
	 * line (default 32 MiB, clamped [16, 8192] by the session).
	 * "halt_marker" names the transcript line that ends a run
	 * successfully for a general guest (default "LMTEST PASS");
	 * a run also ends halted when the child exits cleanly.
	 * Both are validated here, before any session exists. */
	if( ( v = fj_obj_get( cmd, "ram" ) ) && v->type == FJ_NUM && v->num > 0 )
		ram_bytes = v->num;
	if( ( v = fj_obj_get( cmd, "halt_marker" ) ) && v->type == FJ_STR )
	{
		if( strlen( v->str ) > 63 )
		{
			err_resp( out, "bad_request", "halt_marker must be at most 63 bytes" );
			return 0;
		}
		halt_marker = v->str;
	}
	/* "media": "disk" (default) or "cdrom" — the ISO class:
	 * the image is attached as a CD-ROM and booted from it. */
	if( ( v = fj_obj_get( cmd, "media" ) ) && v->type == FJ_STR )
	{
		if( strcmp( v->str, "cdrom" ) == 0 ) media_cdrom = 1;
		else if( strcmp( v->str, "disk" ) == 0 ) media_cdrom = 0;
		else
		{
			err_resp( out, "bad_request", "media must be \"disk\" or \"cdrom\"" );
			return 0;
		}
	}
	/* firmware choice (stage 5): "bochs-bios" (default) or
	 * "seabios" — the ROM payloads land in the field store at
	 * boot either way */
	if( ( v = fj_obj_get( cmd, "firmware" ) ) && v->type == FJ_STR )
	{
		if( strcmp( v->str, "seabios" ) == 0 ) firmware = SYS_FW_SEABIOS;
		else if( strcmp( v->str, "bochs-bios" ) == 0 ) firmware = SYS_FW_BOCHS_BIOS;
		else
		{
			err_resp( out, "bad_request", "firmware must be \"bochs-bios\" or \"seabios\"" );
			return 0;
		}
	}
	if( g_sess ) { vm_session_free( g_sess ); g_sess = NULL; }
	if( g_x64 ) { x64_session_free( g_x64 ); g_x64 = NULL; }
	if( g_sys ) { sys_session_free( g_sys ); g_sys = NULL; }
	g_booted = 0;
	g_nsnap = 0;
	{
		const char * store_dir = agent_store_dir();
		plat_mkdir( store_dir );
		g_sys = sys_session_new( store_dir );
	}
	if( !g_sys )
	{
		err_resp( out, "store_error", "could not open field store" );
		return 0;
	}
	sys_session_set_firmware( g_sys, firmware );
	if( ram_bytes > 0 )
		sys_session_set_ram_mb( g_sys, (uint32_t)( ram_bytes / 1048576.0 ) );
	if( halt_marker )
		sys_session_set_halt_marker( g_sys, halt_marker );
	sys_session_set_media( g_sys, media_cdrom );
	{
		int brc = sys_session_boot( g_sys, image_path );
		if( brc == SYS_BOOT_UNAVAILABLE )
		{
			/* the honest structured refusal (Part 4 item 1c): the
			 * Shuttle session's child-process model is Linux-only
			 * in this build, refused by name through the protocol */
			err_resp( out, "core_unavailable", "core \"x86_64sys\" (PHI SHUTTLE) is Linux-only in this build: its session runs the converted Bochs as a child process (fork/exec), which this platform build does not provide — use the Linux build for this core" );
			return 0;
		}
		if( brc != 0 )
		{
			err_resp( out, "io_error", "could not read disk image file (or firmware ROM)" );
			return 0;
		}
	}
	g_core = 2;
	g_booted = 1;
	fj_buf_add( out, "{\"ok\":true,\"booted\":true" );
	add_state_fields_sys( out, g_sys );
	add_uart_field_sys( out, g_sys );
	fj_buf_add( out, "}" );
	return 0;
}

static int cmd_run_sys( const fj_value * cmd, fj_buf * out )
{
	const char * status = "running";
	int ret;
	(void)cmd;
	g_sys->out_len = 0;
	ret = sys_session_run( g_sys );
	if( ret == SYS_RET_HALTED ) status = "exited";
	else if( ret == SYS_RET_GATE_CLOSED ) status = "gate_closed";
	else if( ret == SYS_RET_FAULT ) status = "fault";
	{
		char tmp[64];
		fj_buf_add( out, "{\"ok\":true,\"status\":" );
		fj_buf_add_json_string( out, status );
		fj_buf_add( out, ",\"executed\":1" );
		snprintf( tmp, sizeof( tmp ), ",\"input_delivered\":%llu", (unsigned long long)g_sys->input_delivered );
		fj_buf_add( out, tmp );
		add_state_fields_sys( out, g_sys );
		add_uart_field_sys( out, g_sys );
		fj_buf_add( out, "}" );
	}
	return 0;
}

/* console_input / console_read — the Shuttle's serial console
 * (x86_64sys only). console_input stages keystroke bytes for the
 * next run ({"data_hex":"..."} or {"data":"..."}); at the run they
 * are delivered to the guest's COM1 and the run response reports
 * "input_delivered". console_read returns captured console bytes
 * by offset ({"offset":N,"len":M}; len defaults to the rest of the
 * capture, capped at 1 MiB like read). */
static int cmd_console_input( const fj_value * cmd, fj_buf * out )
{
	const fj_value * v;
	uint8_t * buf = NULL;
	size_t len = 0;
	char tmp[64];
	if( g_core != 2 )
	{
		err_resp( out, "bad_request", "console_input belongs to the x86_64sys core (the Shuttle's serial console); boot that core to type at its guest" );
		return 0;
	}
	if( ( v = fj_obj_get( cmd, "data_hex" ) ) && v->type == FJ_STR )
	{
		buf = (uint8_t *)malloc( strlen( v->str ) / 2 + 1 );
		if( !buf || fj_hex_decode( v->str, buf, strlen( v->str ) / 2 + 1, &len ) == 0 )
		{
			free( buf );
			err_resp( out, "bad_request", "data_hex is not valid hex" );
			return 0;
		}
	}
	else if( ( v = fj_obj_get( cmd, "data" ) ) && v->type == FJ_STR )
	{
		len = strlen( v->str );
		buf = (uint8_t *)malloc( len ? len : 1 );
		if( !buf ) { err_resp( out, "bad_request", "out of memory" ); return 0; }
		memcpy( buf, v->str, len );
	}
	else
	{
		err_resp( out, "bad_request", "console_input needs \"data_hex\" or \"data\"" );
		return 0;
	}
	if( sys_session_console_input( g_sys, buf, len ) != 0 )
	{
		free( buf );
		err_resp( out, "bad_request", "could not stage console input" );
		return 0;
	}
	free( buf );
	snprintf( tmp, sizeof( tmp ), "{\"ok\":true,\"staged\":%lu}", (unsigned long)g_sys->input_len );
	fj_buf_add( out, tmp );
	return 0;
}

static int cmd_console_read( const fj_value * cmd, fj_buf * out )
{
	const fj_value * v;
	uint64_t offset = 0, want = 0;
	uint8_t * buf;
	size_t n;
	char tmp[96];
	if( g_core != 2 )
	{
		err_resp( out, "bad_request", "console_read belongs to the x86_64sys core (the Shuttle's serial console); boot that core to read its console" );
		return 0;
	}
	if( ( v = fj_obj_get( cmd, "offset" ) ) ) parse_u64( v, &offset );
	if( ( v = fj_obj_get( cmd, "len" ) ) ) parse_u64( v, &want );
	if( want == 0 || want > 1048576 ) want = 1048576;
	buf = (uint8_t *)malloc( (size_t)want );
	if( !buf ) { err_resp( out, "bad_request", "out of memory" ); return 0; }
	n = sys_session_console_read( g_sys, offset, buf, (size_t)want );
	snprintf( tmp, sizeof( tmp ), "{\"ok\":true,\"offset\":%llu,\"total\":%llu,\"data_hex\":\"",
		(unsigned long long)offset, (unsigned long long)g_sys->console_len );
	fj_buf_add( out, tmp );
	{
		fj_buf b2;
		fj_buf_init( &b2 );
		fj_hex_encode( buf, n, &b2 );
		fj_buf_add( out, b2.buf ? b2.buf : "" );
		fj_buf_free( &b2 );
	}
	free( buf );
	fj_buf_add( out, "\"}" );
	return 0;
}

/* disasm — the Zydis-backed trace/diagnose tool (stage 5).
 * Two forms: {"cmd":"disasm","data_hex":"...","address":A,
 * "mode":16|32|64} decodes explicit bytes (no boot needed); and
 * {"cmd":"disasm","addr":A,"len":N,"mode":...} reads N bytes
 * from the live x86_64 (blink) session's guest memory at VA A
 * and decodes them at that address. Diagnose only — Zydis is
 * never called from any core's execution path. */
static int cmd_disasm( const fj_value * cmd, fj_buf * out )
{
	const fj_value * v;
	uint8_t * bytes = NULL;
	size_t len = 0;
	uint64_t address = 0;
	int mode = 64;
	int from_session = 0;
	static fv_disasm_insn insns[FV_DISASM_MAX_INSNS];
	int n, i;

	if( ( v = fj_obj_get( cmd, "mode" ) ) )
	{
		uint64_t m;
		if( parse_u64( v, &m ) != 0 || ( m != 16 && m != 32 && m != 64 ) )
		{
			err_resp( out, "bad_request", "disasm mode must be 16, 32 or 64" );
			return 0;
		}
		mode = (int)m;
	}
	if( ( v = fj_obj_get( cmd, "data_hex" ) ) && v->type == FJ_STR )
	{
		bytes = (uint8_t *)malloc( strlen( v->str ) / 2 + 1 );
		if( !bytes || fj_hex_decode( v->str, bytes, strlen( v->str ) / 2 + 1, &len ) == 0 || len == 0 || len > 4096 )
		{
			free( bytes );
			err_resp( out, "bad_request", "disasm data_hex must be valid hex, 1..4096 bytes" );
			return 0;
		}
		if( ( v = fj_obj_get( cmd, "address" ) ) ) parse_u64( v, &address );
	}
	else if( ( v = fj_obj_get( cmd, "addr" ) ) )
	{
		uint64_t addr, dlen;
		const fj_value * lv = fj_obj_get( cmd, "len" );
		if( !lv || parse_u64( v, &addr ) != 0 || parse_u64( lv, &dlen ) != 0 || dlen == 0 || dlen > 4096 )
		{
			err_resp( out, "bad_request", "disasm needs addr and len (1..4096) for the session form" );
			return 0;
		}
		if( !g_booted || g_core != 1 || !g_x64 )
		{
			err_resp( out, "not_booted", "disasm addr/len form needs a live x86_64 session; boot core \"x86_64\" first (or pass data_hex)" );
			return 0;
		}
		bytes = (uint8_t *)malloc( (size_t)dlen );
		if( !bytes ) { err_resp( out, "oom", "out of memory" ); return 0; }
		if( x64_session_read( g_x64, addr, bytes, (size_t)dlen ) != 0 )
		{
			free( bytes );
			err_resp( out, "range_error", "read outside the guest's mapped memory" );
			return 0;
		}
		len = (size_t)dlen;
		address = addr;
		from_session = 1;
	}
	else
	{
		err_resp( out, "bad_request", "disasm needs data_hex, or addr+len against a live x86_64 session" );
		return 0;
	}
	n = fv_disasm( bytes, len, address, mode, insns, FV_DISASM_MAX_INSNS );
	if( n <= 0 )
	{
		free( bytes );
		err_resp( out, "bad_request", "bytes do not decode as x86 instructions in that mode" );
		return 0;
	}
	fj_buf_add( out, "{\"ok\":true,\"disasm\":{\"mode\":" );
	{
		char tmp[128];
		snprintf( tmp, sizeof( tmp ), "%d,\"source\":\"%s\",\"count\":%d,\"instructions\":[",
			mode, from_session ? "x86_64-session" : "data_hex", n );
		fj_buf_add( out, tmp );
	}
	{
		size_t off = 0;
		for( i = 0; i < n; i++ )
		{
			char tmp[256];
			fj_buf b2 = { 0, 0, 0 };
			if( i ) fj_buf_add( out, "," );
			fj_hex_encode( bytes + off, insns[i].length, &b2 );
			snprintf( tmp, sizeof( tmp ), "{\"addr\":%llu,\"len\":%u,\"bytes\":",
				(unsigned long long)insns[i].address, insns[i].length );
			fj_buf_add( out, tmp );
			fj_buf_add_json_string( out, b2.buf ? b2.buf : "" );
			fj_buf_free( &b2 );
			fj_buf_add( out, ",\"mnemonic\":" );
			fj_buf_add_json_string( out, insns[i].mnemonic );
			fj_buf_add( out, ",\"text\":" );
			fj_buf_add_json_string( out, insns[i].text );
			fj_buf_add( out, "}" );
			off += insns[i].length;
		}
	}
	free( bytes );
	fj_buf_add( out, "]}}" );
	return 0;
}

/* boot for the x86_64 core: the image is a statically-linked
 * x86_64 Linux ELF. RAM size does not apply (the guest addresses
 * its own space; pages land in the field as they commit). */
static int cmd_boot_x64( const fj_value * cmd, fj_buf * out )
{
	const fj_value * v;
	uint8_t * image = NULL;
	size_t image_len = 0;
	const char * image_path = NULL;
	int rc;

	v = fj_obj_get( cmd, "image_hex" );
	if( v && v->type == FJ_STR )
	{
		image = (uint8_t *)malloc( strlen( v->str ) / 2 + 1 );
		if( !image || fj_hex_decode( v->str, image, strlen( v->str ) / 2 + 1, &image_len ) == 0 )
		{
			free( image );
			err_resp( out, "bad_request", "image_hex is not valid hex" );
			return 0;
		}
	}
	else if( ( v = fj_obj_get( cmd, "image" ) ) && v->type == FJ_STR )
	{
		image_path = v->str;
		image = read_whole_file( v->str, &image_len );
		if( !image ) { err_resp_diag( out, "io_error", "could not read image file", image_path, NULL, 0, 0 ); return 0; }
	}
	else
	{
		err_resp( out, "bad_request", "boot needs \"image\" (path) or \"image_hex\"" );
		return 0;
	}

	if( g_sess ) { vm_session_free( g_sess ); g_sess = NULL; }
	if( g_x64 ) { x64_session_free( g_x64 ); g_x64 = NULL; }
	if( g_sys ) { sys_session_free( g_sys ); g_sys = NULL; }
	g_booted = 0;
	g_nsnap = 0;
	{
		const char * store_dir = agent_store_dir();
		plat_mkdir( store_dir );
		g_x64 = x64_session_new( store_dir );
	}
	if( !g_x64 )
	{
		err_resp_diag( out, "store_error", "could not open field store", image_path, image, image_len, 0 );
		free( image );
		return 0;
	}
	rc = x64_session_boot( g_x64, image, image_len );
	free( image );
	if( rc != 0 )
	{
		err_resp_diag( out, rc == -2 ? "bad_image" : "boot_failed",
			rc == -2 ? "the image is not an x86_64 ELF (ELFCLASS64, EM_X86_64)" : "x86_64 boot failed",
			image_path, NULL, 0, 0 );
		return 0;
	}
	g_core = 1;
	g_booted = 1;
	fj_buf_add( out, "{\"ok\":true,\"booted\":true" );
	add_state_fields_x64( out, g_x64 );
	add_uart_field_x64( out, g_x64 );
	fj_buf_add( out, "}" );
	return 0;
}

static int cmd_boot( const fj_value * cmd, fj_buf * out )
{
	const fj_value * v;
	uint64_t ram = 64ull * 1024 * 1024;
	uint8_t * image = NULL;
	size_t image_len = 0;
	const char * image_path = NULL;
	const char * cmdline = NULL;
	const fj_value * dtbv;
	int dtb_mode = 0; /* 0 default, 1 hex, 2 disable */
	uint8_t * dtb = NULL;
	size_t dtb_len = 0;
	vm_io io;

	/* the store directory is created up front (as the session
	 * block below also does), so a boot failure's diagnosis sees
	 * the store exactly as the boot itself would find it */
	plat_mkdir( agent_store_dir() );

	v = fj_obj_get( cmd, "ram" );
	if( v ) { uint64_t r; if( parse_u64( v, &r ) == 0 && r ) ram = r; }
	v = fj_obj_get( cmd, "cmdline" );
	if( v && v->type == FJ_STR ) cmdline = v->str;

	v = fj_obj_get( cmd, "image_hex" );
	if( v && v->type == FJ_STR )
	{
		image = (uint8_t *)malloc( strlen( v->str ) / 2 + 1 );
		if( !image || fj_hex_decode( v->str, image, strlen( v->str ) / 2 + 1, &image_len ) == 0 )
		{
			free( image );
			err_resp( out, "bad_request", "image_hex is not valid hex" );
			return 0;
		}
	}
	else if( ( v = fj_obj_get( cmd, "image" ) ) && v->type == FJ_STR )
	{
		image_path = v->str;
		image = read_whole_file( v->str, &image_len );
		if( !image ) { err_resp_diag( out, "io_error", "could not read image file", image_path, NULL, 0, ram ); return 0; }
	}
	else
	{
		err_resp( out, "bad_request", "boot needs \"image\" (path) or \"image_hex\"" );
		return 0;
	}
	if( (long long)image_len > (long long)ram )
	{
		err_resp_diag( out, "bad_request", "image does not fit in ram", image_path, image, image_len, ram );
		free( image );
		return 0;
	}
	dtbv = fj_obj_get( cmd, "dtb" );
	if( dtbv && dtbv->type == FJ_STR && strcmp( dtbv->str, "disable" ) == 0 ) dtb_mode = 2;
	else if( ( dtbv = fj_obj_get( cmd, "dtb_hex" ) ) && dtbv->type == FJ_STR )
	{
		dtb = (uint8_t *)malloc( strlen( dtbv->str ) / 2 + 1 );
		if( !dtb || fj_hex_decode( dtbv->str, dtb, strlen( dtbv->str ) / 2 + 1, &dtb_len ) == 0 )
		{
			free( image ); free( dtb );
			err_resp( out, "bad_request", "dtb_hex is not valid hex" );
			return 0;
		}
		dtb_mode = 1;
	}

	if( g_sess ) { vm_session_free( g_sess ); g_sess = NULL; g_booted = 0; g_nsnap = 0; }
	if( g_x64 ) { x64_session_free( g_x64 ); g_x64 = NULL; }
	if( g_sys ) { sys_session_free( g_sys ); g_sys = NULL; }
	g_core = 0;
	{
		const char * store_dir = agent_store_dir();
		plat_mkdir( store_dir );
		io.uart_out = agent_uart_out;
		io.kb_hit = agent_kb_hit;
		io.kb_read = agent_kb_read;
		io.text_out = agent_text_out;
		io.ctx = NULL;
		g_sess = vm_session_new( store_dir, (uint32_t)ram, &io );
	}
	if( !g_sess )
	{
		err_resp_diag( out, "store_error", "could not open field store", image_path, image, image_len, ram );
		free( image ); free( dtb );
		return 0;
	}
	g_cap.len = 0;
	if( vm_session_boot( g_sess, image, image_len, dtb_mode == 2 ? NULL : dtb,
		dtb_mode == 2 ? (size_t)-1 : ( dtb_mode == 1 ? dtb_len : 0 ), cmdline ) != 0 )
	{
		err_resp_diag( out, "boot_failed", "boot failed", image_path, image, image_len, ram );
		free( image ); free( dtb );
		return 0;
	}
	free( image );
	free( dtb );
	g_booted = 1;
	g_time_base = vm_session_cycles( g_sess );
	g_time_granted = 0;
	g_budget_total = 0;
	g_split_open = 0;
	g_split_start = 0;
	g_split_exec = 0;
	g_block_spent = 0;
	{
		char tmp[96];
		fj_buf_add( out, "{\"ok\":true,\"booted\":true" );
		snprintf( tmp, sizeof( tmp ), ",\"ram\":%llu,\"dtb_ptr\":%llu", (unsigned long long)ram, (unsigned long long)g_sess->dtb_ptr );
		fj_buf_add( out, tmp );
		add_state_fields( out, g_sess );
		add_uart_field( out );
		fj_buf_add( out, "}" );
	}
	return 0;
}

/* diagnose: the staged boot diagnosis (diagnose.h). Runs before
 * boot or against the live session; never disturbs the session —
 * the boot/steps stages probe in a throwaway store. The report is
 * the response. */
static int cmd_diagnose( const fj_value * cmd, fj_buf * out )
{
	uint64_t ram = 64ull * 1024 * 1024;
	uint8_t * image = NULL;
	size_t image_len = 0;
	const char * image_path = NULL;
	const fj_value * v;
	const char * store_dir = agent_store_dir();
	int ok = 0;
	char * diag;

	v = fj_obj_get( cmd, "ram" );
	if( v ) { uint64_t r; if( parse_u64( v, &r ) == 0 && r ) ram = r; }
	v = fj_obj_get( cmd, "image_hex" );
	if( v && v->type == FJ_STR )
	{
		image = (uint8_t *)malloc( strlen( v->str ) / 2 + 1 );
		if( !image || fj_hex_decode( v->str, image, strlen( v->str ) / 2 + 1, &image_len ) == 0 )
		{
			free( image );
			err_resp( out, "bad_request", "image_hex is not valid hex" );
			return 0;
		}
	}
	else if( ( v = fj_obj_get( cmd, "image" ) ) && v->type == FJ_STR )
	{
		image_path = v->str; /* the diagnosis reads it (and reports IMAGE_UNREADABLE itself) */
	}
	plat_mkdir( store_dir );
	diag = vm_diagnose_json( store_dir, g_booted ? g_sess : NULL, image_path, image, image_len, (uint32_t)ram, agent_diag_other(), &ok );
	(void)ok;
	fj_buf_add( out, diag ? diag : "{}" );
	free( diag );
	free( image );
	return 0;
}

static int cmd_run( const fj_value * cmd, fj_buf * out )
{
	uint64_t budget = 1024, done = 0;
	const fj_value * v = fj_obj_get( cmd, "steps" );
	const char * status = "running";
	if( v ) parse_u64( v, &budget );
	g_cap.len = 0;
	/* a powered-off machine does not run again: the frontend
	 * exits its loop on POWEROFF and never steps the guest past
	 * the finisher write. Without this guard a run call on a
	 * powered-off session kept stepping the guest's end loop,
	 * which re-printed its tail against the still-advancing
	 * timer (measured by the Monte Carlo diagnosis, 2026-12-09:
	 * W1 at cycles 4958 returned a further "TFIRED=........\n
	 * DONE\n" per extra run call, the value changing per call).
	 * The inert response matches the frontend: status poweroff,
	 * executed 0, no new guest output. */
	if( g_sess->powered_off )
	{
		fj_buf_add( out, "{\"ok\":true,\"status\":\"poweroff\",\"executed\":0" );
		add_state_fields( out, g_sess );
		add_uart_field( out );
		fj_buf_add( out, "}" );
		return 0;
	}
	while( done < budget )
	{
		/* step on the session's 1024 grid (see g_budget_total):
		 * the first step completes the current block, the rest
		 * are full blocks, and only the call's own tail is partial */
		uint64_t room = 1024 - ( g_budget_total % 1024 );
		uint64_t want = budget - done;
		int chunk = (int)( want < room ? want : room );
		int aligned = ( g_budget_total % 1024 ) == 0;
		uint32_t elapsed = 0;
		uint64_t block_start = 0;
		uint32_t save_matchl = 0, save_matchh = 0;
		int shadowed = 0;
		int ret;
		if( aligned )
		{
			/* a canonical chunk — the start of a block call, as
			 * the frontend issues it: grant elapsed exactly as
			 * the frontend's -l mode (cycles executed so far
			 * minus cycles already granted as time — upstream's
			 * lastTime accumulation), carried in the session
			 * ledger (g_time_base / g_time_granted) so it
			 * survives across run calls. */
			elapsed = (uint32_t)( ( vm_session_cycles( g_sess ) - g_time_base ) - g_time_granted );
			g_time_granted += elapsed;
			block_start = vm_session_cycles( g_sess );
			g_block_spent = 0; /* a fresh block starts unspent */
		}
		else if( g_block_spent )
		{
			/* this block was spent by an early return in an
			 * earlier chunk (see g_block_spent): its remaining
			 * budget is spent exactly as the unsplit block
			 * call's was — count the chunk and step nothing. */
			done += (uint64_t)chunk;
			g_budget_total += (uint64_t)chunk;
			if( (uint64_t)chunk == room ) { g_block_spent = 0; g_split_open = 0; }
			continue;
		}
		else if( g_split_open )
		{
			/* a continuation of a split block. Rewind the
			 * guest-visible cycle counter to the block's start
			 * value before stepping, so a rdcycle anywhere in
			 * the block reads the block-start value exactly as
			 * it does inside the unsplit block call (the core
			 * latches cyclel at step-call ends; the tail call's
			 * end latched it mid-block). Repaired to the true
			 * total after the step, below. */
			vm_session_set_cycles( g_sess, g_split_start );
			/* Shadow the timer match for this one step call if
			 * its prologue would take the timer trap: the
			 * unsplit block call has no prologue here, so a
			 * deadline the guest armed mid-block (a CLINT
			 * timermatch write in the tail segment, interrupts
			 * enabled there) must wait for the next block, as
			 * it does in the unsplit run. With the match zeroed
			 * the prologue finds no deadline and executes; the
			 * match is restored after the step unless the
			 * guest rewrote it during the step, in which case
			 * the guest's value stands. Named exposure: a
			 * guest read of mtimecmp inside such a segment
			 * reads 0 instead of the armed value. */
			if( ( g_sess->core->timermatchl || g_sess->core->timermatchh ) &&
				( g_sess->core->timerh > g_sess->core->timermatchh ||
					( g_sess->core->timerh == g_sess->core->timermatchh &&
						g_sess->core->timerl > g_sess->core->timermatchl ) ) &&
				( g_sess->core->mie & ( 1 << 7 ) ) && ( g_sess->core->mstatus & 0x8 ) )
			{
				save_matchl = g_sess->core->timermatchl;
				save_matchh = g_sess->core->timermatchh;
				g_sess->core->timermatchl = 0;
				g_sess->core->timermatchh = 0;
				shadowed = 1;
			}
		}
		/* a continuation grants nothing (elapsed stays 0): the
		 * block's elapsed was granted at its start, and the core
		 * applies a step call's whole elapsed at its start, so
		 * granting here would move the guest timer mid-block
		 * and deliver a deadline at the split point instead of
		 * the block boundary (Monte Carlo diagnosis 2026-12-09,
		 * MC-F2: 14 of 40 randomised Linux partitions diverged
		 * in clock trajectory, endpoint cycles -526..+1560,
		 * guest output identical). With elapsed 0 the timer
		 * stays latched at the block-start value for the whole
		 * block, as it does inside the unsplit block call. */
		ret = vm_session_step( g_sess, elapsed, chunk );
		done += (uint64_t)chunk;
		g_budget_total += (uint64_t)chunk;
		if( shadowed && g_sess->core->timermatchl == 0 && g_sess->core->timermatchh == 0 )
		{
			g_sess->core->timermatchl = save_matchl;
			g_sess->core->timermatchh = save_matchh;
		}
		{
			uint64_t cyc_after = vm_session_cycles( g_sess );
			uint64_t executed = aligned ? cyc_after - block_start
				: ( g_split_open ? cyc_after - g_split_start : 0 );
			if( ret == 1 )
			{
				/* WFI: the guest is asleep and the block call
				 * ends here; time passes by the phantom advance
				 * — the canonical block's 1024 cycles, the
				 * frontend's per-flip grant, never the
				 * operator's chunk size, which is an artefact
				 * of the partition. For a continuation the
				 * advance is folded into the split repair
				 * below instead of applied here. */
				if( aligned )
					vm_session_set_cycles( g_sess, cyc_after + 1024 );
				g_block_spent = 1;
			}
			else if( ret == 0 && executed < (uint64_t)chunk )
				/* the step call returned early out of its
				 * instruction loop — a trap taken at its
				 * prologue (zero executed) or a trap break
				 * inside it: the block call is spent at this
				 * point, exactly as the unsplit call returns
				 * there (see g_block_spent). */
				g_block_spent = 1;
			/* split-block bookkeeping (MC-F2): close out a
			 * split block segment, or open a split when a
			 * canonical chunk ends a run call mid-block with
			 * the block fully executed. */
			if( !aligned && g_split_open )
			{
				g_split_exec += executed + ( ret == 1 ? 1024 : 0 );
				vm_session_set_cycles( g_sess, g_split_start + g_split_exec );
				if( (uint64_t)chunk == room ) { g_split_open = 0; g_block_spent = 0; }
			}
			else if( aligned && ret == 0 && chunk < 1024 && executed == (uint64_t)chunk )
			{
				g_split_open = 1;
				g_split_start = block_start;
				g_split_exec = (uint64_t)chunk;
			}
		}
		if( ret == 1 ) continue;
		if( ret == VM_RET_POWEROFF ) { status = "poweroff"; break; }
		if( ret == VM_RET_RESTART ) { status = "restart"; break; }
		if( ret == VM_RET_GATE_CLOSED ) { status = "gate_closed"; break; }
		if( ret != 0 ) { status = "fault"; break; }
	}
	/* the finisher write can land in the same chunk the budget
	 * ends in, exiting the loop by budget with the session
	 * already powered off; the response must not then call the
	 * machine "running" while its own state fields report
	 * powered_off (Monte Carlo diagnosis, 2026-12-09: a 99999-
	 * step W1 run returned the full transcript with status
	 * "running" and powered_off true). */
	if( g_sess->powered_off ) status = "poweroff";
	vm_session_sync( g_sess );
	{
		char tmp[128];
		fj_buf_add( out, "{\"ok\":true,\"status\":" );
		fj_buf_add_json_string( out, status );
		snprintf( tmp, sizeof( tmp ), ",\"executed\":%llu", (unsigned long long)done );
		fj_buf_add( out, tmp );
		add_state_fields( out, g_sess );
		add_uart_field( out );
		fj_buf_add( out, "}" );
	}
	return 0;
}

static int cmd_run_x64( const fj_value * cmd, fj_buf * out )
{
	uint64_t budget = 1024, done = 0;
	const fj_value * v = fj_obj_get( cmd, "steps" );
	const char * status = "running";
	if( v ) parse_u64( v, &budget );
	g_x64->out_len = 0;
	while( done < budget )
	{
		uint64_t chunk = budget - done;
		uint64_t executed = 0;
		int ret;
		if( chunk > 8192 ) chunk = 8192;
		ret = x64_session_run( g_x64, chunk, &executed );
		done += executed;
		if( ret == X64_RET_EXITED ) { status = "exited"; break; }
		if( ret == X64_RET_GATE_CLOSED ) { status = "gate_closed"; break; }
		if( ret == X64_RET_FAULT ) { status = "fault"; break; }
		if( executed == 0 ) break;
	}
	x64_session_sync( g_x64 );
	{
		char tmp[128];
		fj_buf_add( out, "{\"ok\":true,\"status\":" );
		fj_buf_add_json_string( out, status );
		snprintf( tmp, sizeof( tmp ), ",\"executed\":%llu", (unsigned long long)done );
		fj_buf_add( out, tmp );
		add_state_fields_x64( out, g_x64 );
		add_uart_field_x64( out, g_x64 );
		fj_buf_add( out, "}" );
	}
	return 0;
}

/* batch — one call carries many commands; one combined result
 * comes back. Sub-commands run in order through handle_command
 * (each enforces its own rules, the boot gate included) and the
 * batch stops at the first failure (its result is included,
 * "completed" says how many ran). Nested batch and halt are
 * refused inside a batch. Dispatched BEFORE the boot gate: a
 * batch's first sub-command may be the boot itself — the pattern
 * the one-shot mode (agent --once) is built on. (Found by the
 * 2026-12-08 harness check: dispatched after the gate, a batch
 * opening with boot was refused not_booted on a fresh daemon.) */
static int cmd_batch( const fj_value * cmd, fj_buf * out )
{
	const fj_value * arr = fj_obj_get( cmd, "commands" );
	size_t i, n;
	int completed = 0;
	char tmp[64];
	if( !arr || arr->type != FJ_ARR )
	{
		err_resp( out, "bad_request", "batch needs a \"commands\" array" );
		return 0;
	}
	n = arr->count;
	fj_buf_add( out, "{\"ok\":true,\"results\":[" );
	for( i = 0; i < n; i++ )
	{
		fj_buf sub = { 0, 0, 0 };
		const fj_value * subcmd = arr->items[i];
		const fj_value * sc = ( subcmd && subcmd->type == FJ_OBJ ) ? fj_obj_get( subcmd, "cmd" ) : NULL;
		int failed;
		if( sc && sc->type == FJ_STR && ( strcmp( sc->str, "batch" ) == 0 || strcmp( sc->str, "halt" ) == 0 ) )
			err_resp( &sub, "bad_request", "batch and halt are not allowed inside a batch" );
		else
			handle_command( subcmd, &sub );
		if( i ) fj_buf_add( out, "," );
		fj_buf_add( out, sub.buf ? sub.buf : "{\"ok\":false}" );
		failed = ( sub.buf && strncmp( sub.buf, "{\"ok\":false", 11 ) == 0 );
		fj_buf_free( &sub );
		completed++;
		if( failed ) break;
	}
	snprintf( tmp, sizeof( tmp ), "],\"completed\":%d}", completed );
	fj_buf_add( out, tmp );
	return 0;
}

static int handle_command( const fj_value * cmd, fj_buf * out )
{
	const fj_value * cv;
	const char * name;
	if( !cmd || cmd->type != FJ_OBJ )
	{
		err_resp( out, "bad_request", "command must be a JSON object" );
		return 0;
	}
	cv = fj_obj_get( cmd, "cmd" );
	if( !cv || cv->type != FJ_STR )
	{
		err_resp( out, "bad_request", "missing \"cmd\" string" );
		return 0;
	}
	name = cv->str;

	if( strcmp( name, "halt" ) == 0 )
	{
		if( g_sess ) { vm_session_free( g_sess ); g_sess = NULL; }
		if( g_x64 ) { x64_session_free( g_x64 ); g_x64 = NULL; }
		if( g_sys ) { sys_session_free( g_sys ); g_sys = NULL; }
		g_booted = 0;
		fj_buf_add( out, "{\"ok\":true,\"halted\":true}" );
		return 1;
	}
	if( strcmp( name, "boot" ) == 0 )
	{
		const fj_value * corev = fj_obj_get( cmd, "core" );
		if( corev && corev->type == FJ_STR )
		{
			if( strcmp( corev->str, "x86_64" ) == 0 ) return cmd_boot_x64( cmd, out );
			if( strcmp( corev->str, "x86_64sys" ) == 0 ) return cmd_boot_sys( cmd, out );
			if( strcmp( corev->str, "riscv32" ) != 0 )
			{
				err_resp( out, "bad_request", "core must be \"riscv32\", \"x86_64\" or \"x86_64sys\"" );
				return 0;
			}
		}
		return cmd_boot( cmd, out );
	}
	if( strcmp( name, "diagnose" ) == 0 ) return cmd_diagnose( cmd, out );
	if( strcmp( name, "disasm" ) == 0 ) return cmd_disasm( cmd, out );
	if( strcmp( name, "batch" ) == 0 ) return cmd_batch( cmd, out );
	if( !g_booted || ( g_core == 0 && !g_sess ) || ( g_core == 1 && !g_x64 ) || ( g_core == 2 && !g_sys ) )
	{
		err_resp( out, "not_booted", "no machine is booted; send boot first" );
		return 0;
	}

	if( strcmp( name, "console_input" ) == 0 ) return cmd_console_input( cmd, out );
	if( strcmp( name, "console_read" ) == 0 ) return cmd_console_read( cmd, out );
	if( strcmp( name, "gpus" ) == 0 )
	{
		fj_buf_add( out, "{\"ok\":true" );
		if( g_core == 1 ) add_gpus_fields( out, &g_x64->gpu, g_x64->coherence );
		else if( g_core == 2 ) add_gpus_fields( out, &g_sys->gpu, g_sys->coherence );
		else add_gpus_fields( out, &g_sess->gpu, g_sess->coherence );
		fj_buf_add( out, "}" );
		return 0;
	}
	if( strcmp( name, "run" ) == 0 )
	{
		if( g_core == 1 ) return cmd_run_x64( cmd, out );
		if( g_core == 2 ) return cmd_run_sys( cmd, out );
		return cmd_run( cmd, out );
	}
	if( strcmp( name, "state" ) == 0 )
	{
		fj_buf_add( out, "{\"ok\":true" );
		if( g_core == 1 ) add_state_fields_x64( out, g_x64 );
		else if( g_core == 2 ) add_state_fields_sys( out, g_sys );
		else
		{
			vm_session_refresh_dynamics( g_sess );
			add_state_fields( out, g_sess );
		}
		fj_buf_add( out, "}" );
		return 0;
	}
	if( strcmp( name, "stats" ) == 0 )
	{
		char tmp[256];
		int i;
		if( g_core == 2 )
		{
			fj_buf_add( out, "{\"ok\":true" );
			snprintf( tmp, sizeof( tmp ), ",\"step_calls\":%ld,\"store_entries\":%lu",
				g_sys->step_calls, (unsigned long)g_sys->store->count );
			fj_buf_add( out, tmp );
			snprintf( tmp, sizeof( tmp ), ",\"pages\":%lu,\"store_bytes\":%llu",
				(unsigned long)g_sys->npages,
				(unsigned long long)g_sys->store->payload_end );
			fj_buf_add( out, tmp );
			snprintf( tmp, sizeof( tmp ), ",\"mmio_detail\":{\"handler\":%llu,\"port_inp\":%llu,\"port_outp\":%llu}",
				(unsigned long long)g_sys->mmio_count,
				(unsigned long long)g_sys->port_inp, (unsigned long long)g_sys->port_outp );
			fj_buf_add( out, tmp );
			snprintf( tmp, sizeof( tmp ), ",\"dispatch\":{\"field_gpu\":%ld,\"field_core\":%ld,\"field_aux\":%ld}",
				g_sys->dispatch_count[0], g_sys->dispatch_count[1], g_sys->dispatch_count[2] );
			fj_buf_add( out, tmp );
			add_state_fields_sys( out, g_sys );
			fj_buf_add( out, "}" );
			return 0;
		}
		if( g_core == 1 )
		{
			fj_buf_add( out, "{\"ok\":true" );
			snprintf( tmp, sizeof( tmp ), ",\"instructions\":%llu,\"step_calls\":%ld,\"syscalls\":%llu,\"store_entries\":%lu",
				(unsigned long long)g_x64->instructions, g_x64->step_calls,
				(unsigned long long)g_x64->syscalls, (unsigned long)g_x64->store->count );
			fj_buf_add( out, tmp );
			snprintf( tmp, sizeof( tmp ), ",\"pages\":%lu,\"huge_pages\":%d,\"store_bytes\":%llu",
				(unsigned long)g_x64->npages, g_x64->huge_pages,
				(unsigned long long)g_x64->store->payload_end );
			fj_buf_add( out, tmp );
			snprintf( tmp, sizeof( tmp ), ",\"dispatch\":{\"field_gpu\":%ld,\"field_core\":%ld,\"field_aux\":%ld}",
				g_x64->dispatch_count[0], g_x64->dispatch_count[1], g_x64->dispatch_count[2] );
			fj_buf_add( out, tmp );
			add_state_fields_x64( out, g_x64 );
			fj_buf_add( out, "}" );
			return 0;
		}
		fj_buf_add( out, "{\"ok\":true" );
		snprintf( tmp, sizeof( tmp ), ",\"instructions\":%llu,\"step_calls\":%ld,\"resolves\":%ld,\"cache_hits\":%ld,\"store_entries\":%lu",
			(unsigned long long)g_sess->instructions, g_sess->step_calls,
			g_sess->mem->resolves, g_sess->mem->cache_hits, (unsigned long)g_sess->store->count );
		fj_buf_add( out, tmp );
		{
			/* the addressing summary the front end's state panel
			 * shows: how many of the machine's regions have landed
			 * their own field address (the rest still point at the
			 * resting payload), and the store's payload size. The
			 * directory is addressing — counting it moves nothing. */
			int ri, landed = 0;
			for( ri = 0; ri < g_sess->mem->nregions; ri++ )
				if( strcmp( fm_guestmem_region_address( g_sess->mem, ri ), g_sess->mem->rest_address ) != 0 ) landed++;
			snprintf( tmp, sizeof( tmp ), ",\"regions\":%d,\"regions_landed\":%d,\"store_bytes\":%llu",
				g_sess->mem->nregions, landed, (unsigned long long)g_sess->store->payload_end );
			fj_buf_add( out, tmp );
		}
		fj_buf_add( out, ",\"mmio\":{" );
		{
			static const char * names[4] = { "uart", "clint", "syscon", "other" };
			for( i = 0; i < 4; i++ )
			{
				snprintf( tmp, sizeof( tmp ), "%s\"%s\":%ld", i ? "," : "", names[i], g_sess->mmio_count[i] );
				fj_buf_add( out, tmp );
			}
			fj_buf_add( out, "}" );
		}
		snprintf( tmp, sizeof( tmp ), ",\"dispatch\":{\"field_gpu\":%ld,\"field_core\":%ld,\"field_aux\":%ld}",
			g_sess->dispatch_count[0], g_sess->dispatch_count[1], g_sess->dispatch_count[2] );
		fj_buf_add( out, tmp );
		add_state_fields( out, g_sess );
		fj_buf_add( out, "}" );
		return 0;
	}
	if( strcmp( name, "read" ) == 0 )
	{
		uint64_t addr, len;
		const fj_value * v = fj_obj_get( cmd, "addr" );
		const fj_value * lv = fj_obj_get( cmd, "len" );
		uint8_t * buf;
		if( !v || parse_u64( v, &addr ) != 0 || !lv || parse_u64( lv, &len ) != 0 || len > 1024 * 1024 )
		{
			err_resp( out, "bad_request", "read needs addr and len (<= 1 MiB)" );
			return 0;
		}
		buf = (uint8_t *)malloc( (size_t)len ? (size_t)len : 1 );
		if( !buf ) { err_resp( out, "oom", "out of memory" ); return 0; }
		if( ( g_core == 1 ? x64_session_read( g_x64, addr, buf, (size_t)len )
			: g_core == 2 ? sys_session_read( g_sys, addr, buf, (size_t)len )
			: fm_guestmem_read( g_sess->mem, guest_offset( addr ), buf, (size_t)len ) ) != 0 )
		{
			free( buf );
			err_resp( out, "range_error", g_core == 1 ? "read outside the guest's mapped memory" : g_core == 2 ? "read outside guest RAM" : "read outside guest RAM" );
			return 0;
		}
		fj_buf_add( out, "{\"ok\":true,\"data_hex\":" );
		{
			fj_buf b2 = { 0, 0, 0 };
			fj_hex_encode( buf, (size_t)len, &b2 );
			fj_buf_add_json_string( out, b2.buf ? b2.buf : "" );
			fj_buf_free( &b2 );
		}
		free( buf );
		fj_buf_add( out, "}" );
		return 0;
	}
	if( strcmp( name, "write" ) == 0 )
	{
		uint64_t addr;
		const fj_value * v = fj_obj_get( cmd, "addr" );
		const fj_value * dv = fj_obj_get( cmd, "data_hex" );
		uint8_t * buf;
		size_t len = 0;
		char tmp[64];
		if( !v || parse_u64( v, &addr ) != 0 || !dv || dv->type != FJ_STR )
		{
			err_resp( out, "bad_request", "write needs addr and data_hex" );
			return 0;
		}
		buf = (uint8_t *)malloc( strlen( dv->str ) / 2 + 1 );
		if( !buf || fj_hex_decode( dv->str, buf, strlen( dv->str ) / 2 + 1, &len ) == 0 )
		{
			free( buf );
			err_resp( out, "bad_request", "data_hex is not valid hex" );
			return 0;
		}
		if( ( g_core == 1 ? x64_session_write( g_x64, addr, buf, len )
			: g_core == 2 ? sys_session_write( g_sys, addr, buf, len )
			: fm_guestmem_write( g_sess->mem, guest_offset( addr ), buf, len ) ) != 0 )
		{
			free( buf );
			err_resp( out, "range_error", g_core == 1 ? "write outside the guest's mapped memory" : "write outside guest RAM" );
			return 0;
		}
		free( buf );
		if( g_core == 1 ) x64_session_sync( g_x64 ); /* a write returns only once it is in the field */
		else if( g_core == 2 ) sys_session_sync( g_sys ); /* a write returns only once it is in the field */
		else vm_session_sync( g_sess ); /* a write returns only once it is in the field */
		fj_buf_add( out, "{\"ok\":true" );
		snprintf( tmp, sizeof( tmp ), ",\"written\":%lu}", (unsigned long)len );
		fj_buf_add( out, tmp );
		return 0;
	}
	if( strcmp( name, "read_field" ) == 0 )
	{
		const fj_value * v = fj_obj_get( cmd, "address" );
		uint8_t * payload;
		size_t plen = 0;
		double coh;
		int verified;
		fm_store * store = g_core == 1 ? g_x64->store : g_core == 2 ? g_sys->store : g_sess->store;
		if( !v || v->type != FJ_STR || strlen( v->str ) != 64 )
		{
			err_resp( out, "bad_request", "read_field needs a 256-bit hex \"address\"" );
			return 0;
		}
		verified = fm_verify_address( store, v->str );
		coh = fm_coherence( store, v->str );
		payload = NULL;
		if( fm_resolve( store, v->str, &payload, &plen ) != 0 || !payload )
		{
			err_resp( out, "not_found", "no payload at that field address" );
			return 0;
		}
		fj_buf_add( out, "{\"ok\":true,\"length\":" );
		{
			char tmp[96];
			snprintf( tmp, sizeof( tmp ), "%lu,\"coherence\":%.17g,\"verified\":%s,\"data_hex\":",
				(unsigned long)plen, coh, verified ? "true" : "false" );
			fj_buf_add( out, tmp );
		}
		{
			fj_buf b2 = { 0, 0, 0 };
			fj_hex_encode( payload, plen, &b2 );
			fj_buf_add_json_string( out, b2.buf ? b2.buf : "" );
			fj_buf_free( &b2 );
		}
		free( payload );
		fj_buf_add( out, "}" );
		return 0;
	}
	if( strcmp( name, "sync" ) == 0 )
	{
		char tmp[96];
		double c = g_core == 1 ? x64_session_sync( g_x64 ) : g_core == 2 ? sys_session_sync( g_sys ) : vm_session_sync( g_sess );
		snprintf( tmp, sizeof( tmp ), "{\"ok\":true,\"coherence\":%.17g}", c );
		fj_buf_add( out, tmp );
		return 0;
	}
	if( strcmp( name, "snapshot" ) == 0 )
	{
		const fj_value * v = fj_obj_get( cmd, "name" );
		if( !v || v->type != FJ_STR || !v->str[0] )
		{
			err_resp( out, "bad_request", "snapshot needs a name" );
			return 0;
		}
		if( g_core == 1 ) do_snapshot_x64( v->str, out );
		else if( g_core == 2 ) do_snapshot_sys( v->str, out );
		else do_snapshot( v->str, out );
		return 0;
	}
	if( strcmp( name, "restore" ) == 0 )
	{
		const fj_value * v = fj_obj_get( cmd, "name" );
		if( !v || v->type != FJ_STR || !v->str[0] )
		{
			err_resp( out, "bad_request", "restore needs a name" );
			return 0;
		}
		if( g_core == 1 ) do_restore_x64( v->str, out );
		else if( g_core == 2 ) do_restore_sys( v->str, out );
		else do_restore( v->str, out );
		return 0;
	}
	err_resp( out, "unknown_command", "no such command" );
	return 0;
}

int agent_handle_line( const char * line, fj_buf * out )
{
	fj_value * cmd;
	char errbuf[128];
	int exit_now = 0;
	errbuf[0] = 0;
	cmd = fj_parse( line, errbuf, sizeof( errbuf ) );
	if( !cmd )
	{
		err_resp( out, "parse_error", errbuf[0] ? errbuf : "invalid JSON" );
	}
	else
	{
		exit_now = handle_command( cmd, out );
		fj_free( cmd );
	}
	return exit_now;
}

int agent_main( int argc, char ** argv )
{
	char * line;
	/* unbuffered-ish line protocol */
	setvbuf( stdin, NULL, _IOLBF, 0 );
	setvbuf( stdout, NULL, _IOLBF, 0 );
	if( argc > 2 && strcmp( argv[2], "--once" ) == 0 )
	{
		/* one-shot mode: one command in, one response out, exit.
		 * The command is argv[3], or one line read from stdin when
		 * argv[3] is absent or "-" (the pipe form). State does not
		 * persist between invocations — use "batch" to do several
		 * steps (boot, run, state) inside the one command. */
		char * owned = NULL;
		const char * oneshot = NULL;
		fj_buf out = { 0, 0, 0 };
		if( argc > 3 && strcmp( argv[3], "-" ) != 0 ) oneshot = argv[3];
		else
		{
			owned = read_line( stdin );
			oneshot = owned;
		}
		if( !oneshot || !oneshot[0] )
		{
			fprintf( stderr, "usage: field-vm agent --once '<json-command>'\n" );
			free( owned );
			return 2;
		}
		agent_handle_line( (char *)oneshot, &out );
		fputs( out.buf ? out.buf : "{}", stdout );
		fputc( '\n', stdout );
		fflush( stdout );
		fj_buf_free( &out );
		free( owned );
		if( g_sess ) { vm_session_free( g_sess ); g_sess = NULL; }
		if( g_x64 ) { x64_session_free( g_x64 ); g_x64 = NULL; }
		if( g_sys ) { sys_session_free( g_sys ); g_sys = NULL; }
		return 0;
	}
	while( ( line = read_line( stdin ) ) != NULL )
	{
		fj_buf out = { 0, 0, 0 };
		int exit_now = 0;
		if( line[0] == 0 ) { free( line ); continue; }
		exit_now = agent_handle_line( line, &out );
		fputs( out.buf ? out.buf : "{}", stdout );
		fputc( '\n', stdout );
		fflush( stdout );
		fj_buf_free( &out );
		free( line );
		if( exit_now ) break;
	}
	if( g_sess ) vm_session_free( g_sess );
	return 0;
}
