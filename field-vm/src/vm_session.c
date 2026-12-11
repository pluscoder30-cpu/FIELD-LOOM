/* vm_session.c — see vm_session.h. The core instantiation lives
 * here, mirroring upstream mini-rv32ima.c's structure (the includer
 * defines the override macros, then the header), with the memory
 * bus routed to the field and the platform split replaced by the
 * session's io callbacks. */
#include "vm_session.h"

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "default64mbdtc.h"

static vm_session * g_sess;

static uint32_t HandleException( uint32_t ir, uint32_t retval );
static uint32_t HandleControlStore( uint32_t addy, uint32_t val );
static uint32_t HandleControlLoad( uint32_t addy );
static void HandleOtherCSRWrite( fm_guestmem * image, uint16_t csrno, uint32_t value );
static int32_t HandleOtherCSRRead( fm_guestmem * image, uint16_t csrno );

/* The bus: there is no flat image. Every load/store resolves
 * through field addressing (field_memory.h). */
#define MINIRV32_CUSTOM_MEMORY_BUS
#define MINIRV32_STORE4( ofs, val ) fm_store4( image, ofs, val )
#define MINIRV32_STORE2( ofs, val ) fm_store2( image, ofs, val )
#define MINIRV32_STORE1( ofs, val ) fm_store1( image, ofs, val )
#define MINIRV32_LOAD4( ofs ) fm_load4( image, ofs )
#define MINIRV32_LOAD2( ofs ) fm_load2( image, ofs )
#define MINIRV32_LOAD1( ofs ) fm_load1( image, ofs )
#define MINIRV32_LOAD2_SIGNED( ofs ) (int16_t)fm_load2( image, ofs )
#define MINIRV32_LOAD1_SIGNED( ofs ) (int8_t)fm_load1( image, ofs )

#define MINIRV32_DECORATE static
#define MINIRV32WARN( ... ) /* C99 variadic form; upstream's own default is the GNU named form */
#define MINI_RV32_RAM_SIZE g_sess->ram_amt
#define MINIRV32_IMPLEMENTATION
#define MINIRV32_POSTEXEC( pc, ir, retval ) { if( retval > 0 ) { if( g_sess->fail_on_all_faults ) { g_sess->io.text_out( g_sess->io.ctx, "FAULT\n" ); return 3; } else retval = HandleException( ir, retval ); } }
#define MINIRV32_HANDLE_MEM_STORE_CONTROL( addy, val ) if( HandleControlStore( addy, val ) ) return val;
#define MINIRV32_HANDLE_MEM_LOAD_CONTROL( addy, rval ) rval = HandleControlLoad( addy );
#define MINIRV32_OTHERCSR_WRITE( csrno, value ) HandleOtherCSRWrite( image, csrno, value );
#define MINIRV32_OTHERCSR_READ( csrno, value ) value = HandleOtherCSRRead( image, csrno );

#include "mini-rv32ima.h"

/* ---------------- devices (upstream semantics, dispatch recorded) ---------------- */

static int vm_dev_index( uint32_t addy )
{
	if( addy >= 0x10000000 && addy < 0x10100000 ) return 0; /* UART 8250 */
	if( addy >= 0x11000000 && addy < 0x11010000 ) return 1; /* CLINT */
	if( addy == 0x11100000 ) return 2;                      /* syscon */
	return 3;                                               /* other MMIO */
}

static void vm_record_mmio( vm_session * s, uint32_t addy )
{
	int dev = vm_dev_index( addy );
	int unit, kind;
	double phase;
	s->mmio_count[dev]++;
	fm_dispatch_unit( s->dev_addr[dev], &unit, &kind, &phase );
	s->dispatch_count[kind]++;
	(void)unit;
	(void)phase;
}

static uint32_t HandleException( uint32_t ir, uint32_t code )
{
	/* Upstream: "Weird opcode emitted by duktape on exit" — code 3
	 * is passed through unchanged, as is every other code. */
	(void)ir;
	return code;
}

static uint32_t HandleControlStore( uint32_t addy, uint32_t val )
{
	vm_session * s = g_sess;
	vm_record_mmio( s, addy );
	if( addy == 0x10000000 ) /* UART 8250 / 16550 Data Buffer */
	{
		s->io.uart_out( s->io.ctx, (int)( val & 0xFF ) );
	}
	else if( addy == 0x11004004 ) /* CLNT */
		s->core->timermatchh = val;
	else if( addy == 0x11004000 ) /* CLNT */
		s->core->timermatchl = val;
	else if( addy == 0x11100000 ) /* SYSCON (reboot, poweroff, etc.) */
	{
		s->core->pc = s->core->pc + 4;
		return val; /* NOTE: PC will be PC of Syscon. */
	}
	return 0;
}

