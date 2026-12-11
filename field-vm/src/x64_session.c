/* x64_session.c — see x64_session.h. */
#include "x64_session.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/* ---------------- dynamics (anchored direct form, as vm_session) ---------------- */

void x64_session_refresh( x64_session * s )
{
	s->coherence = fgpu_eq1_at( s->dyn_anchor_c, s->dyn_agreement,
		s->machine_step - s->dyn_anchor_step );
	fgpu_serve( &s->gpu, FGPU_CLASS_EQ1, s->coherence );
	s->emergence = fgpu_eq2_emergence( s->coherence, s->machine_step );
	fgpu_serve( &s->gpu, FGPU_CLASS_EQ2, s->emergence );
	s->phase = fm_phase_at( s->machine_step );
	fgpu_serve( &s->gpu, FGPU_CLASS_PHASE, s->phase );
}

static void x64_reanchor( x64_session * s, double agreement )
{
	double settled = fgpu_eq1_at( s->dyn_anchor_c, s->dyn_agreement,
		s->machine_step - s->dyn_anchor_step );
	double stepped = ( 1.0 / FM_PHI ) * settled + agreement * ( 1.0 - 1.0 / FM_PHI );
	if( stepped > 1.0 ) stepped = 1.0;
	if( stepped <= 0.0 ) stepped = 1.0 / (double)( s->machine_step + 1 ); /* never zero */
	s->dyn_anchor_c = stepped;
	s->dyn_anchor_step = s->machine_step;
	s->dyn_agreement = agreement;
	s->last_agreement = agreement;
	x64_session_refresh( s );
}

/* ---------------- page directory ---------------- */

static x64_page_ref * x64_find_page( x64_session * s, uint64_t va )
{
	size_t i;
	for( i = 0; i < s->npages; i++ )
		if( s->pages[i].va == va ) return &s->pages[i];
	return NULL;
}

static void x64_land_page_cb( void * ctx, uint64_t va, const uint8_t * page );

/* VA-set collector for the snapshot-restore coverage check */
typedef struct {
	uint64_t * vas;
	size_t n, cap;
} fvx_collect;

static void fvx_collect_cb( void * ctx, uint64_t va, const uint8_t * page )
{
	fvx_collect * c = (fvx_collect *)ctx;
	(void)page;
	if( c->n == c->cap )
	{
		size_t nc = c->cap ? c->cap * 2 : 1024;
		uint64_t * nv = (uint64_t *)realloc( c->vas, nc * sizeof( uint64_t ) );
		if( !nv ) return;
		c->vas = nv;
		c->cap = nc;
	}
	c->vas[c->n++] = va;
}

static int fvx_contains( const uint64_t * vas, size_t n, uint64_t va )
{
	size_t i;
	for( i = 0; i < n; i++ )
		if( vas[i] == va ) return 1;
	return 0;
}

typedef struct {
	x64_session * s;
	double sum;
	long counted;
} x64_sync_ctx;

static void x64_land_page_cb( void * ctx, uint64_t va, const uint8_t * page )
{
	x64_sync_ctx * c = (x64_sync_ctx *)ctx;
	x64_session * s = c->s;
	x64_page_ref * ref = x64_find_page( s, va );
	if( ref )
	{
		/* unchanged pages keep their address: resolve and compare */
		uint8_t * cur = NULL;
		size_t cur_len = 0;
		if( fm_resolve( s->store, ref->address, &cur, &cur_len ) == 0 && cur &&
			cur_len == 4096 && memcmp( cur, page, 4096 ) == 0 )
		{
			free( cur );
			c->sum += fm_coherence( s->store, ref->address );
			c->counted++;
			return;
		}
		free( cur );
	}
	{
		char name[96];
		char address[65];
		int unit, kind;
		snprintf( name, sizeof( name ), "x64/page/%llx", (unsigned long long)va );
		if( fm_land( s->store, name, page, 4096, address ) != 0 ) return;
		fm_dispatch_unit( address, &unit, &kind, NULL );
		s->dispatch_count[kind]++;
		if( !ref )
		{
			if( s->npages == s->cappages )
			{
				size_t nc = s->cappages ? s->cappages * 2 : 256;
				x64_page_ref * np = (x64_page_ref *)realloc( s->pages, nc * sizeof( x64_page_ref ) );
				if( !np ) return;
				s->pages = np;
				s->cappages = nc;
			}
			ref = &s->pages[s->npages++];
			ref->va = va;
		}
		snprintf( ref->address, sizeof( ref->address ), "%s", address );
		c->sum += fm_coherence( s->store, address );
		c->counted++;
	}
}

