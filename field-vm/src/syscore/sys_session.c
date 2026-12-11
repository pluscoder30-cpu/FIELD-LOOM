/* sys_session.c — see sys_session.h. Linux-only (fork/exec child),
 * like the blink core in this build. */
#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE 1
#include "sys_session.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#if !defined( _WIN32 )
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <sys/time.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <errno.h>
#endif

/* ---------------- dynamics (anchored direct form, as x64_session) ---------------- */

void sys_session_refresh( sys_session * s )
{
	s->coherence = fgpu_eq1_at( s->dyn_anchor_c, s->dyn_agreement,
		s->machine_step - s->dyn_anchor_step );
	fgpu_serve( &s->gpu, FGPU_CLASS_EQ1, s->coherence );
	s->emergence = fgpu_eq2_emergence( s->coherence, s->machine_step );
	fgpu_serve( &s->gpu, FGPU_CLASS_EQ2, s->emergence );
	s->phase = fm_phase_at( s->machine_step );
	fgpu_serve( &s->gpu, FGPU_CLASS_PHASE, s->phase );
}

static void sys_reanchor( sys_session * s, double agreement )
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
	sys_session_refresh( s );
}

/* ---------------- helpers ---------------- */

static uint8_t * read_whole( const char * path, size_t * out_len )
{
	FILE * f = fopen( path, "rb" );
	long n;
	uint8_t * buf;
	if( !f ) return NULL;
	fseek( f, 0, SEEK_END ); n = ftell( f ); fseek( f, 0, SEEK_SET );
	buf = (uint8_t *)malloc( n > 0 ? (size_t)n : 1 );
	if( !buf ) { fclose( f ); return NULL; }
	if( n > 0 && fread( buf, 1, (size_t)n, f ) != (size_t)n ) { free( buf ); fclose( f ); return NULL; }
	fclose( f );
	*out_len = (size_t)n;
	return buf;
}

static int write_whole( const char * path, const uint8_t * data, size_t len )
{
	FILE * f = fopen( path, "wb" );
	if( !f ) return -1;
	if( len && fwrite( data, 1, len, f ) != len ) { fclose( f ); return -1; }
	fclose( f );
	return 0;
}

static const char * sys_bochs_bin( void )
{
	const char * e = getenv( "FIELDVM_SYS_BOCHS" );
	if( e && e[0] ) return e;
	return "./build/bochs-sys/bochs";
}

static const char * sys_bios_dir( void )
{
	const char * e = getenv( "FIELDVM_SYS_BIOS_DIR" );
	if( e && e[0] ) return e;
	return "pristine/bochs-3.1/bios";
}

static const char * sys_firmware_dir( void )
{
	const char * e = getenv( "FIELDVM_SYS_FIRMWARE_DIR" );
	if( e && e[0] ) return e;
	return "field-vm/src/bochs/firmware";
}

/* Resolve the selected firmware's ROM paths. Returns 0 on success. */
static int sys_firmware_paths( sys_session * s, char * bios, size_t bios_sz, char * vga, size_t vga_sz )
{
	if( s->firmware == SYS_FW_SEABIOS )
	{
		snprintf( bios, bios_sz, "%s/bios-256k.bin", sys_firmware_dir() );
		snprintf( vga, vga_sz, "%s/vgabios-stdvga.bin", sys_firmware_dir() );
	}
	else
	{
		snprintf( bios, bios_sz, "%s/BIOS-bochs-latest", sys_bios_dir() );
		snprintf( vga, vga_sz, "%s/VGABIOS-lgpl/VGABIOS-lgpl-latest.bin", sys_bios_dir() );
	}
	return 0;
}

/* Land one firmware ROM payload in the field store (the firmware's
 * silicon strip: the ROM is a field payload like the disk image;
 * the session keeps only its field address). Returns 0 on success. */
static int sys_land_firmware( sys_session * s, const char * name, const char * path, char * address_out )
{
	size_t len = 0;
	uint8_t * rom = read_whole( path, &len );
	int unit, kind;
	if( !rom ) return -1;
	if( fm_land( s->store, name, rom, len, address_out ) != 0 ) { free( rom ); return -1; }
	free( rom );
	fm_dispatch_unit( address_out, &unit, &kind, NULL );
	s->dispatch_count[kind]++;
	return 0;
}

/* ---------------- staging hygiene (the reused-store repair) ----------------
 *
 * Stage 4 finding, fixed here: Bochs creates a lock file beside
 * the staged disk image (<image>.lock) and the converted child,
 * stopped by SIGTERM at the sync point, exits through its dump
 * handler without removing it. A later boot against the SAME
 * field store reused the staging directory, met the stale lock,
 * and Bochs panicked in the ATA identify path ("Identify:
 * Sector Size of 0"), faulting every reused-store x86_64sys boot
 * after the first. The repair: the staging area is cleaned per
 * boot (and the lock cleared again around each run) — a lock
 * found here can only be stale, because this session is the only
 * driver of its staging directory and no child is running when
 * these run. Every stale lock removed is logged to stderr with
 * the reason. */
