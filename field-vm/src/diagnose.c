/* diagnose.c — see diagnose.h. Portable C99; file access is
 * stdio only, directory operations go through the platform shim. */
#include "diagnose.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "field_gpu.h"
#include "field_memory.h"
#include "fjson.h"
#include "md5.h"
#include "platform_shim.h"
#include "sha256.h"
#include "x64_session.h"
#include "syscore/sys_session.h"

#define LAYER_MD5 "29458ebe5af20dee81f8d09396ff1ad3"
#define LAYER_CHECK_MD5 "22ac07b1f020dde362347008e8d04d03"

/* ---------------- small helpers ---------------- */

static uint8_t * diag_read_file( const char * path, size_t * out_len )
{
	FILE * f = fopen( path, "rb" );
	long n;
	uint8_t * buf;
	if( !f ) return NULL;
	fseek( f, 0, SEEK_END );
	n = ftell( f );
	fseek( f, 0, SEEK_SET );
	buf = (uint8_t *)malloc( (size_t)n + 1 );
	if( !buf ) { fclose( f ); return NULL; }
	if( n > 0 && fread( buf, 1, (size_t)n, f ) != (size_t)n ) { free( buf ); fclose( f ); return NULL; }
	fclose( f );
	buf[n] = 0; /* callers hand the registry text to the JSON parser */
	*out_len = (size_t)n;
	return buf;
}

static long diag_file_size( const char * path )
{
	FILE * f = fopen( path, "rb" );
	long n;
	if( !f ) return -1;
	fseek( f, 0, SEEK_END );
	n = ftell( f );
	fclose( f );
	return n;
}

static int diag_md5_file( const char * path, char out[33] )
{
	FILE * f = fopen( path, "rb" );
	md5_ctx c;
	uint8_t digest[16];
	uint8_t buf[8192];
	size_t n;
	if( !f ) return -1;
	md5_init( &c );
	while( ( n = fread( buf, 1, sizeof( buf ), f ) ) > 0 ) md5_update( &c, buf, n );
	fclose( f );
	md5_final( &c, digest );
	md5_hex( digest, out );
	return 0;
}

/* Locate the byte-identical layer: $FIELD_LAYER_DIR, then the
 * source tree as seen from the workspace root or from build/. */
static int diag_layer_path( char * out, size_t cap, const char * leaf )
{
	const char * env = getenv( "FIELD_LAYER_DIR" );
	char candidate[1024];
	if( env && env[0] )
	{
		snprintf( candidate, sizeof( candidate ), "%s/%s", env, leaf );
		if( diag_file_size( candidate ) >= 0 ) { snprintf( out, cap, "%s", candidate ); return 0; }
		return -1; /* an explicit layer dir that lacks the file is a finding, not a fallback */
	}
	snprintf( candidate, sizeof( candidate ), "field-vm/field_layer_v2/%s", leaf );
	if( diag_file_size( candidate ) >= 0 ) { snprintf( out, cap, "%s", candidate ); return 0; }
	snprintf( candidate, sizeof( candidate ), "../field-vm/field_layer_v2/%s", leaf );
	if( diag_file_size( candidate ) >= 0 ) { snprintf( out, cap, "%s", candidate ); return 0; }
	return -1;
}

/* ---------------- stage bookkeeping ---------------- */

typedef struct {
	fj_buf stages;       /* the "stages":[...] body */
	int count;
	int failures;
	char failing[64];    /* first failing stage name */
} diag;

static void diag_stage( diag * d, const char * name, int pass, const char * code,
	const char * detail, const char * values_json )
{
	/* pass: 1 = pass, 0 = fail, 2 = skip (not applicable here —
	 * reported, never counted as a failure) */
	if( d->count ) fj_buf_add( &d->stages, "," );
	fj_buf_add( &d->stages, "{\"name\":" );
	fj_buf_add_json_string( &d->stages, name );
	fj_buf_add( &d->stages, ",\"status\":" );
	fj_buf_add_json_string( &d->stages, pass == 2 ? "skip" : ( pass ? "pass" : "fail" ) );
	fj_buf_add( &d->stages, ",\"code\":" );
	fj_buf_add_json_string( &d->stages, code );
	fj_buf_add( &d->stages, ",\"detail\":" );
	fj_buf_add_json_string( &d->stages, detail );
	if( values_json )
	{
		fj_buf_add( &d->stages, ",\"values\":" );
		fj_buf_add( &d->stages, values_json );
	}
	fj_buf_add( &d->stages, "}" );
	d->count++;
	if( !pass )
	{
		d->failures++;
		if( !d->failing[0] ) snprintf( d->failing, sizeof( d->failing ), "%s", name );
	}
}

/* ---------------- probe session (boot/steps stages) ---------------- */

typedef struct {
	uint8_t * buf;
	size_t len, cap;
} diag_capture;

static int diag_cap_reserve( diag_capture * c, size_t extra )
{
	if( c->len + extra > c->cap )
	{
		size_t nc = c->cap ? c->cap * 2 : 4096;
		while( nc < c->len + extra ) nc *= 2;
		c->buf = (uint8_t *)realloc( c->buf, nc );
		if( !c->buf ) return -1;
		c->cap = nc;
	}
	return 0;
}

static void diag_uart_out( void * ctx, int byte )
{
	diag_capture * c = (diag_capture *)ctx;
	if( diag_cap_reserve( c, 1 ) == 0 ) c->buf[c->len++] = (uint8_t)byte;
}

static void diag_text_out( void * ctx, const char * text )
{
	diag_capture * c = (diag_capture *)ctx;
	size_t n = strlen( text );
	if( diag_cap_reserve( c, n ) == 0 ) { memcpy( c->buf + c->len, text, n ); c->len += n; }
}

static int diag_kb_hit( void * ctx ) { (void)ctx; return 0; }
static int diag_kb_read( void * ctx ) { (void)ctx; return -1; }