static uint32_t HandleControlLoad( uint32_t addy )
{
	vm_session * s = g_sess;
	vm_record_mmio( s, addy );
	/* Emulating a 8250 / 16550 UART (upstream expressions kept,
	 * including the EOF behaviour of the keyboard callbacks). */
	if( addy == 0x10000005 )
		return (uint32_t)( 0x60 | s->io.kb_hit( s->io.ctx ) );
	else if( addy == 0x10000000 && s->io.kb_hit( s->io.ctx ) )
		return (uint32_t)s->io.kb_read( s->io.ctx );
	else if( addy == 0x1100bffc ) /* CLINT mtime high */
		return s->core->timerh;
	else if( addy == 0x1100bff8 ) /* CLINT mtime low */
		return s->core->timerl;
	return 0;
}

static void HandleOtherCSRWrite( fm_guestmem * image, uint16_t csrno, uint32_t value )
{
	vm_session * s = g_sess;
	char buf[64];
	if( csrno == 0x136 )
	{
		snprintf( buf, sizeof( buf ), "%d", (int)value );
		s->io.text_out( s->io.ctx, buf );
	}
	else if( csrno == 0x137 )
	{
		snprintf( buf, sizeof( buf ), "%08x", value );
		s->io.text_out( s->io.ctx, buf );
	}
	else if( csrno == 0x138 )
	{
		/* Print "string" */
		uint32_t ptrstart = value - MINIRV32_RAM_IMAGE_OFFSET;
		uint32_t ptrend = ptrstart;
		if( ptrstart >= s->ram_amt )
		{
			snprintf( buf, sizeof( buf ), "DEBUG PASSED INVALID PTR (%08x)\n", value );
			s->io.text_out( s->io.ctx, buf );
		}
		else
		{
			while( ptrend < s->ram_amt )
			{
				uint8_t ch;
				if( fm_guestmem_read( image, ptrend, &ch, 1 ) != 0 || ch == 0 ) break;
				ptrend++;
			}
			if( ptrend != ptrstart )
			{
				uint32_t i;
				for( i = ptrstart; i < ptrend; i++ )
				{
					uint8_t ch;
					fm_guestmem_read( image, i, &ch, 1 );
					s->io.uart_out( s->io.ctx, ch );
				}
			}
		}
	}
	else if( csrno == 0x139 )
	{
		s->io.uart_out( s->io.ctx, (int)( value & 0xFF ) );
	}
}

static int32_t HandleOtherCSRRead( fm_guestmem * image, uint16_t csrno )
{
	vm_session * s = g_sess;
	(void)image;
	if( csrno == 0x140 )
	{
		if( !s->io.kb_hit( s->io.ctx ) ) return -1;
		return s->io.kb_read( s->io.ctx );
	}
	return 0;
}

/* ---------------- dynamics (Eq 1 / Eq 2, direct form) ----------------
 * The dynamics compute runs on the session's field Omega GPUs
 * (field_gpu.h) in the direct forms derived in
 * reports/direct-form-derivations.md: Eq 1 as its closed
 * trajectory from an anchor (SS1), Eq 2 as its direct gate
 * function (SS2), the phase walk as the layer's direct form
 * (SS3). No accumulation anywhere: the value at any step costs
 * O(1) evaluations regardless of the step's distance. */

double vm_eq2_emergence( double coherence_c, long long step )
{
	/* Eq 2's direct form lives on the GPU units now; this entry
	 * point (memtool / diagnose / checks) delegates to it. The
	 * formula is unchanged: lambda = 1, t0 = -5 (the addendum's
	 * named engineering choices); C_crit = 0.5618, his ruling. */
	return fgpu_eq2_emergence( coherence_c, step );
}

void vm_session_refresh_dynamics( vm_session * s )
{
	s->coherence = fgpu_eq1_at( s->dyn_anchor_c, s->dyn_agreement,
		s->machine_step - s->dyn_anchor_step );
	fgpu_serve( &s->gpu, FGPU_CLASS_EQ1, s->coherence );
	s->emergence = fgpu_eq2_emergence( s->coherence, s->machine_step );
	fgpu_serve( &s->gpu, FGPU_CLASS_EQ2, s->emergence );
	s->phase = fm_phase_at( s->machine_step );
	fgpu_serve( &s->gpu, FGPU_CLASS_PHASE, s->phase );
}

static void vm_dynamics_after_step( vm_session * s )
{
	s->machine_step++; /* advance the walk from its resting step (1):
	 * every step the dynamics land on is >= 1, zero does not exist.
	 * The step is the closed form's argument, not an accumulation. */
	vm_session_refresh_dynamics( s );
}