static void sys_clean_staging( sys_session * s, const char * why )
{
	char path[1200];
	snprintf( path, sizeof( path ), "%s.lock", s->image_path );
	if( remove( path ) == 0 )
		fprintf( stderr, "[field-vm x86_64sys] removed stale Bochs staging lock %s (%s)\n", path, why );
	snprintf( path, sizeof( path ), "%s/serial.txt", s->staging_dir );
	remove( path );
	snprintf( path, sizeof( path ), "%s/dump.txt", s->staging_dir );
	remove( path );
	snprintf( path, sizeof( path ), "%s/dump.bin", s->staging_dir );
	remove( path );
	snprintf( path, sizeof( path ), "%s/bochs.log", s->staging_dir );
	remove( path );
}

/* ---------------- page directory ---------------- */

static sys_page_ref * sys_find_page( sys_session * s, uint32_t page )
{
	size_t i;
	for( i = 0; i < s->npages; i++ )
		if( s->pages[i].page == page ) return &s->pages[i];
	return NULL;
}

static int sys_land_page( sys_session * s, uint32_t page, const uint8_t * bytes, double * coh_sum, long * coh_n )
{
	sys_page_ref * ref = sys_find_page( s, page );
	if( ref )
	{
		uint8_t * cur = NULL; size_t cur_len = 0;
		if( fm_resolve( s->store, ref->address, &cur, &cur_len ) == 0 && cur &&
			cur_len == SYS_PAGE_SIZE && memcmp( cur, bytes, SYS_PAGE_SIZE ) == 0 )
		{
			free( cur );
			*coh_sum += fm_coherence( s->store, ref->address );
			(*coh_n)++;
			return 0;
		}
		free( cur );
	}
	{
		char name[96], address[65];
		int unit, kind;
		snprintf( name, sizeof( name ), "sys/page/%x", page );
		if( fm_land( s->store, name, bytes, SYS_PAGE_SIZE, address ) != 0 ) return -1;
		fm_dispatch_unit( address, &unit, &kind, NULL );
		s->dispatch_count[kind]++;
		if( !ref )
		{
			if( s->npages == s->cappages )
			{
				size_t nc = s->cappages ? s->cappages * 2 : 256;
				sys_page_ref * np = (sys_page_ref *)realloc( s->pages, nc * sizeof( sys_page_ref ) );
				if( !np ) return -1;
				s->pages = np; s->cappages = nc;
			}
			ref = &s->pages[s->npages++];
			ref->page = page;
		}
		snprintf( ref->address, sizeof( ref->address ), "%s", address );
		*coh_sum += fm_coherence( s->store, address );
		(*coh_n)++;
	}
	return 0;
}

/* Adopt one page the child landed into the field store itself
 * (the field_store manifest form): the session's directory
 * takes the store's latest address for the page's name. The
 * caller must have reloaded the store from disk first (see
 * sys_session_sync) — the child's landings are on disk, and
 * this session's in-memory registry predates them. Dispatch
 * accounting mirrors sys_land_page's: a page whose adopted
 * address equals the address the session already held was
 * confirmed unchanged (coherence only); a new or changed
 * address is a landing this run (dispatch counted). */
static int sys_adopt_page( sys_session * s, uint32_t page, double * coh_sum, long * coh_n )
{
	char name[96];
	const fm_entry * best = NULL;
	size_t i;
	sys_page_ref * ref;
	snprintf( name, sizeof( name ), "sys/page/%x", page );
	for( i = 0; i < s->store->count; i++ )
	{
		const fm_entry * e = &s->store->entries[i];
		if( strcmp( e->name, name ) == 0 && ( !best || e->landing_step > best->landing_step ) )
			best = e;
	}
	if( !best ) return -1;
	ref = sys_find_page( s, page );
	if( ref && strcmp( ref->address, best->address ) == 0 )
	{
		*coh_sum += fm_coherence( s->store, ref->address );
		(*coh_n)++;
		return 0;
	}
	{
		int unit, kind;
		fm_dispatch_unit( best->address, &unit, &kind, NULL );
		s->dispatch_count[kind]++;
		if( !ref )
		{
			if( s->npages == s->cappages )
			{
				size_t nc = s->cappages ? s->cappages * 2 : 256;
				sys_page_ref * np = (sys_page_ref *)realloc( s->pages, nc * sizeof( sys_page_ref ) );
				if( !np ) return -1;
				s->pages = np; s->cappages = nc;
			}
			ref = &s->pages[s->npages++];
			ref->page = page;
		}
		snprintf( ref->address, sizeof( ref->address ), "%s", best->address );
		*coh_sum += fm_coherence( s->store, ref->address );
		(*coh_n)++;
	}
	return 0;
}

/* ---------------- lifecycle ---------------- */