double x64_session_sync( x64_session * s )
{
	x64_sync_ctx c;
	double agreement;
	if( !s->mach ) return s->last_agreement;
	c.s = s;
	c.sum = 0.0;
	c.counted = 0;
	s->huge_pages = 0;
	fv_machine_walk_pages( s->mach, x64_land_page_cb, &c, &s->huge_pages );
	agreement = c.counted ? c.sum / (double)c.counted : 1.0;
	fgpu_serve( &s->gpu, FGPU_CLASS_CARRIER, agreement );
	fm_store_flush( s->store );
	x64_reanchor( s, agreement );
	return agreement;
}

/* ---------------- lifecycle ---------------- */

x64_session * x64_session_new( const char * store_dir )
{
	x64_session * s = (x64_session *)calloc( 1, sizeof( x64_session ) );
	if( !s ) return NULL;
	s->store = fm_store_open( store_dir );
	if( !s->store ) { free( s ); return NULL; }
	fm_store_set_deferred( s->store, 1 );
	s->machine_step = 1; /* the walk starts at step 1: zero does not exist */
	s->coherence = 1.0;
	s->dyn_anchor_c = 1.0;
	s->dyn_anchor_step = 1;
	s->dyn_agreement = 1.0;
	s->last_agreement = 1.0;
	fgpu_context_init( &s->gpu, s->store, "x64" );
	fm_set_digest_hook( fgpu_digest_hook, NULL );
	fgpu_set_active( &s->gpu );
	s->emergence = fgpu_eq2_emergence( 1.0, 1 );
	s->phase = fm_phase_at( 1 );
	{
		size_t n = strlen( store_dir );
		s->staging_path = (char *)malloc( n + 24 );
		snprintf( s->staging_path, n + 24, "%s.x64-stage.elf", store_dir );
	}
	return s;
}

void x64_session_free( x64_session * s )
{
	if( !s ) return;
	fgpu_set_active( NULL );
	if( s->mach ) { x64_session_sync( s ); fv_machine_free( s->mach ); }
	if( s->staging_path ) { remove( s->staging_path ); free( s->staging_path ); }
	free( s->pages );
	free( s->out );
	if( s->store ) fm_store_close( s->store );
	free( s );
}

static int x64_is_elf64( const uint8_t * image, size_t len )
{
	if( len < 20 ) return 0;
	if( image[0] != 0x7F || image[1] != 'E' || image[2] != 'L' || image[3] != 'F' ) return 0;
	if( image[4] != 2 ) return 0; /* ELFCLASS64 */
	if( image[18] != 0x3E || image[19] != 0 ) return 0; /* EM_X86_64 */
	return 1;
}

int x64_session_boot( x64_session * s, const uint8_t * image, size_t image_len )
{
	FILE * f;
	int unit, kind;
	if( !x64_is_elf64( image, image_len ) ) return -2;
	if( s->mach ) { fv_machine_free( s->mach ); s->mach = NULL; }
	s->npages = 0;
	s->exited = 0;
	s->exit_code = 0;
	s->halt_code = 0;
	s->instructions = 0;
	s->step_calls = 0;
	s->syscalls = 0;
	if( fm_land( s->store, "guest-x64/image", image, image_len, s->image_address ) != 0 ) return -1;
	fm_dispatch_unit( s->image_address, &unit, &kind, NULL );
	s->dispatch_count[kind]++;
	/* blink's loader needs a filesystem path: the landed image is
	 * staged to a file beside the store for the load. The store
	 * remains the canonical residence (named divergence). The
	 * loader also requires the file to be executable. */
	f = fopen( s->staging_path, "wb" );
	if( !f ) return -1;
	if( image_len && fwrite( image, 1, image_len, f ) != image_len ) { fclose( f ); return -1; }
	fclose( f );
	chmod( s->staging_path, 0755 );
	s->mach = fv_machine_new();
	if( !s->mach ) return -1;
	fgpu_set_active( &s->gpu );
	if( fv_machine_load( s->mach, s->staging_path ) != 0 ) return -1;
	s->booted = 1;
	s->machine_step = 1;
	s->coherence = 1.0;
	s->dyn_anchor_c = 1.0;
	s->dyn_anchor_step = 1;
	s->dyn_agreement = 1.0;
	x64_session_sync( s );
	x64_session_refresh( s );
	return 0;
}

/* ---------------- console capture ---------------- */

static void x64_drain( x64_session * s )
{
	uint8_t buf[16384];
	int n;
	while( ( n = fv_machine_read_output( s->mach, buf, sizeof( buf ) ) ) > 0 )
	{
		if( s->out_len + (size_t)n > s->out_cap )
		{
			size_t nc = s->out_cap ? s->out_cap * 2 : 65536;
			while( nc < s->out_len + (size_t)n ) nc *= 2;
			s->out = (uint8_t *)realloc( s->out, nc );
			if( !s->out ) { s->out_len = 0; s->out_cap = 0; return; }
			s->out_cap = nc;
		}
		memcpy( s->out + s->out_len, buf, (size_t)n );
		s->out_len += (size_t)n;
	}
}