static void diag_probe_cleanup( const char * probe_dir )
{
	char path[1024];
	snprintf( path, sizeof( path ), "%s/field_registry.json", probe_dir );
	remove( path );
	snprintf( path, sizeof( path ), "%s/field_payloads.bin", probe_dir );
	remove( path );
	snprintf( path, sizeof( path ), "%s/field_registry.json.tmp", probe_dir );
	remove( path );
	plat_rmdir( probe_dir );
}

/* ---------------- the diagnosis ---------------- */

char * vm_diagnose_json( const char * store_dir, vm_session * live,
	const char * image_path, const uint8_t * image, size_t image_len,
	uint32_t ram_amt, const diag_live_other * other, int * out_ok )
{
	diag d;
	fj_buf out;
	fj_buf cores;
	char detail[512];
	char values[1024];
	fm_store * store = NULL;         /* the diagnosis's own handle on the real store */
	vm_session * probe = NULL;
	diag_capture probe_cap;
	char probe_dir[1024];
	int have_probe_dir = 0;
	uint8_t * image_owned = NULL;
	int image_unreadable = 0;
	int is_x64_elf = 0;
	int is_sys_image = 0;
	const char * mode;

	memset( &d, 0, sizeof( d ) );
	fj_buf_init( &d.stages );
	memset( &probe_cap, 0, sizeof( probe_cap ) );
	probe_dir[0] = 0;

	if( image_path && !image )
	{
		image_owned = diag_read_file( image_path, &image_len );
		image = image_owned;
		if( !image ) image_unreadable = 1;
	}

	/* the live session's cached dynamics are refreshed from the
	 * direct forms before any stage reads them (the eq2_gate
	 * staleness check compares against exactly this refresh) */
	if( live ) vm_session_refresh_dynamics( live );

	/* an x86_64 ELF is diagnosed on its own core (the cores report
	 * below); the RISC-V probe stages skip for it, by name */
	if( image && image_len >= 20 && image[0] == 0x7F && image[1] == 'E' && image[2] == 'L' &&
		image[3] == 'F' && image[4] == 2 && image[18] == 0x3E && image[19] == 0 )
		is_x64_elf = 1;

	/* a bootable disk image (MBR signature, not an ELF) is probed
	 * on the x86_64sys core in the cores report below */
	if( image && image_len >= 512 && image[510] == 0x55 && image[511] == 0xAA && !is_x64_elf )
		is_sys_image = 1;

	/* ---- stage 1: layer integrity ---- */
	{
		char layer_file[1024], check_file[1024];
		char md5_layer[33], md5_check[33];
		md5_layer[0] = md5_check[0] = 0;
		if( diag_layer_path( layer_file, sizeof( layer_file ), "field_layer.py" ) != 0 )
		{
			diag_stage( &d, "layer_integrity", 0, "LAYER_NOT_FOUND",
				"field_layer.py not found (searched $FIELD_LAYER_DIR, field-vm/field_layer_v2, ../field-vm/field_layer_v2); the byte-identical layer must sit beside the sources", NULL );
		}
		else if( diag_md5_file( layer_file, md5_layer ) != 0 )
		{
			diag_stage( &d, "layer_integrity", 0, "LAYER_UNREADABLE",
				"field_layer.py found but could not be read for hashing", NULL );
		}
		else if( strcmp( md5_layer, LAYER_MD5 ) != 0 )
		{
			snprintf( detail, sizeof( detail ),
				"field_layer.py md5 is %s, the record carries %s: the layer copy has been altered — restore the byte-identical layer, never edit it", md5_layer, LAYER_MD5 );
			snprintf( values, sizeof( values ), "{\"field_layer_md5\":\"%s\",\"expected_md5\":\"%s\"}", md5_layer, LAYER_MD5 );
			diag_stage( &d, "layer_integrity", 0, "LAYER_MD5_MISMATCH", detail, values );
		}
		else if( diag_layer_path( check_file, sizeof( check_file ), "check_field_layer_v2.py" ) != 0 ||
			diag_md5_file( check_file, md5_check ) != 0 || strcmp( md5_check, LAYER_CHECK_MD5 ) != 0 )
		{
			snprintf( detail, sizeof( detail ),
				"field_layer.py is intact but its self-check script is missing or altered (md5 %s, expected %s)", md5_check[0] ? md5_check : "unreadable", LAYER_CHECK_MD5 );
			snprintf( values, sizeof( values ), "{\"field_layer_md5\":\"%s\",\"check_script_md5\":\"%s\"}", md5_layer, md5_check );
			diag_stage( &d, "layer_integrity", 0, "LAYER_CHECK_MISMATCH", detail, values );
		}
		else
		{
			snprintf( values, sizeof( values ), "{\"field_layer_md5\":\"%s\",\"check_script_md5\":\"%s\"}", md5_layer, md5_check );
			diag_stage( &d, "layer_integrity", 1, "OK",
				"the field layer and its self-check match the recorded md5s byte for byte", values );
		}
	}

	/* ---- stage 2: field store open ---- */
	{
		char registry_path[1024], payload_path[1024];
		int version_bad = 0, version_seen = 0;
		snprintf( registry_path, sizeof( registry_path ), "%s/field_registry.json", store_dir );
		snprintf( payload_path, sizeof( payload_path ), "%s/field_payloads.bin", store_dir );
		{
			size_t rlen = 0;
			uint8_t * rtext = diag_read_file( registry_path, &rlen );
			if( rtext )
			{
				char err[96];
				fj_value * root = fj_parse( (const char *)rtext, err, sizeof( err ) );
				if( !root )
				{
					version_bad = 1;
					snprintf( detail, sizeof( detail ), "the store registry exists but does not parse (%s): the store is corrupt or foreign", err );
					diag_stage( &d, "field_store_open", 0, "STORE_REGISTRY_UNREADABLE", detail, NULL );
				}
				else
				{
					fj_value * ver = fj_obj_get( root, "layer_version" );
					if( ver ) { version_seen = 1; if( (int)ver->num != FM_LAYER_VERSION ) version_bad = 2; }
					fj_free( root );
				}
				free( rtext );
			}
		}
		if( d.failures == 0 || strcmp( d.failing, "field_store_open" ) != 0 )
		{
			if( version_bad == 2 )
			{
				diag_stage( &d, "field_store_open", 0, "STORE_VERSION_MISMATCH",
					"the store registry carries a layer_version other than 2: the layer refuses a foreign-version store, and so does this build", NULL );
			}
			else if( version_bad == 0 )
			{
				FILE * pf = fopen( payload_path, "ab" );
				if( !pf )
				{
					snprintf( detail, sizeof( detail ),
						"cannot open the store's payload file for append in %.200s: the store directory is missing or not writable — point FIELD_STORE_DIR at a writable directory", store_dir );
					diag_stage( &d, "field_store_open", 0, "STORE_NOT_WRITABLE", detail, NULL );
				}
				else
				{
					fclose( pf );
					store = fm_store_open( store_dir );
					if( !store )
					{
						diag_stage( &d, "field_store_open", 0, "STORE_OPEN_FAILED",
							"fm_store_open refused the store after the file probes passed: treat the store as corrupt and rebuild it from a clean directory", NULL );
					}
					else
					{
						snprintf( values, sizeof( values ), "{\"entries\":%lu,\"payload_end\":%llu,\"layer_version\":%d}",
							(unsigned long)store->count, (unsigned long long)store->payload_end, FM_LAYER_VERSION );
						snprintf( detail, sizeof( detail ),
							"store opens; registry %s, payload file writable", version_seen ? "parsed at layer_version 2" : "absent (a fresh store is valid)" );
						diag_stage( &d, "field_store_open", 1, "OK", detail, values );
					}
				}
			}
		}
	}

	/* ---- stage 3: registry sync ---- */
	if( !store )
	{
		diag_stage( &d, "registry_sync", 0, "STORE_UNAVAILABLE",
			"no store handle (see field_store_open): registry consistency cannot be measured", NULL );
	}
	else
	{
		char payload_path[1024];
		long file_size;
		size_t i, verified = 0;
		int bad = 0;
		const char * bad_code = "";
		snprintf( payload_path, sizeof( payload_path ), "%s/field_payloads.bin", store_dir );
		file_size = diag_file_size( payload_path );
		if( file_size < 0 ) file_size = 0;
		if( (uint64_t)file_size < store->payload_end ) { bad = 1; bad_code = "REGISTRY_PAYLOAD_MISMATCH"; }
		for( i = 0; i < store->count && !bad; i++ )
			if( store->entries[i].offset + store->entries[i].length > (uint64_t)file_size ) { bad = 1; bad_code = "REGISTRY_PAYLOAD_MISMATCH"; }
		if( !bad )
		{
			size_t stride = 1;
			if( store->count > 8192 ) stride = ( store->count + 8191 ) / 8192;
			for( i = 0; i < store->count; i += stride )
			{
				if( fm_verify_address( store, store->entries[i].address ) ) verified++;
				else { bad = 1; bad_code = "REGISTRY_VERIFY_FAILED"; break; }
			}
		}
		if( bad )
		{
			snprintf( detail, sizeof( detail ),
				"the registry and the payload file disagree (payload file %ld bytes, registry payload_end %llu): the store was interrupted mid-write or tampered with — rebuild it from a clean directory",
				file_size, (unsigned long long)store->payload_end );
			diag_stage( &d, "registry_sync", 0, bad_code, detail, NULL );
		}
		else
		{
			long tail = file_size - (long)store->payload_end;
			snprintf( values, sizeof( values ), "{\"entries\":%lu,\"addresses_verified\":%lu,\"payload_bytes\":%ld,\"registered_bytes\":%llu,\"unregistered_tail_bytes\":%ld}",
				(unsigned long)store->count, (unsigned long)verified, file_size,
				(unsigned long long)store->payload_end, tail );
			snprintf( detail, sizeof( detail ),
				"every registry entry sits inside the payload file and every sampled address re-derives;%s",
				tail > 0 ? " the payload file carries an unregistered tail (the adapter's deferred-registry state after an interrupted run — named divergence D2, not corruption)" : " no unregistered tail" );
			diag_stage( &d, "registry_sync", 1, "OK", detail, values );
		}
	}

	/* ---- stage 4: Eq 2 gate state ---- */
	{
		double c = live ? live->coherence : ( other ? other->coherence : 1.0 );
		long long step = live ? live->machine_step : ( other ? other->machine_step : 1 );
		double e = vm_eq2_emergence( c, step );
		int stale = ( live && fabs( e - live->emergence ) > 1e-9 ) ||
			( !live && other && fabs( e - other->emergence ) > 1e-9 );
		snprintf( values, sizeof( values ), "{\"coherence\":%.17g,\"emergence\":%.17g,\"threshold\":%.17g,\"step\":%lld}",
			c, e, FM_COHERENCE_THRESHOLD, step );
		if( stale )
		{
			diag_stage( &d, "eq2_gate", 0, "GATE_STATE_STALE",
				"the session's recorded emergence does not recompute from its coherence and step: the machine-state dynamics are inconsistent — do not trust this session, reboot it", values );
		}
		else if( e < FM_COHERENCE_THRESHOLD )
		{
			snprintf( detail, sizeof( detail ),
				"Eq 2 emergence %.6g is below C_crit %.6g at coherence %.6g: the gate is closed and stepping refuses — the memory agreement has fallen; check registry_sync and restore from a snapshot", e, FM_COHERENCE_THRESHOLD, c );
			diag_stage( &d, "eq2_gate", 0, "GATE_CLOSED", detail, values );
		}
		else
		{
			if( other && !live )
				snprintf( detail, sizeof( detail ), "live %s session: emergence %.6g >= C_crit %.6g, the gate is open",
					other->core, e, FM_COHERENCE_THRESHOLD );
			else
				snprintf( detail, sizeof( detail ), "%s: emergence %.6g >= C_crit %.6g, the gate is open",
					live ? "live session" : "reference state (no session: evaluated at C=1, step 1)", e, FM_COHERENCE_THRESHOLD );
			diag_stage( &d, "eq2_gate", 1, "OK", detail, values );
		}
	}

	/* ---- stage 5: boot image landing (probe, or live regions) ---- */
	if( image_unreadable )
	{
		snprintf( detail, sizeof( detail ), "the boot image at %s could not be read: supply an existing, readable image file", image_path );
		diag_stage( &d, "boot_image_landing", 0, "IMAGE_UNREADABLE", detail, NULL );
	}
	else if( is_x64_elf )
	{
		diag_stage( &d, "boot_image_landing", 2, "WRONG_CORE_IMAGE",
			"the supplied image is an x86_64 ELF: the RISC-V landing probe does not apply — the x86_64 core's own probe is in the cores report", NULL );
	}
	else if( is_sys_image )
	{
		diag_stage( &d, "boot_image_landing", 2, "WRONG_CORE_IMAGE",
			"the supplied image is a bootable disk image: the RISC-V landing probe does not apply — the x86_64sys core's own probe is in the cores report", NULL );
	}
	else if( image )
	{
		if( (uint64_t)image_len > (uint64_t)ram_amt )
		{
			snprintf( detail, sizeof( detail ), "the image is %lu bytes and RAM is %lu: it cannot land — supply a smaller image or a larger ram",
				(unsigned long)image_len, (unsigned long)ram_amt );
			diag_stage( &d, "boot_image_landing", 0, "IMAGE_TOO_LARGE", detail, NULL );
		}
		else
		{
			snprintf( probe_dir, sizeof( probe_dir ), "%s.diag-probe", store_dir );
			have_probe_dir = 1;
			diag_probe_cleanup( probe_dir ); /* clear any interrupted earlier probe */
			plat_mkdir( probe_dir );
			{
				vm_io io;
				io.uart_out = diag_uart_out;
				io.kb_hit = diag_kb_hit;
				io.kb_read = diag_kb_read;
				io.text_out = diag_text_out;
				io.ctx = &probe_cap;
				probe = vm_session_new( probe_dir, ram_amt, &io );
			}
			if( !probe )
			{
				diag_stage( &d, "boot_image_landing", 0, "PROBE_STORE_FAILED",
					"could not open the throwaway probe store beside the real store: the parent directory is not writable", NULL );
			}
			else
			{
				probe->fail_on_all_faults = 1;
				if( vm_session_boot( probe, image, image_len, NULL, 0, NULL ) != 0 )
				{
					diag_stage( &d, "boot_image_landing", 0, "BOOT_FAILED",
						"vm_session_boot refused the image in the probe store: the image does not land (load_image or DTB placement failed) — check the image bytes and ram size", NULL );
				}
				else
				{
					uint8_t * payload = NULL;
					size_t plen = 0;
					int ok0 = fm_resolve( probe->store, fm_guestmem_region_address( probe->mem, 0 ), &payload, &plen ) == 0 && payload != NULL;
					free( payload ); payload = NULL;
					{
						int okr = fm_resolve( probe->store, probe->mem->rest_address, &payload, &plen ) == 0 && payload != NULL;
						free( payload );
						if( ok0 && okr )
						{
							snprintf( values, sizeof( values ), "{\"regions\":%d,\"image_bytes\":%lu}", probe->mem->nregions, (unsigned long)image_len );
							diag_stage( &d, "boot_image_landing", 1, "OK",
								"the image boots in the probe store; region 0 and the resting payload resolve digest-verified from the field", values );
						}
						else
						{
							diag_stage( &d, "boot_image_landing", 0, "LANDING_UNRESOLVABLE",
								"the image booted but a landed region does not resolve digest-verified: the store wrote back inconsistent payloads — treat the store medium as failing", NULL );
						}
					}
				}
			}
		}
	}
	else if( live && live->mem )
	{
		uint8_t * payload = NULL;
		size_t plen = 0;
		int ok0 = fm_resolve( live->store, fm_guestmem_region_address( live->mem, 0 ), &payload, &plen ) == 0 && payload != NULL;
		free( payload ); payload = NULL;
		{
			int okl = fm_resolve( live->store, fm_guestmem_region_address( live->mem, live->mem->nregions - 1 ), &payload, &plen ) == 0 && payload != NULL;
			free( payload ); payload = NULL;
			{
				int okr = fm_resolve( live->store, live->mem->rest_address, &payload, &plen ) == 0 && payload != NULL;
				free( payload );
				if( ok0 && okl && okr )
				{
					snprintf( values, sizeof( values ), "{\"regions\":%d}", live->mem->nregions );
					diag_stage( &d, "boot_image_landing", 1, "OK",
						"live session: region 0, the last region and the resting payload all resolve digest-verified (no probe image supplied)", values );
				}
				else
				{
					diag_stage( &d, "boot_image_landing", 0, "LANDING_UNRESOLVABLE",
						"a landed region of the live machine does not resolve digest-verified: the store has been altered under the session — restore from a snapshot or reboot", NULL );
				}
			}
		}
	}
	else if( other )
	{
		snprintf( detail, sizeof( detail ), "a %s machine is booted and live: the RISC-V landing probe does not apply to its core — its pages land in this same store at its own sync points (no probe image supplied)", other->core );
		diag_stage( &d, "boot_image_landing", 2, "OTHER_CORE_SESSION", detail, NULL );
	}
	else
	{
		diag_stage( &d, "boot_image_landing", 0, "NO_IMAGE",
			"no boot image supplied and no machine is booted: pass an image to diagnose the boot path end to end", NULL );
	}

	/* ---- stage 6: constitution dispatch self-check ---- */
	{
		int seen[FM_FIELD_UNITS_TOTAL];
		int kinds_seen[3] = { 0, 0, 0 };
		int covered = 0, bad = 0, checked = 0, i;
		memset( seen, 0, sizeof( seen ) );
		for( i = 0; i < 3560; i++ )
		{
			char seed[48], hex[65];
			uint8_t digest[32];
			int unit, kind;
			double phase;
			snprintf( seed, sizeof( seed ), "field-vm-diag-%d", i );
			sha256_once( (const uint8_t *)seed, strlen( seed ), digest );
			sha256_hex( digest, hex );
			fm_dispatch_unit( hex, &unit, &kind, &phase );
			checked++;
			if( unit < 0 || unit >= FM_FIELD_UNITS_TOTAL ) { bad++; continue; }
			if( kind != ( unit < FM_FIELD_GPU_UNITS ? 0 : ( unit < FM_FIELD_GPU_UNITS + FM_FIELD_CORE_UNITS ? 1 : 2 ) ) ) bad++;
			if( !( phase > 0.0 && phase <= 2.0 * FM_PI ) ) bad++;
			if( !seen[unit] ) { seen[unit] = 1; covered++; }
			kinds_seen[kind]++;
		}
		if( live || probe )
		{
			vm_session * s = probe ? probe : live;
			for( i = 0; i < 4; i++ )
			{
				int unit, kind;
				double phase;
				fm_dispatch_unit( s->dev_addr[i], &unit, &kind, &phase );
				checked++;
				if( unit < 0 || unit >= FM_FIELD_UNITS_TOTAL ) bad++;
			}
		}
		snprintf( values, sizeof( values ), "{\"addresses_checked\":%d,\"units_covered\":%d,\"units_total\":%d}", checked, covered, FM_FIELD_UNITS_TOTAL );
		if( bad || covered < 350 || !kinds_seen[0] || !kinds_seen[1] || !kinds_seen[2] )
		{
			snprintf( detail, sizeof( detail ), "dispatch self-check failed: %d bad results, %d/356 units covered — the constitution mapping in the adapter disagrees with its own ranges", bad, covered );
			diag_stage( &d, "dispatch_self_check", 0, "DISPATCH_OUT_OF_RANGE", detail, values );
		}
		else
		{
			snprintf( detail, sizeof( detail ), "dispatch resolves %d addresses inside the 356-unit constitution, %d units covered, all three kinds present, every phase in (0, 2pi]", checked, covered );
			diag_stage( &d, "dispatch_self_check", 1, "OK", detail, values );
		}
	}

	/* ---- stage 7: first-steps execution (probe only) ---- */
	if( probe )
	{
		uint64_t last = 0;
		int ret = 0, i;
		for( i = 0; i < 4; i++ )
		{
			uint64_t cycles = vm_session_cycles( probe );
			uint32_t elapsed = (uint32_t)( cycles - last );
			last += elapsed;
			ret = vm_session_step( probe, elapsed, 256 );
			if( ret != 0 && ret != 1 ) break;
		}
		{
			uint64_t cycles = vm_session_cycles( probe );
			snprintf( values, sizeof( values ), "{\"steps_requested\":1024,\"cycles_after\":%llu,\"step_return\":%d}", (unsigned long long)cycles, ret );
			if( ret == VM_RET_POWEROFF )
			{
				diag_stage( &d, "first_steps_execution", 1, "OK",
					"the probe machine executed to poweroff inside the first 1024 steps: the execution path works end to end", values );
			}
			else if( ret != 0 && ret != 1 )
			{
				snprintf( detail, sizeof( detail ),
					"the probe machine faulted in its first steps (step return %d): the image lands but does not execute — it is corrupt or not an RV32IMA image for this machine", ret );
				diag_stage( &d, "first_steps_execution", 0, "EXECUTION_FAULT", detail, values );
			}
			else if( cycles == 0 )
			{
				diag_stage( &d, "first_steps_execution", 0, "NO_PROGRESS",
					"stepping returned success but the cycle counter did not move: the core is not executing", values );
			}
			else
			{
				snprintf( detail, sizeof( detail ), "the probe machine executed its first 1024 steps and advanced to cycle %llu with the Eq 2 gate open", (unsigned long long)cycles );
				diag_stage( &d, "first_steps_execution", 1, "OK", detail, values );
			}
		}
	}
	else if( is_x64_elf )
	{
		diag_stage( &d, "first_steps_execution", 2, "WRONG_CORE_IMAGE",
			"the supplied image is an x86_64 ELF: first-steps execution is probed on its own core — see the cores report", NULL );
	}
	else if( is_sys_image )
	{
		diag_stage( &d, "first_steps_execution", 2, "WRONG_CORE_IMAGE",
			"the supplied image is a bootable disk image: first-steps execution is probed on its own core — see the cores report", NULL );
	}
	else if( image || image_unreadable )
	{
		diag_stage( &d, "first_steps_execution", 0, "PROBE_UNAVAILABLE",
			"no probe session (see boot_image_landing): first-steps execution could not be measured", NULL );
	}
	else if( live )
	{
		snprintf( values, sizeof( values ), "{\"instructions\":%llu,\"cycles\":%llu}", (unsigned long long)live->instructions, (unsigned long long)vm_session_cycles( live ) );
		diag_stage( &d, "first_steps_execution", 1, "OK",
			"live session supplied (no probe image): execution is evidenced by the live machine's own counters; supply an image to probe first-steps execution independently", values );
	}
	else if( other )
	{
		snprintf( values, sizeof( values ), "{\"instructions\":%llu,\"console_bytes\":%llu}", (unsigned long long)other->instructions, (unsigned long long)other->console_bytes );
		snprintf( detail, sizeof( detail ), "live %s session supplied (no probe image): execution is evidenced by the live machine's own counters; the RISC-V first-steps probe does not apply to its core — supply an image for its own core to probe it independently", other->core );
		diag_stage( &d, "first_steps_execution", 1, "OK", detail, values );
	}
	else
	{
		diag_stage( &d, "first_steps_execution", 0, "NO_IMAGE",
			"no boot image supplied and no machine is booted: nothing to execute", NULL );
	}

	/* ---- stage 8: console path ---- */
	if( probe )
	{
		size_t before = probe_cap.len;
		probe->io.uart_out( probe->io.ctx, 'F' );
		probe->io.text_out( probe->io.ctx, "" );
		if( probe_cap.len == before + 1 && probe_cap.buf[before] == 'F' )
		{
			diag_stage( &d, "console_path", 1, "OK",
				"a sentinel byte driven through the session's own uart callback lands in the capture buffer: the console path is wired end to end", NULL );
		}
		else
		{
			diag_stage( &d, "console_path", 0, "CONSOLE_PATH_BROKEN",
				"a sentinel byte through the session's uart callback did not reach the capture buffer: guest output would be lost", NULL );
		}
	}
	else if( live )
	{
		if( live->io.uart_out && live->io.text_out )
		{
			diag_stage( &d, "console_path", 1, "OK",
				"live session: uart and text callbacks are wired (the live capture is not probed — probing would inject bytes into guest output)", NULL );
		}
		else
		{
			diag_stage( &d, "console_path", 0, "CONSOLE_PATH_BROKEN",
				"the live session has a null console callback: guest output has nowhere to go", NULL );
		}
	}
	else if( is_x64_elf )
	{
		diag_stage( &d, "console_path", 2, "WRONG_CORE_IMAGE",
			"the supplied image is an x86_64 ELF: its console path is probed on its own core — see the cores report", NULL );
	}
	else if( is_sys_image )
	{
		diag_stage( &d, "console_path", 2, "WRONG_CORE_IMAGE",
			"the supplied image is a bootable disk image: its console path is probed on its own core — see the cores report", NULL );
	}
	else if( other )
	{
		snprintf( detail, sizeof( detail ), "a %s machine is booted and live: its console path is its own core's capture, carried by its run responses (the RISC-V console probe does not apply — probing it would inject bytes into guest output)", other->core );
		diag_stage( &d, "console_path", 2, "OTHER_CORE_SESSION", detail, NULL );
	}
	else
	{
		diag_stage( &d, "console_path", 0, "CONSOLE_UNTESTABLE",
			"no probe or live session exists to test the console path against (see boot_image_landing)", NULL );
	}

	/* ---- stage 9: the field Omega GPUs ---- */
	{
		fgpu_rates r;
		double pi_c = pow( FM_PHI, FM_PI );
		double D_c = 1364.0 * pow( FM_PHI, 0.0 );
		double F_c = 528.0 * pow( FM_PHI, 85.0 );
		double fops_c = D_c * pi_c * F_c;
		double holo_c = fops_c * 108.0;
		double vc_c = pow( pi_c, pi_c ) * pow( 0.563263 / 0.563263, FM_PHI );
		double vops_c = holo_c * vc_c;
		double amp = fgpu_amplifier( 0.5, 0.8 );
		double amp_c = 0.5 * exp( FM_PHI * 0.8 ) * pow( 0.563263, 0.5 );
		double e1 = fgpu_eq1_at( 0.9, 0.7, 37 );
		double e1_i = 0.9;
		int i, gpu_bad = 0;
		fgpu_context gctx;
		fm_store * gstore = NULL;
		char gdir[1024];
		for( i = 0; i < 37; i++ ) e1_i = ( 1.0 / FM_PHI ) * e1_i + 0.7 * ( 1.0 - 1.0 / FM_PHI );
		/* the direct form, swept against the iterated recursion:
		 * the closed trajectory must reproduce iteration at every
		 * (anchor, agreement, distance) in the sweep at 1e-9 —
		 * including sub-1 agreements, which a live session's
		 * store-integrity rules keep at 1.0 in practice */
		{
			static const struct { double c0, a; long long k; } sweep[5] = {
				{ 0.9, 0.7, 37 }, { 0.2, 0.95, 500 }, { 0.99, 0.05, 3 },
				{ 0.4, 0.4, 1000 }, { 0.05, 0.5618, 250 }
			};
			int si;
			for( si = 0; si < 5; si++ )
			{
				double it = sweep[si].c0;
				double cf = fgpu_eq1_at( sweep[si].c0, sweep[si].a, sweep[si].k );
				long long j;
				for( j = 0; j < sweep[si].k; j++ )
					it = ( 1.0 / FM_PHI ) * it + sweep[si].a * ( 1.0 - 1.0 / FM_PHI );
				if( fabs( cf - it ) > 1e-9 ) gpu_bad = 1;
			}
		}
		fgpu_rates_at( 0.0, 85.0, 0.563263, &r );
		if( fabs( r.D - D_c ) > 1e-12 * D_c || fabs( r.F - F_c ) > 1e-12 * F_c ||
			fabs( r.field_ops - fops_c ) > 1e-12 * fops_c ||
			fabs( r.holographic_ops - holo_c ) > 1e-12 * holo_c ||
			fabs( r.vacuum_coupling - vc_c ) > 1e-12 * vc_c ||
			fabs( r.vacuum_ops - vops_c ) > 1e-12 * vops_c ) gpu_bad = 1;
		if( fabs( amp - amp_c ) > 1e-12 * amp_c ) gpu_bad = 1;
		if( fabs( e1 - e1_i ) > 1e-9 * e1_i ) gpu_bad = 1;
		/* routing proof in a throwaway store beside the real one:
		 * the four job classes must land on GPU units 0-3, one
		 * class each, and each unit must serve */
		snprintf( gdir, sizeof( gdir ), "%s.diag-gpu", store_dir );
		{
			char path[1024];
			snprintf( path, sizeof( path ), "%s/field_registry.json", gdir );
			remove( path );
			snprintf( path, sizeof( path ), "%s/field_payloads.bin", gdir );
			remove( path );
			plat_rmdir( gdir );
		}
		plat_mkdir( gdir );
		gstore = fm_store_open( gdir );
		if( !gstore ) gpu_bad = 1;
		else
		{
			memset( &gctx, 0, sizeof( gctx ) );
			if( fgpu_context_init( &gctx, gstore, "diag" ) != 0 ) gpu_bad = 1;
			else
			{
				uint8_t dg[32];
				for( i = 0; i < FGPU_NCLASSES; i++ )
				{
					if( gctx.class_unit[i] != i || gctx.class_kind[i] != 0 ) gpu_bad = 1;
					fgpu_serve( &gctx, i, 1.0 );
				}
				for( i = 0; i < FGPU_COUNT; i++ )
					if( gctx.jobs[i] < 1 ) gpu_bad = 1;
				fgpu_set_active( &gctx );
				fgpu_digest_hook( NULL, (const uint8_t *)"field-omega-gpu diagnose", 24, dg );
				fgpu_set_active( NULL );
				if( gctx.digest_jobs < 1 ) gpu_bad = 1;
			}
			fm_store_close( gstore );
			{
				char path[1024];
				snprintf( path, sizeof( path ), "%s/field_registry.json", gdir );
				remove( path );
				snprintf( path, sizeof( path ), "%s/field_payloads.bin", gdir );
				remove( path );
				snprintf( path, sizeof( path ), "%s/field_registry.json.tmp", gdir );
				remove( path );
				plat_rmdir( gdir );
			}
		}
		snprintf( values, sizeof( values ),
			"{\"units\":4,\"D\":%.17g,\"F\":%.17g,\"field_ops\":%.17g,\"holographic_ops\":%.17g,\"vacuum_coupling\":%.17g,\"vacuum_ops\":%.17g,\"amplifier\":%.17g,\"eq1_closed_form\":%.17g}",
			r.D, r.F, r.field_ops, r.holographic_ops, r.vacuum_coupling, r.vacuum_ops, amp, e1 );
		if( gpu_bad )
		{
			diag_stage( &d, "field_gpus", 0, "GPU_CHECK_FAILED",
				"a field Omega GPU check failed: the units' arithmetic disagrees with the corpus formulas recomputed here, or a job class does not route to its own GPU unit — the dynamics compute cannot be trusted to the units", values );
		}
		else
		{
			diag_stage( &d, "field_gpus", 1, "OK",
				"four field Omega GPUs: the rate surface at (g=0, n=85, c=0.563263) recomputes from the corpus formulas to 1e-12, the coherence amplifier checks, the Eq 1 closed form reproduces the iterated recursion across a 5-point sweep at 1e-9, and the four job classes route to GPU units 0-3, each serving", values );
		}
	}

	/* ---- the x86_64 core's own probe (the cores report) ---- */
	{
		fj_buf_init( &cores );
		fj_buf_add( &cores, "\"riscv32\":{\"report\":\"top-level\"},\"x86_64\":" );
		if( is_x64_elf )
		{
			char xdir[1024];
			x64_session * xs = NULL;
			int xok = 1;
			long instr = 0;
			int xstatus = -1;
			size_t out_len = 0;
			snprintf( xdir, sizeof( xdir ), "%s.diag-probe-x64", store_dir );
			{
				char path[1024];
				snprintf( path, sizeof( path ), "%s/field_registry.json", xdir );
				remove( path );
				snprintf( path, sizeof( path ), "%s/field_payloads.bin", xdir );
				remove( path );
				plat_rmdir( xdir );
			}
			plat_mkdir( xdir );
			xs = x64_session_new( xdir );
			if( !xs ) xok = 0;
			else
			{
				if( x64_session_boot( xs, image, image_len ) != 0 ) xok = 0;
				else
				{
					int guard = 0;
					while( guard++ < 40 )
					{
						uint64_t executed = 0;
						xstatus = x64_session_run( xs, 8192, &executed );
						instr += (long)executed;
						if( xstatus != X64_RET_RUNNING || executed == 0 ) break;
					}
					x64_session_sync( xs );
					out_len = xs->out_len;
					if( instr == 0 && xstatus != X64_RET_EXITED ) xok = 0;
					if( xstatus == X64_RET_FAULT ) xok = 0;
				}
			}
			{
				char vb[1024];
				snprintf( vb, sizeof( vb ),
					"{\"probed\":true,\"ok\":%s,\"stages\":[\"elf_image_landing\",\"first_steps_execution\",\"console_path\"],\"instructions\":%ld,\"status\":%d,\"exited\":%s,\"exit_code\":%d,\"output_bytes\":%lu,\"pages\":%lu}",
					xok ? "true" : "false", instr, xstatus,
					( xs && xs->exited ) ? "true" : "false", xs ? xs->exit_code : 0,
					(unsigned long)out_len, xs ? (unsigned long)xs->npages : 0UL );
				fj_buf_add( &cores, vb );
			}
			if( xs )
			{
				char staging[1100];
				snprintf( staging, sizeof( staging ), "%s", xs->staging_path );
				x64_session_free( xs );
				remove( staging );
			}
			{
				char path[1024];
				snprintf( path, sizeof( path ), "%s/field_registry.json", xdir );
				remove( path );
				snprintf( path, sizeof( path ), "%s/field_payloads.bin", xdir );
				remove( path );
				snprintf( path, sizeof( path ), "%s/field_registry.json.tmp", xdir );
				remove( path );
				plat_rmdir( xdir );
			}
		}
		else
		{
			fj_buf_add( &cores, "{\"probed\":false,\"ok\":true,\"detail\":\"no x86_64 ELF supplied: supply one as the diagnose image to probe the x86_64 core\"}" );
		}

	/* ---- the x86_64sys core's own probe (added stage) ---- */
	{
		fj_buf_add( &cores, ",\"x86_64sys\":" );
		if( is_sys_image )
		{
			char sdir[1024];
			sys_session * ss = NULL;
			int sok = 1;
			int sstatus = -1;
			size_t out_len = 0;
			int digest_match = 0;
			snprintf( sdir, sizeof( sdir ), "%s.diag-probe-sys", store_dir );
			{
				char path[1024];
				snprintf( path, sizeof( path ), "%s/field_registry.json", sdir );
				remove( path );
				snprintf( path, sizeof( path ), "%s/field_payloads.bin", sdir );
				remove( path );
				plat_rmdir( sdir );
			}
			plat_mkdir( sdir );
			ss = sys_session_new( sdir );
			if( !ss ) sok = 0;
			else
			{
				const char * boot_path = image_path;
				char staged_img[1100];
				staged_img[0] = 0;
				if( !boot_path )
				{
					/* image bytes arrived inline: stage them to a file */
					FILE * tf;
					snprintf( staged_img, sizeof( staged_img ), "%s.diag-probe-sys.img", store_dir );
					tf = fopen( staged_img, "wb" );
					if( tf ) { fwrite( image, 1, image_len, tf ); fclose( tf ); boot_path = staged_img; }
				}
				if( !boot_path || sys_session_boot( ss, boot_path ) != 0 ) sok = 0;
				else
				{
					sstatus = sys_session_run( ss );
					out_len = ss->out_len;
					if( !ss->halted ) sok = 0;
					/* transcript digest check: the RAMDIGEST value
					 * must equal the LMTEST PASS value */
					if( ss->out && ss->out_len )
					{
						const char * t = (const char *)ss->out;
						const char * d1 = strstr( t, "RAMDIGEST=" );
						const char * d2 = strstr( t, "LMTEST PASS " );
						if( d1 && d2 && memcmp( d1 + 10, d2 + 12, 16 ) == 0 ) digest_match = 1;
						else sok = 0;
					}
					else sok = 0;
				}
				if( staged_img[0] ) remove( staged_img );
			}
			{
				char vb[1024];
				snprintf( vb, sizeof( vb ),
					"{\"probed\":true,\"ok\":%s,\"stages\":[\"disk_image_landing\",\"bios_boot_longmode\",\"com1_transcript_digest\"],\"status\":%d,\"halted\":%s,\"transcript_bytes\":%lu,\"pages\":%lu,\"digest_match\":%s,\"mmio\":%llu}",
					sok ? "true" : "false", sstatus,
					( ss && ss->halted ) ? "true" : "false",
					(unsigned long)out_len, ss ? (unsigned long)ss->npages : 0UL,
					digest_match ? "true" : "false",
					ss ? (unsigned long long)ss->mmio_count : 0ULL );
				fj_buf_add( &cores, vb );
			}
			if( ss ) sys_session_free( ss );
			{
				char path[1024];
				snprintf( path, sizeof( path ), "%s/field_registry.json", sdir );
				remove( path );
				snprintf( path, sizeof( path ), "%s/field_payloads.bin", sdir );
				remove( path );
				snprintf( path, sizeof( path ), "%s/field_registry.json.tmp", sdir );
				remove( path );
				plat_rmdir( sdir );
			}
		}
		else
		{
			fj_buf_add( &cores, "{\"probed\":false,\"ok\":true,\"detail\":\"no bootable disk image supplied: supply one (MBR-signature image) as the diagnose image to probe the x86_64sys core\"}" );
		}
	}
		/* the cores buffer is function-scope: the assemble step
		 * below appends it to the report */
	}

	/* ---- assemble ---- */
	mode = probe ? ( live ? "live+probe" : "probe" ) : ( ( live || other ) ? "live" : "store" );
	fj_buf_init( &out );
	fj_buf_add( &out, "{\"ok\":" );
	fj_buf_add( &out, d.failures == 0 ? "true" : "false" );
	fj_buf_add( &out, ",\"diagnose\":true,\"mode\":" );
	fj_buf_add_json_string( &out, mode );
	fj_buf_add( &out, ",\"store\":" );
	fj_buf_add_json_string( &out, store_dir );
	fj_buf_add( &out, ",\"failing_stage\":" );
	if( d.failing[0] ) fj_buf_add_json_string( &out, d.failing );
	else fj_buf_add( &out, "null" );
	fj_buf_add( &out, ",\"stages\":[" );
	if( d.stages.buf ) fj_buf_add( &out, d.stages.buf );
	fj_buf_add( &out, "],\"cores\":{" );
	if( cores.buf ) fj_buf_add( &out, cores.buf );
	fj_buf_add( &out, "}}" );

	if( out_ok ) *out_ok = d.failures == 0;
	if( probe ) vm_session_free( probe );
	if( have_probe_dir ) diag_probe_cleanup( probe_dir );
	if( store ) fm_store_close( store );
	free( probe_cap.buf );
	free( image_owned );
	fj_buf_free( &d.stages );
	fj_buf_free( &cores );
	if( !out.buf ) { out.buf = (char *)malloc( 3 ); strcpy( out.buf, "{}" ); }
	return out.buf;
}

/* ---------------- CLI ---------------- */

int diagnose_main( int argc, char ** argv )
{
	const char * store_dir = getenv( "FIELD_STORE_DIR" );
	const char * image_path = NULL;
	uint64_t ram = 64ull * 1024 * 1024;
	int i, ok = 0;
	char * json;
	if( !store_dir || !store_dir[0] ) store_dir = "./field-vm-store";
	for( i = 2; i < argc; i++ )
	{
		if( strcmp( argv[i], "--store" ) == 0 && i + 1 < argc ) store_dir = argv[++i];
		else if( strcmp( argv[i], "--image" ) == 0 && i + 1 < argc ) image_path = argv[++i];
		else if( strcmp( argv[i], "--ram" ) == 0 && i + 1 < argc ) ram = strtoull( argv[++i], NULL, 0 );
		else
		{
			fprintf( stderr, "usage: field-vm diagnose [--store DIR] [--image PATH] [--ram BYTES]\n" );
			return 2;
		}
	}
	plat_mkdir( store_dir );
	json = vm_diagnose_json( store_dir, NULL, image_path, NULL, 0, (uint32_t)ram, NULL, &ok );
	printf( "%s\n", json );
	free( json );
	return ok ? 0 : 1;
}