sys_session * sys_session_new( const char * store_dir )
{
	sys_session * s = (sys_session *)calloc( 1, sizeof( sys_session ) );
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
	s->firmware = SYS_FW_BOCHS_BIOS;
	snprintf( s->firmware_name, sizeof( s->firmware_name ), "%s", "bochs-bios" );
	s->ram_mb = SYS_RAM_BYTES / ( 1024u * 1024u ); /* 32, the LMTEST-proven default */
	snprintf( s->halt_marker, sizeof( s->halt_marker ), "%s", "LMTEST PASS" );
	s->child_exited = 0;
	s->child_exit_code = -1;
	fgpu_context_init( &s->gpu, s->store, "sys" );
	fm_set_digest_hook( fgpu_digest_hook, NULL );
	fgpu_set_active( &s->gpu );
	s->emergence = fgpu_eq2_emergence( 1.0, 1 );
	s->phase = fm_phase_at( 1 );
	{
		size_t n = strlen( store_dir );
		s->staging_dir = (char *)malloc( n + 16 );
		snprintf( s->staging_dir, n + 16, "%s.sys-stage", store_dir );
		s->image_path = (char *)malloc( n + 32 );
		snprintf( s->image_path, n + 32, "%s.sys-stage/lmtest.img", store_dir );
	}
	return s;
}

void sys_session_free( sys_session * s )
{
	if( !s ) return;
	fgpu_set_active( NULL );
	free( s->pages );
	free( s->out );
	free( s->console );
	free( s->input );
	free( s->staging_dir );
	free( s->image_path );
	if( s->store ) fm_store_close( s->store );
	free( s );
}

int sys_session_set_firmware( sys_session * s, int firmware )
{
	if( firmware != SYS_FW_BOCHS_BIOS && firmware != SYS_FW_SEABIOS ) return -1;
	s->firmware = firmware;
	snprintf( s->firmware_name, sizeof( s->firmware_name ), "%s",
		firmware == SYS_FW_SEABIOS ? "seabios" : "bochs-bios" );
	return 0;
}

uint32_t sys_session_set_ram_mb( sys_session * s, uint32_t mb )
{
	if( mb < 16 ) mb = 16;
	if( mb > 8192 ) mb = 8192;
	s->ram_mb = mb;
	return s->ram_mb;
}

int sys_session_set_halt_marker( sys_session * s, const char * marker )
{
	if( !marker || !marker[0] )
	{
		snprintf( s->halt_marker, sizeof( s->halt_marker ), "%s", "LMTEST PASS" );
		return 0;
	}
	if( strlen( marker ) >= sizeof( s->halt_marker ) ) return -1;
	snprintf( s->halt_marker, sizeof( s->halt_marker ), "%s", marker );
	return 0;
}

int sys_session_set_media( sys_session * s, int cdrom )
{
	if( cdrom != 0 && cdrom != 1 ) return -1;
	s->media_cdrom = cdrom;
	return 0;
}

/* CHS geometry for the staged disk image, derived from its size
 * (the session's bochsrc used to hardcode the LMTEST geometry,
 * 32/16/63 — the only size it ever had to serve). Standard
 * translation, the Bochs/bximage convention: 63 sectors/track,
 * the smallest head count in {16,32,64,128,255} whose cylinder
 * count fits 65535, cylinders rounded DOWN — a geometry whose
 * sector count exceeds the image's makes Bochs panic at device
 * init ("specified geometry doesn't fit on disk image",
 * measured on the SYSBOOT image at 131/16/63 against its
 * 131,072 sectors); the rounded-down tail stays reachable by
 * LBA, which is how the boot chain addresses the disk. For the
 * LMTEST image (16,515,072 B = 32,256 sectors) this yields
 * exactly 32/16/63 — the recorded configuration is unchanged. */
static void sys_disk_geometry( const char * image_path,
	unsigned long * cyl, unsigned long * heads, unsigned long * spt )
{
	static const unsigned long head_steps[] = { 16, 32, 64, 128, 255 };
	struct stat st;
	unsigned long long sectors = 32256; /* LMTEST size, if stat fails */
	size_t i;
	if( stat( image_path, &st ) == 0 && st.st_size > 0 )
		sectors = (unsigned long long)( ( st.st_size + 511 ) / 512 );
	*spt = 63;
	for( i = 0; i < sizeof( head_steps ) / sizeof( head_steps[0] ); i++ )
	{
		unsigned long long per = (unsigned long long)head_steps[i] * 63ull;
		unsigned long long c = sectors / per;
		*heads = head_steps[i];
		*cyl = c > 65535ull ? 65535ul : (unsigned long)( c ? c : 1 );
		if( c >= 1 && c <= 65535ull ) break;
	}
}