/* ---------------- run ---------------- */

int x64_session_run( x64_session * s, uint64_t budget, uint64_t * executed )
{
	uint64_t done = 0;
	int status = X64_RET_RUNNING;
	if( !s->booted || !s->mach ) { if( executed ) *executed = 0; return X64_RET_FAULT; }
	if( s->exited ) { if( executed ) *executed = 0; return X64_RET_EXITED; }
	if( s->emergence < FM_COHERENCE_THRESHOLD )
	{
		if( executed ) *executed = 0;
		return X64_RET_GATE_CLOSED; /* the machine does not run on
		 * incoherent memory, same gate as the RISC-V core */
	}
	fgpu_set_active( &s->gpu );
	fv_run_begin( s->mach );
	while( done < budget )
	{
		int r = fv_machine_step( s->mach );
		done++;
		if( r == 1 ) { status = X64_RET_EXITED; s->exited = 1; s->exit_code = fv_machine_exit_code( s->mach ); break; }
		if( r == 2 ) { status = X64_RET_FAULT; s->halt_code = fv_machine_halt_code( s->mach ); break; }
		if( ( done & 0xFFF ) == 0 ) x64_drain( s );
	}
	fv_run_end( s->mach );
	x64_drain( s );
	s->instructions += done;
	s->step_calls++;
	s->syscalls = fv_machine_syscalls( s->mach );
	s->machine_step++;
	x64_session_refresh( s );
	if( executed ) *executed = done;
	return status;
}

/* ---------------- guest memory access ---------------- */

int x64_session_read( x64_session * s, uint64_t va, uint8_t * out, size_t len )
{
	/* after guest exit the address space is upstream's to tear
	 * down (its exit path never expects the machine to be used
	 * again): raw VA access is refused, cleanly — the landed
	 * pages remain readable through the field store itself */
	if( !s->mach || s->exited ) return -1;
	return fv_machine_copy_from( s->mach, va, out, len );
}

int x64_session_write( x64_session * s, uint64_t va, const uint8_t * in, size_t len )
{
	uint64_t a;
	if( !s->mach || s->exited ) return -1;
	/* CopyToUser faults the host on read-only guest pages
	 * (RELRO, file-backed text): refuse the write instead */
	for( a = va & ~4095ull; a < va + len; a += 4096 )
		if( fv_machine_page_writable( s->mach, a ) != 1 ) return -1;
	if( fv_machine_copy_to( s->mach, va, in, len ) != 0 ) return -1;
	fv_machine_invalidate( s->mach );
	return 0;
}

/* ---------------- snapshot payload (FVX1) ----------------
 * "FVX1" | u32 state_len | state blob | i64 machine_step |
 * f64 coherence | f64 emergence | f64 agreement | u64 instructions |
 * u32 npages | npages x (u64 va | 65-byte field address) */

int x64_session_serialize( x64_session * s, uint8_t ** out, size_t * out_len )
{
	int state_len = fv_machine_state_size();
	size_t len = 4 + 4 + (size_t)state_len + 8 + 8 + 8 + 8 + 8 + 4 + s->npages * ( 8 + 65 );
	uint8_t * buf = (uint8_t *)malloc( len );
	uint8_t * p = buf;
	uint32_t v32;
	size_t i;
	if( !buf ) return -1;
	memcpy( p, "FVX1", 4 ); p += 4;
	v32 = (uint32_t)state_len; memcpy( p, &v32, 4 ); p += 4;
	if( fv_machine_save_state( s->mach, p, (size_t)state_len ) < 0 ) { free( buf ); return -1; }
	p += state_len;
	memcpy( p, &s->machine_step, 8 ); p += 8;
	memcpy( p, &s->coherence, 8 ); p += 8;
	memcpy( p, &s->emergence, 8 ); p += 8;
	memcpy( p, &s->last_agreement, 8 ); p += 8;
	memcpy( p, &s->instructions, 8 ); p += 8;
	v32 = (uint32_t)s->npages; memcpy( p, &v32, 4 ); p += 4;
	for( i = 0; i < s->npages; i++ )
	{
		memcpy( p, &s->pages[i].va, 8 ); p += 8;
		memcpy( p, s->pages[i].address, 65 ); p += 65;
	}
	*out = buf;
	*out_len = len;
	return 0;
}