/* ---------------- session lifecycle ---------------- */

vm_session * vm_session_new( const char * store_dir, uint32_t ram_amt, const vm_io * io )
{
	static const char * dev_names[4] = { "dev/uart-8250", "dev/clint", "dev/syscon", "dev/mmio" };
	vm_session * s = (vm_session *)calloc( 1, sizeof( vm_session ) );
	int i;
	if( !s ) return NULL;
	s->store = fm_store_open( store_dir );
	if( !s->store ) { free( s ); return NULL; }
	s->ram_amt = ram_amt;
	if( io ) s->io = *io;
	s->core = (struct MiniRV32IMAState *)calloc( 1, sizeof( struct MiniRV32IMAState ) );
	/* device payloads land in the field; MMIO dispatch resolves
	 * across the constitution from their addresses */
	for( i = 0; i < 4; i++ )
		fm_land( s->store, dev_names[i], (const uint8_t *)dev_names[i], strlen( dev_names[i] ), s->dev_addr[i] );
	s->machine_step = 1; /* the walk starts at step 1, the resting
	 * step — zero does not exist (physics review fix, 2026-12-08:
	 * the session previously reported step 0 with step 1's phase) */
	s->coherence = 1.0;
	s->dyn_anchor_c = 1.0;
	s->dyn_anchor_step = 1;
	s->dyn_agreement = 1.0;
	/* the four field Omega GPUs: class payloads land in this
	 * session's store and route through the constitution; the
	 * store's digest work is served by the units from here on */
	fgpu_context_init( &s->gpu, s->store, "riscv" );
	fm_set_digest_hook( fgpu_digest_hook, NULL );
	fgpu_set_active( &s->gpu );
	s->emergence = vm_eq2_emergence( 1.0, 1 );
	s->phase = fm_phase_at( 1 );
	return s;
}

void vm_session_free( vm_session * s )
{
	if( !s ) return;
	fgpu_set_active( NULL ); /* the digest hook falls back to local, uncounted */
	if( s->mem ) { fm_guestmem_sync( s->mem ); fm_guestmem_free( s->mem ); }
	free( s->core );
	if( s->store ) fm_store_close( s->store );
	free( s );
}

int vm_session_boot( vm_session * s, const uint8_t * image, size_t image_len,
	const uint8_t * dtb, size_t dtb_len, const char * kernel_cmdline )
{
	uint32_t dtb_ptr = 0;
	if( s->mem ) { fm_guestmem_free( s->mem ); s->mem = NULL; }
	s->mem = fm_guestmem_new( s->store, s->ram_amt );
	if( !s->mem ) return -1;
	if( fm_guestmem_load_image( s->mem, image, image_len ) != 0 ) return -1;

	if( dtb_len == (size_t)-1 )
	{
		dtb_ptr = 0; /* DTB disabled */
	}
	else if( dtb )
	{
		dtb_ptr = s->ram_amt - (uint32_t)dtb_len - (uint32_t)sizeof( struct MiniRV32IMAState );
		if( fm_guestmem_write( s->mem, dtb_ptr, dtb, dtb_len ) != 0 ) return -1;
	}
	else
	{
		dtb_ptr = s->ram_amt - (uint32_t)sizeof( default64mbdtb ) - (uint32_t)sizeof( struct MiniRV32IMAState );
		if( fm_guestmem_write( s->mem, dtb_ptr, default64mbdtb, sizeof( default64mbdtb ) ) != 0 ) return -1;
		if( kernel_cmdline )
		{
			/* upstream: strncpy( ram + dtb_ptr + 0xc0, cmdline, 54 ) */
			char padded[54];
			size_t n = strlen( kernel_cmdline );
			memset( padded, 0, sizeof( padded ) );
			if( n > sizeof( padded ) ) n = sizeof( padded );
			memcpy( padded, kernel_cmdline, n );
			if( fm_guestmem_write( s->mem, dtb_ptr + 0xc0, (const uint8_t *)padded, sizeof( padded ) ) != 0 ) return -1;
		}
		/* upstream DTB RAM-size patch (default DTB only) */
		{
			uint32_t magic = fm_load4( s->mem, dtb_ptr + 0x13c );
			if( magic == 0x00c0ff03 )
			{
				uint32_t validram = dtb_ptr;
				uint32_t swapped = ( validram >> 24 ) | ( ( ( validram >> 16 ) & 0xff ) << 8 ) |
					( ( ( validram >> 8 ) & 0xff ) << 16 ) | ( ( validram & 0xff ) << 24 );
				fm_store4( s->mem, dtb_ptr + 0x13c, swapped );
			}
		}
	}

	/* The boot image of the core state, landed at the top of RAM —
	 * the bytes upstream's RAM-resident core starts from. (The live
	 * state itself is machine state now, not guest payload; see the
	 * report's named divergences.) */
	{
		uint8_t state_image[sizeof( struct MiniRV32IMAState )];
		uint32_t v;
		memset( state_image, 0, sizeof( state_image ) );
		v = MINIRV32_RAM_IMAGE_OFFSET;
		memcpy( state_image + offsetof( struct MiniRV32IMAState, pc ), &v, 4 );
		v = dtb_ptr ? dtb_ptr + MINIRV32_RAM_IMAGE_OFFSET : 0;
		memcpy( state_image + offsetof( struct MiniRV32IMAState, regs ) + 11 * 4, &v, 4 );
		v = 3; /* machine mode */
		memcpy( state_image + offsetof( struct MiniRV32IMAState, extraflags ), &v, 4 );
		if( fm_guestmem_write( s->mem, s->ram_amt - (uint32_t)sizeof( state_image ), state_image, sizeof( state_image ) ) != 0 ) return -1;
	}

	memset( s->core, 0, sizeof( struct MiniRV32IMAState ) );
	s->core->pc = MINIRV32_RAM_IMAGE_OFFSET;
	s->core->regs[10] = 0x00; /* hart ID */
	s->core->regs[11] = dtb_ptr ? dtb_ptr + MINIRV32_RAM_IMAGE_OFFSET : 0;
	s->core->extraflags |= 3; /* machine mode */
	s->dtb_ptr = dtb_ptr;
	s->booted = 1;
	s->powered_off = 0;
	fm_guestmem_sync( s->mem );
	/* a fresh boot re-anchors the dynamics at the resting step
	 * under the boot sync's measured agreement (1.0 for an intact
	 * image): the closed trajectory starts here */
	s->dyn_anchor_step = s->machine_step;
	s->dyn_anchor_c = s->coherence;
	s->dyn_agreement = s->mem->last_sync_coherence;
	vm_session_refresh_dynamics( s );
	return 0;
}