int sys_session_boot( sys_session * s, const char * image_path )
{
#if defined( _WIN32 )
	/* The Shuttle session runs the converted Bochs as a child
	 * process (fork/exec) — a model this Windows build does not
	 * provide. Refuse by name (the agent maps this to the
	 * protocol's core_unavailable error) instead of failing
	 * somewhere inside the machinery. */
	(void)s; (void)image_path;
	return SYS_BOOT_UNAVAILABLE;
#else
	size_t len = 0;
	uint8_t * img = read_whole( image_path, &len );
	char address[65];
	int unit, kind;
	char bios_path[1024], vga_path[1024];
	if( !img ) return -1;
	mkdir( s->staging_dir, 0755 );
	/* per-boot staging clean: a reused store must boot like a
	 * fresh one (see sys_clean_staging) */
	sys_clean_staging( s, "staging cleaned at boot" );
	/* the firmware ROMs land in the field store like the image */
	sys_firmware_paths( s, bios_path, sizeof( bios_path ), vga_path, sizeof( vga_path ) );
	if( sys_land_firmware( s, "sys/firmware/bios", bios_path, s->bios_address ) != 0 ||
		sys_land_firmware( s, "sys/firmware/vgabios", vga_path, s->vgabios_address ) != 0 )
	{ free( img ); return -1; }
	if( fm_land( s->store, "sys/image", img, len, address ) != 0 ) { free( img ); return -1; }
	snprintf( s->image_address, sizeof( s->image_address ), "%s", address );
	fm_dispatch_unit( address, &unit, &kind, NULL );
	s->dispatch_count[kind]++;
	fm_store_flush( s->store );
	if( write_whole( s->image_path, img, len ) != 0 ) { free( img ); return -1; }
	free( img );
	s->booted = 1;
	s->halted = 0;
	s->child_exited = 0;
	s->child_exit_code = -1;
	s->out_len = 0;
	s->console_len = 0; /* a new boot starts a new console log */
	s->input_len = 0;
	s->input_delivered = 0;
	return 0;
#endif
}

/* ---------------- sync-point ingestion ----------------
 *
 * Two manifest forms. The current form (since the silicon
 * strip was completed, 2026-12-10) carries a first line
 * "field_store 1": the child held the field store open itself
 * and its pages already stand in it, so the session RELOADS
 * its registry from disk (the child's landings must be seen
 * before anything else lands — a landing from this handle
 * would otherwise append past a stale payload_end and clobber
 * the child's payloads) and then adopts each listed page's
 * latest address into its directory. The legacy Stage A form
 * (no marker) carries the page payloads in dump.bin beside the
 * manifest; they are landed by sys_land_page as before. */

double sys_session_sync( sys_session * s )
{
	char txtpath[1024], binpath[1024];
	size_t tlen = 0, blen = 0;
	uint8_t * txt, * bin = NULL;
	double sum = 0.0; long n = 0;
	double agreement;
	int field_form;
	snprintf( txtpath, sizeof( txtpath ), "%s/dump.txt", s->staging_dir );
	snprintf( binpath, sizeof( binpath ), "%s/dump.bin", s->staging_dir );
	txt = read_whole( txtpath, &tlen );
	if( !txt ) return s->last_agreement;
	field_form = ( tlen >= 13 && strncmp( (const char *)txt, "field_store 1", 13 ) == 0 );
	if( field_form )
	{
		/* the child's landings are on disk and this handle's
		 * registry predates them: reload BEFORE any landing
		 * from this side (the dispatch record below included) */
		if( fm_store_reload( s->store ) != 0 ) { free( txt ); return s->last_agreement; }
	}
	else
	{
		bin = read_whole( binpath, &blen );
		if( !bin ) { free( txt ); return s->last_agreement; }
	}
	{
		/* parse the header counts and the page list */
		char * save = NULL;
		char * line = strtok_r( (char *)txt, "\n", &save );
		size_t off = 0;
		while( line )
		{
			unsigned long pg;
			if( sscanf( line, "phy_reads %llu", (unsigned long long *)&s->phy_reads ) == 1 ) {}
			else if( sscanf( line, "phy_writes %llu", (unsigned long long *)&s->phy_writes ) == 1 ) {}
			else if( sscanf( line, "port_inp %llu", (unsigned long long *)&s->port_inp ) == 1 ) {}
			else if( sscanf( line, "port_outp %llu", (unsigned long long *)&s->port_outp ) == 1 ) {}
			else if( sscanf( line, "mmio %llu", (unsigned long long *)&s->mmio_count ) == 1 ) {}
			else if( sscanf( line, "page %lu", &pg ) == 1 )
			{
				if( field_form )
					sys_adopt_page( s, (uint32_t)pg, &sum, &n );
				else
				{
					if( off + SYS_PAGE_SIZE <= blen )
						sys_land_page( s, (uint32_t)pg, bin + off, &sum, &n );
					off += SYS_PAGE_SIZE;
				}
			}
			line = strtok_r( NULL, "\n", &save );
		}
	}
	free( txt ); free( bin );
	/* the dispatch record itself is landed and dispatched */
	{
		char rec[512], address[65];
		int unit, kind;
		int rl = snprintf( rec, sizeof( rec ),
			"sys-dispatch phy_reads=%llu phy_writes=%llu port_inp=%llu port_outp=%llu mmio=%llu pages=%lu",
			(unsigned long long)s->phy_reads, (unsigned long long)s->phy_writes,
			(unsigned long long)s->port_inp, (unsigned long long)s->port_outp,
			(unsigned long long)s->mmio_count, (unsigned long)s->npages );
		if( rl > 0 && fm_land( s->store, "sys/dispatch", (const uint8_t *)rec, (size_t)rl, address ) == 0 )
		{
			fm_dispatch_unit( address, &unit, &kind, NULL );
			s->dispatch_count[kind]++;
		}
	}
	agreement = n ? sum / (double)n : 1.0;
	fgpu_serve( &s->gpu, FGPU_CLASS_CARRIER, agreement );
	fm_store_flush( s->store );
	sys_reanchor( s, agreement );
	return agreement;
}