int x64_session_deserialize( x64_session * s, const uint8_t * payload, size_t len )
{
	const uint8_t * p = payload;
	uint32_t state_len, npages, i;
	int state_size = fv_machine_state_size();
	/* the restore target must be a live machine (mid-run) or a
	 * freshly booted one: after guest exit the address space is
	 * upstream's to tear down, so restoring into it is refused,
	 * cleanly (see x64_session_read) */
	if( !s->mach || s->exited ) return -1;
	if( len < 4 + 4 || memcmp( p, "FVX1", 4 ) != 0 ) return -1;
	p += 4;
	memcpy( &state_len, p, 4 ); p += 4;
	if( (int)state_len != state_size ) return -1;
	if( len < 4 + 4 + (size_t)state_len + 8 + 8 + 8 + 8 + 8 + 4 ) return -1;
	{
		const uint8_t * sp = p; /* CPU-state blob: applied last,
		 * after the page writes succeed */
		uint64_t d_step, d_ins;
		double d_coh, d_em, d_agr;
		p += state_len;
		memcpy( &d_step, p, 8 ); p += 8;
		memcpy( &d_coh, p, 8 ); p += 8;
		memcpy( &d_em, p, 8 ); p += 8;
		memcpy( &d_agr, p, 8 ); p += 8;
		memcpy( &d_ins, p, 8 ); p += 8;
		memcpy( &npages, p, 4 ); p += 4;
		if( len != 4 + 4 + (size_t)state_len + 8 + 8 + 8 + 8 + 8 + 4 + (size_t)npages * ( 8 + 65 ) ) return -1;
		/* write every landed page back into the target machine.
		 * COVERAGE RULE: every snapshot page must be PRESENT in
		 * the target's address space — a page the target has not
		 * materialised (e.g. heap the guest has not brk'd into
		 * existence yet) cannot be written, and restoring the
		 * CPU's brk over unmapped pages crashes the guest's
		 * fault path, so the restore is refused whole, before
		 * anything is written. In practice: restore into the
		 * same live session (rewind), or into a machine that has
		 * itself run far enough to materialise the same space.
		 * Pages present but read-only (RELRO, file-backed text)
		 * are image-determined — the same bytes in any machine
		 * booted from this image — and CopyToUser would fault
		 * the host on them; they are counted, not written. */
		{
			fvx_collect col;
			int huge = 0, wrc, i2;
			memset( &col, 0, sizeof( col ) );
			wrc = fv_machine_walk_pages( s->mach, fvx_collect_cb, &col, &huge );
			if( wrc < 0 ) { free( col.vas ); return -1; }
			for( i2 = 0; i2 < (int)npages; i2++ )
			{
				uint64_t va;
				memcpy( &va, p + (size_t)i2 * ( 8 + 65 ), 8 );
				if( !fvx_contains( col.vas, col.n, va ) ) { free( col.vas ); return -1; }
			}
			free( col.vas );
		}
		s->restore_written = 0;
		s->restore_skipped = 0;
		s->npages = 0;
		for( i = 0; i < npages; i++ )
		{
			uint64_t va;
			char address[65];
			uint8_t * bytes = NULL;
			size_t blen = 0;
			memcpy( &va, p, 8 ); p += 8;
			memcpy( address, p, 65 ); p += 65;
			address[64] = 0;
			if( fm_resolve( s->store, address, &bytes, &blen ) != 0 || !bytes || blen != 4096 )
			{
				free( bytes );
				return -1;
			}
			if( fv_machine_page_writable( s->mach, va ) == 1 )
			{
				if( fv_machine_copy_to( s->mach, va, bytes, 4096 ) != 0 ) { free( bytes ); return -1; }
				s->restore_written++;
			}
			else s->restore_skipped++;
			free( bytes );
			if( s->npages == s->cappages )
			{
				size_t nc = s->cappages ? s->cappages * 2 : 256;
				x64_page_ref * np = (x64_page_ref *)realloc( s->pages, nc * sizeof( x64_page_ref ) );
				if( !np ) return -1;
				s->pages = np;
				s->cappages = nc;
			}
			s->pages[s->npages].va = va;
			snprintf( s->pages[s->npages].address, 65, "%s", address );
			s->npages++;
		}
		if( fv_machine_restore_state( s->mach, sp, state_len ) != 0 ) return -1;
		fv_machine_invalidate( s->mach );
		s->machine_step = (long long)d_step;
		s->coherence = d_coh;
		s->emergence = d_em;
		s->last_agreement = d_agr;
		s->instructions = d_ins;
	}
	s->dyn_anchor_c = s->coherence;
	s->dyn_anchor_step = s->machine_step;
	s->dyn_agreement = s->last_agreement;
	s->exited = 0;
	x64_session_refresh( s );
	return 0;
}