int vm_session_step( vm_session * s, uint32_t elapsed_us, int count )
{
	uint64_t before, after;
	int ret;
	if( !s->booted ) return VM_RET_FAULT;
	if( s->machine_step >= 1 && s->emergence < FM_COHERENCE_THRESHOLD )
		return VM_RET_GATE_CLOSED; /* the machine does not run on incoherent memory */
	g_sess = s;
	fgpu_set_active( &s->gpu ); /* this session's digests are its GPU jobs */
	before = vm_session_cycles( s );
	ret = MiniRV32IMAStep( s->core, s->mem, 0, elapsed_us, count );
	after = vm_session_cycles( s );
	s->instructions += ( after - before );
	s->step_calls++;
	vm_dynamics_after_step( s );
	if( ret == VM_RET_POWEROFF ) s->powered_off = 1;
	return ret;
}

double vm_session_sync( vm_session * s )
{
	double c = fm_guestmem_sync( s->mem );
	double settled, stepped;
	fgpu_set_active( &s->gpu );
	fgpu_serve( &s->gpu, FGPU_CLASS_CARRIER, c ); /* the agreement measurement is a carrier job */
	/* a sync is a fresh measurement, and the trajectory re-anchors
	 * on it — with exactly the pre-direct-form sync semantics: the
	 * value settles at the current step under the OLD agreement,
	 * ONE recursion step is taken under the fresh agreement, and
	 * that point becomes the new anchor (derivations SS1). */
	settled = fgpu_eq1_at( s->dyn_anchor_c, s->dyn_agreement,
		s->machine_step - s->dyn_anchor_step );
	stepped = ( 1.0 / FM_PHI ) * settled + c * ( 1.0 - 1.0 / FM_PHI );
	if( stepped > 1.0 ) stepped = 1.0;
	if( stepped <= 0.0 ) stepped = 1.0 / (double)( s->machine_step + 1 ); /* never zero */
	s->dyn_anchor_c = stepped;
	s->dyn_anchor_step = s->machine_step;
	s->dyn_agreement = c;
	vm_session_refresh_dynamics( s );
	return c;
}

uint64_t vm_session_cycles( const vm_session * s )
{
	return ( (uint64_t)s->core->cycleh << 32 ) | s->core->cyclel;
}

void vm_session_set_cycles( vm_session * s, uint64_t cycles )
{
	s->core->cyclel = (uint32_t)( cycles & 0xFFFFFFFF );
	s->core->cycleh = (uint32_t)( cycles >> 32 );
}