/* ---------------- run ---------------- */

static int file_contains( const char * path, const char * needle )
{
	size_t len = 0;
	uint8_t * data = read_whole( path, &len );
	int found = 0;
	if( !data ) return 0;
	if( len >= strlen( needle ) )
	{
		size_t i, nl = strlen( needle );
		for( i = 0; i + nl <= len; i++ )
			if( memcmp( data + i, needle, nl ) == 0 ) { found = 1; break; }
	}
	free( data );
	return found;
}

/* The halt signature: the session's halt marker (default
 * "LMTEST PASS") with its line completed — a '\n' at or after
 * the marker's end. Waiting for the completed line matters: the
 * child is stopped with SIGTERM and its dump handler _exit()s,
 * which does not flush the serial device's host-side buffering —
 * stopping on the marker alone can truncate the transcript's
 * tail. (The original form of this check required the LMTEST
 * line's full "PASS " + 16 hex digits + CRLF; the completed-line
 * form is the same condition stated for any marker — the guest
 * emits the line as one sequence, and its '\n' is its last
 * byte.) */
static int file_has_marker_line( const char * path, const char * marker )
{
	size_t len = 0, ml;
	uint8_t * data = read_whole( path, &len );
	int found = 0;
	if( !data ) return 0;
	ml = strlen( marker );
	if( ml && len >= ml )
	{
		size_t i, j;
		for( i = 0; i + ml <= len && !found; i++ )
			if( memcmp( data + i, marker, ml ) == 0 )
				for( j = i + ml; j < len; j++ )
					if( data[j] == '\n' ) { found = 1; break; }
	}
	free( data );
	return found;
}

int sys_session_console_input( sys_session * s, const uint8_t * data, size_t len )
{
	if( s->input_len + len > s->input_cap )
	{
		size_t nc = s->input_cap ? s->input_cap * 2 : 4096;
		uint8_t * nb;
		while( nc < s->input_len + len ) nc *= 2;
		nb = (uint8_t *)realloc( s->input, nc );
		if( !nb ) return -1;
		s->input = nb;
		s->input_cap = nc;
	}
	memcpy( s->input + s->input_len, data, len );
	s->input_len += len;
	return 0;
}

size_t sys_session_console_read( const sys_session * s, uint64_t offset, uint8_t * out, size_t len )
{
	size_t n;
	if( offset >= s->console_len ) return 0;
	n = s->console_len - (size_t)offset;
	if( n > len ) n = len;
	memcpy( out, s->console + offset, n );
	return n;
}

#if !defined( _WIN32 )
/* The staged-input run: connect to the child's COM1 socket (the
 * bochsrc for a staged run attaches COM1 to a socket server),
 * deliver the staged bytes to the guest's serial port, and stream
 * the transcript back into the serial file — so the endpoint check
 * and the capture in sys_session_run work unchanged — until the
 * endpoint, the child's exit, or the timeout. */
static void sys_console_pump( sys_session * s, pid_t * pid_io, const char * serial,
	int port, int timeout_ms, int * waited_io, int * status )
{
	int fd = -1;
	int tries;
	FILE * sf = fopen( serial, "wb" );
	for( tries = 0; tries < 100 && fd < 0; tries++ )
	{
		struct sockaddr_in addr;
		fd = socket( AF_INET, SOCK_STREAM, 0 );
		if( fd < 0 ) break;
		memset( &addr, 0, sizeof( addr ) );
		addr.sin_family = AF_INET;
		addr.sin_port = htons( (unsigned short)port );
		addr.sin_addr.s_addr = htonl( 0x7f000001u );
		if( connect( fd, (struct sockaddr *)&addr, sizeof( addr ) ) != 0 )
		{
			struct timespec ts;
			ts.tv_sec = 0; ts.tv_nsec = 50 * 1000 * 1000;
			close( fd ); fd = -1;
			nanosleep( &ts, NULL );
		}
	}
	if( fd >= 0 )
	{
		size_t sent = 0;
		while( sent < s->input_len )
		{
			ssize_t n = send( fd, s->input + sent, s->input_len - sent, MSG_NOSIGNAL );
			if( n <= 0 ) break;
			sent += (size_t)n;
		}
		s->input_delivered += (uint64_t)sent;
		while( *waited_io < timeout_ms )
		{
			int w = waitpid( *pid_io, status, WNOHANG );
			fd_set rf;
			struct timeval tv;
			if( w == *pid_io )
			{
				s->child_exited = 1;
				s->child_exit_code = WIFEXITED( *status ) ? WEXITSTATUS( *status ) : -1;
				*pid_io = 0; break;
			}
			FD_ZERO( &rf ); FD_SET( fd, &rf );
			tv.tv_sec = 0; tv.tv_usec = 50000;
			if( select( fd + 1, &rf, NULL, NULL, &tv ) > 0 )
			{
				uint8_t buf[4096];
				ssize_t n = recv( fd, buf, sizeof( buf ), 0 );
				if( n > 0 && sf ) { fwrite( buf, 1, (size_t)n, sf ); fflush( sf ); }
			}
			if( file_has_marker_line( serial, s->halt_marker ) ) break;
			*waited_io += 50;
		}
		close( fd );
	}
	if( sf ) fclose( sf );
	s->input_len = 0; /* staged input is delivered once */
}
#endif

int sys_session_run( sys_session * s )
{
	char bochsrc[1024], serial[1024], dumpbase[1024], cmdlog[1024];
	FILE * f;
#if !defined( _WIN32 )
	pid_t pid;
	int use_socket = ( s->input_len > 0 );
	int sock_port = 0;
#endif
	int status = 0;
	int waited_ms = 0;
	const int timeout_ms = 90000;
	if( !s->booted ) return SYS_RET_FAULT;
	if( s->emergence < FM_COHERENCE_THRESHOLD ) return SYS_RET_GATE_CLOSED;

	snprintf( serial, sizeof( serial ), "%s/serial.txt", s->staging_dir );
	snprintf( dumpbase, sizeof( dumpbase ), "%s/dump", s->staging_dir );
	snprintf( cmdlog, sizeof( cmdlog ), "%s/bochs.log", s->staging_dir );
	remove( serial );
	{
		char p[1024];
		snprintf( p, sizeof( p ), "%s.txt", dumpbase ); remove( p );
		snprintf( p, sizeof( p ), "%s.bin", dumpbase ); remove( p );
	}
	/* a lock left by a previous child in this staging directory
	 * is stale by construction (no child is running now): clear
	 * it before this run creates its own */
	{
		char lockpath[1200];
		snprintf( lockpath, sizeof( lockpath ), "%s.lock", s->image_path );
		if( remove( lockpath ) == 0 )
			fprintf( stderr, "[field-vm x86_64sys] removed stale Bochs staging lock %s (cleared before run)\n", lockpath );
	}
	s->child_exited = 0;
	s->child_exit_code = -1;
	snprintf( bochsrc, sizeof( bochsrc ), "%s/bochsrc.txt", s->staging_dir );
	f = fopen( bochsrc, "wb" );
	if( !f ) return SYS_RET_FAULT;
	{
		char bios_path[1024], vga_path[1024];
		unsigned long cyl, heads, spt;
		sys_firmware_paths( s, bios_path, sizeof( bios_path ), vga_path, sizeof( vga_path ) );
		sys_disk_geometry( s->image_path, &cyl, &heads, &spt );
		fprintf( f,
			"megs: %u\n"
			"cpu: model=corei7_sandy_bridge_2600k, count=1, ips=50000000, reset_on_triple_fault=1\n"
			"romimage: file=%s\n"
			"vgaromimage: file=%s\n"
			"display_library: nogui\n"
			"ata0: enabled=1, ioaddr1=0x1f0, ioaddr2=0x3f0, irq=14\n",
			s->ram_mb, bios_path, vga_path );
		if( s->media_cdrom )
			/* CD boot: the image rides as the CD-ROM (the boot
			 * device) AND as the hard disk — a guest that reads
			 * its boot volume back over ATA (the verified
			 * guests do) finds the same bytes on the disk,
			 * while the BIOS boots the CD. */
			fprintf( f,
				"ata0-master: type=disk, path=\"%s\", mode=flat, cylinders=%lu, heads=%lu, spt=%lu\n"
				"ata1: enabled=1, ioaddr1=0x170, ioaddr2=0x370, irq=15\n"
				"ata1-master: type=cdrom, path=\"%s\", status=inserted\n"
				"boot: cdrom\n",
				s->image_path, cyl, heads, spt, s->image_path );
		else
			fprintf( f,
				"ata0-master: type=disk, path=\"%s\", mode=flat, cylinders=%lu, heads=%lu, spt=%lu\n"
				"boot: disk\n",
				s->image_path, cyl, heads, spt );
#if !defined( _WIN32 )
		if( use_socket )
		{
			/* staged console input: COM1 becomes a socket the
			 * parent connects to (sys_console_pump) */
			sock_port = 20000 + (int)( getpid() % 20000 );
			fprintf( f, "com1: enabled=1, mode=socket-server, dev=127.0.0.1:%d\n", sock_port );
		}
		else
#endif
		fprintf( f, "com1: enabled=1, mode=file, dev=%s\n", serial );
		fprintf( f,
			"log: %s\n"
			"panic: action=ask\n"
			"error: action=report\n",
			cmdlog );
	}
	fclose( f );

#if defined( _WIN32 )
	(void)status; (void)waited_ms; (void)timeout_ms;
	return SYS_RET_FAULT; /* unreachable: boot refuses this core by name on Windows */
#else
	pid = fork();
	if( pid < 0 ) return SYS_RET_FAULT;
	if( pid == 0 )
	{
		int devnull = open( "/dev/null", O_RDWR );
		if( devnull >= 0 ) { dup2( devnull, 0 ); dup2( devnull, 1 ); dup2( devnull, 2 ); }
		setenv( "FIELDVM_SYS_DUMP", dumpbase, 1 );
		/* the converted core opens the field store itself and
		 * holds guest RAM resident in it: hand it THIS session's
		 * store directory (its default would derive a store
		 * beside the dump instead) */
		setenv( "FIELDVM_SYS_STORE", s->store->dir, 1 );
		execl( sys_bochs_bin(), "bochs", "-q", "-f", bochsrc, (char *)NULL );
		_exit( 127 );
	}
	/* wait for the transcript endpoint, then ask the child to dump
	 * (SIGTERM handler in the converted core) and exit */
	if( use_socket )
	{
		sys_console_pump( s, &pid, serial, sock_port, timeout_ms, &waited_ms, &status );
	}
	else
	while( waited_ms < timeout_ms )
	{
		int w = waitpid( pid, &status, WNOHANG );
		if( w == pid )
		{
			s->child_exited = 1;
			s->child_exit_code = WIFEXITED( status ) ? WEXITSTATUS( status ) : -1;
			pid = 0; break;
		}
		if( file_has_marker_line( serial, s->halt_marker ) ) break;
		{
			struct timespec ts; ts.tv_sec = 0; ts.tv_nsec = 50 * 1000 * 1000;
			nanosleep( &ts, NULL );
		}
		waited_ms += 50;
	}
	if( pid > 0 )
	{
		kill( pid, SIGTERM );
		waitpid( pid, &status, 0 );
	}
#endif
	/* the child exits via its SIGTERM dump handler and leaves its
	 * image lock behind: remove it now so the staging directory
	 * is left clean for the next boot against this store */
	{
		char lockpath[1200];
		snprintf( lockpath, sizeof( lockpath ), "%s.lock", s->image_path );
		remove( lockpath );
	}
	s->step_calls++;
	s->machine_step += 1; /* one run = one batch step on the walk */
	{
		size_t len = 0;
		uint8_t * data = read_whole( serial, &len );
		if( data )
		{
			if( s->out_cap < len + 1 )
			{
				free( s->out );
				s->out = data;
				s->out_cap = len + 1;
			}
			else { memcpy( s->out, data, len ); free( data ); }
			s->out_len = len;
			/* the persistent console log keeps the whole
			 * console since boot (console_read serves it) */
			if( len )
			{
				if( s->console_len + len > s->console_cap )
				{
					size_t nc = s->console_cap ? s->console_cap * 2 : 8192;
					uint8_t * nb;
					while( nc < s->console_len + len ) nc *= 2;
					nb = (uint8_t *)realloc( s->console, nc );
					if( nb ) { s->console = nb; s->console_cap = nc; }
				}
				if( s->console_len + len <= s->console_cap )
				{
					memcpy( s->console + s->console_len, s->out, len );
					s->console_len += len;
				}
			}
		}
	}
	/* halted = the guest reached its endpoint: its halt marker's
	 * line is in the transcript, or the child exited cleanly on
	 * its own (a guest that shuts the machine down). A child that
	 * died otherwise, or a run stopped at the timeout with no
	 * marker, is a fault — the transcript says which. */
	s->halted = ( file_contains( serial, s->halt_marker ) ||
		( s->child_exited && s->child_exit_code == 0 ) ) ? 1 : 0;
	sys_session_sync( s );
	return s->halted ? SYS_RET_HALTED : SYS_RET_FAULT;
}

/* ---------------- guest physical access over the directory ---------------- */

int sys_session_read( sys_session * s, uint64_t paddr, uint8_t * out, size_t len )
{
	size_t done = 0;
	uint64_t ram_bytes = (uint64_t)s->ram_mb * 1024ull * 1024ull;
	if( paddr + len > ram_bytes && paddr >= ram_bytes ) return -1;
	while( done < len )
	{
		uint64_t cur = paddr + done;
		uint32_t page = (uint32_t)( cur / SYS_PAGE_SIZE );
		size_t within = (size_t)( cur % SYS_PAGE_SIZE );
		size_t chunk = SYS_PAGE_SIZE - within;
		sys_page_ref * ref;
		if( chunk > len - done ) chunk = len - done;
		ref = sys_find_page( s, page );
		if( ref )
		{
			uint8_t * payload = NULL; size_t plen = 0;
			if( fm_resolve( s->store, ref->address, &payload, &plen ) != 0 || !payload || plen != SYS_PAGE_SIZE )
			{ free( payload ); return -1; }
			memcpy( out + done, payload + within, chunk );
			free( payload );
		}
		else memset( out + done, 0, chunk ); /* the resting payload's bytes */
		done += chunk;
	}
	return 0;
}

int sys_session_write( sys_session * s, uint64_t paddr, const uint8_t * in, size_t len )
{
	size_t done = 0;
	if( paddr + len > (uint64_t)s->ram_mb * 1024ull * 1024ull ) return -1;
	while( done < len )
	{
		uint64_t cur = paddr + done;
		uint32_t page = (uint32_t)( cur / SYS_PAGE_SIZE );
		size_t within = (size_t)( cur % SYS_PAGE_SIZE );
		size_t chunk = SYS_PAGE_SIZE - within;
		uint8_t buf[SYS_PAGE_SIZE];
		double sum = 0.0; long n = 0;
		if( chunk > len - done ) chunk = len - done;
		memset( buf, 0, sizeof( buf ) );
		{
			sys_page_ref * ref = sys_find_page( s, page );
			if( ref )
			{
				uint8_t * payload = NULL; size_t plen = 0;
				if( fm_resolve( s->store, ref->address, &payload, &plen ) == 0 && payload && plen == SYS_PAGE_SIZE )
					memcpy( buf, payload, SYS_PAGE_SIZE );
				free( payload );
			}
		}
		memcpy( buf + within, in + done, chunk );
		if( sys_land_page( s, page, buf, &sum, &n ) != 0 ) return -1;
		done += chunk;
	}
	fm_store_flush( s->store );
	return 0;
}

/* ---------------- snapshot (FVSYS1) ---------------- */

int sys_session_serialize( sys_session * s, uint8_t ** out, size_t * out_len )
{
	size_t len = 6 + 8 + 8 + 8 + 4 + s->npages * ( 4 + 65 );
	uint8_t * p = (uint8_t *)malloc( len );
	size_t off = 0, i;
	uint32_t v32;
	if( !p ) return -1;
	memcpy( p + off, "FVSYS1", 6 ); off += 6;
	memcpy( p + off, &s->machine_step, 8 ); off += 8;
	memcpy( p + off, &s->coherence, 8 ); off += 8;
	memcpy( p + off, &s->emergence, 8 ); off += 8;
	v32 = (uint32_t)s->npages; memcpy( p + off, &v32, 4 ); off += 4;
	for( i = 0; i < s->npages; i++ )
	{
		memcpy( p + off, &s->pages[i].page, 4 ); off += 4;
		memcpy( p + off, s->pages[i].address, 65 ); off += 65;
	}
	*out = p; *out_len = off;
	return 0;
}

int sys_session_deserialize( sys_session * s, const uint8_t * payload, size_t len )
{
	size_t off = 6;
	uint32_t npages, i;
	if( len < 6 + 8 + 8 + 8 + 4 || memcmp( payload, "FVSYS1", 6 ) != 0 ) return -1;
	memcpy( &s->machine_step, payload + off, 8 ); off += 8;
	memcpy( &s->coherence, payload + off, 8 ); off += 8;
	memcpy( &s->emergence, payload + off, 8 ); off += 8;
	memcpy( &npages, payload + off, 4 ); off += 4;
	if( len != off + (size_t)npages * ( 4 + 65 ) ) return -1;
	free( s->pages ); s->pages = NULL; s->npages = 0; s->cappages = 0;
	for( i = 0; i < npages; i++ )
	{
		uint32_t page; char address[65];
		memcpy( &page, payload + off, 4 ); off += 4;
		memcpy( address, payload + off, 65 ); off += 65;
		if( s->npages == s->cappages )
		{
			size_t nc = s->cappages ? s->cappages * 2 : 256;
			sys_page_ref * np = (sys_page_ref *)realloc( s->pages, nc * sizeof( sys_page_ref ) );
			if( !np ) return -1;
			s->pages = np; s->cappages = nc;
		}
		s->pages[s->npages].page = page;
		snprintf( s->pages[s->npages].address, 65, "%s", address );
		s->npages++;
	}
	if( s->machine_step < 1 ) s->machine_step = 1;
	s->dyn_anchor_c = s->coherence;
	s->dyn_anchor_step = s->machine_step;
	sys_session_refresh( s );
	return 0;
}
