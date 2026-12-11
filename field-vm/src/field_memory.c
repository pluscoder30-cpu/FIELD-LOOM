/* field_memory.c — see field_memory.h. Portable C99; the only
 * platform-facing calls are stdio file operations, identical on
 * Windows and POSIX. The model implemented here is field layer v2's,
 * value for value: same constants (the literals below round to the
 * identical doubles the Python layer computes), same address
 * derivation, same carrier shape, same store schema. */
#include "field_memory.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fjson.h"
#include "sha256.h"

const double FM_PHI = 1.618033988749895;
const double FM_GOLDEN_ANGLE = 2.399963229728653;   /* 2*pi/phi^2 */
const double FM_PHASE_SEED = 1.9416110387254664;    /* pi/phi */
const double FM_PI = 3.141592653589793;

double fm_phase_at( long long step )
{
	double theta;
	if( step < 1 ) step = 1; /* steps start at 1: zero does not exist */
	theta = fmod( FM_PHASE_SEED + (double)step * FM_GOLDEN_ANGLE, 2.0 * FM_PI );
	if( theta == 0.0 ) theta = 2.0 * FM_PI;
	return theta;
}

/* ---------------- the digest hook ---------------- */

static fm_digest_fn g_fm_digest_hook;
static void * g_fm_digest_ctx;

void fm_set_digest_hook( fm_digest_fn fn, void * ctx )
{
	g_fm_digest_hook = fn;
	g_fm_digest_ctx = ctx;
}

/* Every digest the adapter computes goes through here: the GPU
 * digest hook when installed, the in-tree SHA-256 otherwise.
 * Identical output either way. */
static void fm_digest( const uint8_t * data, size_t len, uint8_t out[32] )
{
	if( g_fm_digest_hook ) g_fm_digest_hook( g_fm_digest_ctx, data, len, out );
	else sha256_once( data, len, out );
}

/* ---------------- helpers ---------------- */

static char * fm_strdup( const char * s )
{
	size_t n = strlen( s ) + 1;
	char * p = (char *)malloc( n );
	if( p ) memcpy( p, s, n );
	return p;
}

static void fm_epoch_key( long long epoch, uint8_t out[32] )
{
	double theta = fm_phase_at( epoch );
	uint64_t phase_word = (uint64_t)( theta * 1000000000.0 );
	uint8_t buf[8 + 8 + 14];
	int i;
	memcpy( buf, "field-layer-v2", 14 );
	for( i = 0; i < 8; i++ ) buf[14 + i] = (uint8_t)( ( (uint64_t)epoch >> ( i * 8 ) ) & 0xFF );
	for( i = 0; i < 8; i++ ) buf[22 + i] = (uint8_t)( ( phase_word >> ( i * 8 ) ) & 0xFF );
	fm_digest( buf, sizeof( buf ), out );
}

static int fm_carrier_shape( const uint8_t * payload, size_t len, double * shape, int * out_len )
{
	int blocks = (int)( ( len + FM_CARRIER_BLOCK - 1 ) / FM_CARRIER_BLOCK );
	int i;
	if( blocks > FM_CARRIER_MAX_BLOCKS ) blocks = FM_CARRIER_MAX_BLOCKS;
	for( i = 0; i < blocks; i++ )
	{
		uint8_t digest[32];
		uint64_t u64 = 0;
		size_t blen = len - (size_t)i * FM_CARRIER_BLOCK;
		int j;
		if( blen > FM_CARRIER_BLOCK ) blen = FM_CARRIER_BLOCK;
		fm_digest( payload + (size_t)i * FM_CARRIER_BLOCK, blen, digest );
		for( j = 0; j < 8; j++ ) u64 |= ( (uint64_t)digest[j] ) << ( j * 8 );
		{
			double u = (double)u64 / 18446744073709551616.0; /* 2^64 */
			double frac = fmod( u + (double)i / FM_PHI, 1.0 );
			shape[i] = 2.0 * FM_PI * frac;
		}
	}
	*out_len = blocks;
	return 0;
}

/* ---------------- store: load / save ---------------- */

static int fm_store_save( fm_store * st )
{
	fj_buf b;
	size_t i;
	char * tmp_path;
	FILE * f;
	fj_buf_init( &b );
	fj_buf_add( &b, "{\"layer_version\": 2, \"entries\": {" );
	for( i = 0; i < st->count; i++ )
	{
		fm_entry * e = &st->entries[i];
		int j;
		if( i ) fj_buf_add( &b, ", " );
		fj_buf_add_json_string( &b, e->address );
		fj_buf_add( &b, ": {" );
		fj_buf_add( &b, "\"name\": " );
		fj_buf_add_json_string( &b, e->name );
		fj_buf_addf( &b, ", \"offset\": %llu, \"length\": %llu, \"sha256\": \"%s\", \"landing_step\": %lld, \"phase\": %.17g, \"carrier_shape\": [",
			(unsigned long long)e->offset, (unsigned long long)e->length, e->sha256, e->landing_step, e->phase );
		for( j = 0; j < e->carrier_len; j++ )
		{
			if( j ) fj_buf_add( &b, ", " );
			fj_buf_addf( &b, "%.17g", e->carrier_shape[j] );
		}
		fj_buf_add( &b, "]}" );
	}
	fj_buf_addf( &b, "}, \"landing_step\": %lld, \"payload_end\": %llu}",
		st->landing_step, (unsigned long long)st->payload_end );

	tmp_path = (char *)malloc( strlen( st->registry_path ) + 5 );
	sprintf( tmp_path, "%s.tmp", st->registry_path );
	f = fopen( tmp_path, "wb" );
	if( !f ) { free( tmp_path ); fj_buf_free( &b ); return -1; }
	fwrite( b.buf, 1, b.len, f );
	fclose( f );
	rename( tmp_path, st->registry_path );
	free( tmp_path );
	fj_buf_free( &b );
	return 0;
}

static char * fm_read_file( const char * path, size_t * out_len )
{
	FILE * f = fopen( path, "rb" );
	long n;
	char * buf;
	if( !f ) return NULL;
	fseek( f, 0, SEEK_END );
	n = ftell( f );
	fseek( f, 0, SEEK_SET );
	buf = (char *)malloc( (size_t)n + 1 );
	if( !buf ) { fclose( f ); return NULL; }
	if( n > 0 && fread( buf, 1, (size_t)n, f ) != (size_t)n ) { free( buf ); fclose( f ); return NULL; }
	buf[n] = 0;
	fclose( f );
	if( out_len ) *out_len = (size_t)n;
	return buf;
}

/* Read the registry file into a handle that holds no entries.
 * Returns 1 when a registry was read, 0 when there is none yet,
 * -1 on a foreign layer version. Shared by open and reload so
 * the two can never drift. */
static int fm_store_read_registry( fm_store * st )
{
	char * text = fm_read_file( st->registry_path, NULL );
	int loaded = 0;
	if( !text ) return 0;
	{
		char err[128];
		fj_value * root = fj_parse( text, err, sizeof( err ) );
		free( text );
		if( root )
		{
			fj_value * ver = fj_obj_get( root, "layer_version" );
			fj_value * entries = fj_obj_get( root, "entries" );
			fj_value * ls = fj_obj_get( root, "landing_step" );
			fj_value * pe = fj_obj_get( root, "payload_end" );
			size_t i;
			if( ver && (int)ver->num != FM_LAYER_VERSION )
			{
				/* the layer refuses a foreign-version store; so does the adapter */
				fj_free( root );
				return -1;
			}
			if( ls ) st->landing_step = (long long)ls->num;
			if( pe ) st->payload_end = (uint64_t)pe->num;
			if( entries && entries->type == FJ_OBJ )
			{
				st->cap = entries->count ? entries->count : 1;
				st->entries = (fm_entry *)calloc( st->cap, sizeof( fm_entry ) );
				for( i = 0; i < entries->count; i++ )
				{
					fj_value * e = entries->items[i];
					fm_entry * fe = &st->entries[st->count];
					fj_value * v;
					memset( fe, 0, sizeof( *fe ) );
					strncpy( fe->address, entries->keys[i], 64 );
					v = fj_obj_get( e, "name" );
					fe->name = fm_strdup( v && v->str ? v->str : "" );
					v = fj_obj_get( e, "offset" ); fe->offset = v ? (uint64_t)v->num : 0;
					v = fj_obj_get( e, "length" ); fe->length = v ? (uint64_t)v->num : 0;
					v = fj_obj_get( e, "sha256" ); if( v && v->str ) strncpy( fe->sha256, v->str, 64 );
					v = fj_obj_get( e, "landing_step" ); fe->landing_step = v ? (long long)v->num : 1;
					v = fj_obj_get( e, "phase" ); fe->phase = v ? v->num : 0;
					v = fj_obj_get( e, "carrier_shape" );
					if( v && v->type == FJ_ARR )
					{
						size_t j;
						fe->carrier_len = (int)v->count;
						fe->carrier_shape = (double *)malloc( sizeof( double ) * ( v->count ? v->count : 1 ) );
						for( j = 0; j < v->count; j++ ) fe->carrier_shape[j] = v->items[j]->num;
					}
					st->count++;
				}
			}
			loaded = 1;
			fj_free( root );
		}
	}
	return loaded;
}

fm_store * fm_store_open( const char * dir )
{
	fm_store * st = (fm_store *)calloc( 1, sizeof( fm_store ) );
	size_t dlen;
	if( !st ) return NULL;
	dlen = strlen( dir );
	st->dir = fm_strdup( dir );
	st->registry_path = (char *)malloc( dlen + 32 );
	st->payload_path = (char *)malloc( dlen + 32 );
	sprintf( st->registry_path, "%s/field_registry.json", dir );
	sprintf( st->payload_path, "%s/field_payloads.bin", dir );
	if( fm_store_read_registry( st ) < 0 )
	{
		fm_store_close( st );
		return NULL;
	}
	return st;
}

void fm_store_close( fm_store * st )
{
	size_t i;
	if( !st ) return;
	if( st->registry_dirty ) fm_store_flush( st );
	for( i = 0; i < st->count; i++ )
	{
		free( st->entries[i].name );
		free( st->entries[i].carrier_shape );
	}
	free( st->entries );
	free( st->dir );
	free( st->registry_path );
	free( st->payload_path );
	free( st );
}

int fm_store_reload( fm_store * st )
{
	size_t i;
	int rc;
	if( !st ) return -1;
	for( i = 0; i < st->count; i++ )
	{
		free( st->entries[i].name );
		free( st->entries[i].carrier_shape );
	}
	free( st->entries );
	st->entries = NULL;
	st->count = 0;
	st->cap = 0;
	st->landing_step = 0;
	st->payload_end = 0;
	rc = fm_store_read_registry( st );
	st->registry_dirty = 0;
	return rc < 0 ? -1 : 0;
}

/* ---------------- land / resolve / verify ---------------- */

int fm_land( fm_store * st, const char * name, const uint8_t * payload, size_t len, char out_address[65] )
{
	long long step = st->landing_step + 1; /* steps start at 1 */
	uint8_t digest[32];
	uint8_t ekey[32];
	sha256_ctx ctx;
	fm_entry * e;
	FILE * f;

	fm_digest( payload, len, digest );
	fm_epoch_key( step, ekey );

	sha256_init( &ctx );
	sha256_update( &ctx, ekey, 32 );
	sha256_update( &ctx, (const uint8_t *)name, strlen( name ) );
	sha256_update( &ctx, digest, 32 );
	{
		uint8_t addr_digest[32];
		sha256_final( &ctx, addr_digest );
		sha256_hex( addr_digest, out_address );
	}

	if( st->count == st->cap )
	{
		size_t ncap = st->cap ? st->cap * 2 : 64;
		fm_entry * ne = (fm_entry *)realloc( st->entries, ncap * sizeof( fm_entry ) );
		if( !ne ) return -1;
		st->entries = ne;
		st->cap = ncap;
	}
	e = &st->entries[st->count];
	memset( e, 0, sizeof( *e ) );
	strncpy( e->address, out_address, 64 );
	e->name = fm_strdup( name );
	e->offset = st->payload_end;
	e->length = len;
	sha256_hex( digest, e->sha256 );
	e->landing_step = step;
	e->phase = fm_phase_at( step );
	e->carrier_shape = (double *)malloc( sizeof( double ) * FM_CARRIER_MAX_BLOCKS );
	fm_carrier_shape( payload, len, e->carrier_shape, &e->carrier_len );

	f = fopen( st->payload_path, "ab" );
	if( !f ) return -1;
	if( len ) fwrite( payload, 1, len, f );
	fclose( f );
	st->payload_end += len;
	st->count++;
	st->landing_step = step;
	st->registry_dirty = 1;
	if( st->deferred ) return 0;
	return fm_store_flush( st );
}

int fm_preview_address( fm_store * st, const char * name, const uint8_t * payload, size_t len, long long step, char out_address[65] )
{
	uint8_t digest[32];
	uint8_t ekey[32];
	sha256_ctx ctx;
	uint8_t addr_digest[32];
	(void)st;
	fm_digest( payload, len, digest );
	fm_epoch_key( step, ekey );
	sha256_init( &ctx );
	sha256_update( &ctx, ekey, 32 );
	sha256_update( &ctx, (const uint8_t *)name, strlen( name ) );
	sha256_update( &ctx, digest, 32 );
	sha256_final( &ctx, addr_digest );
	sha256_hex( addr_digest, out_address );
	return 0;
}

void fm_store_set_deferred( fm_store * st, int on )
{
	st->deferred = on;
}

int fm_store_flush( fm_store * st )
{
	int rc = fm_store_save( st );
	if( rc == 0 ) st->registry_dirty = 0;
	return rc;
}

const fm_entry * fm_find( fm_store * st, const char * address )
{
	size_t i;
	for( i = 0; i < st->count; i++ )
		if( strcmp( st->entries[i].address, address ) == 0 ) return &st->entries[i];
	return NULL;
}

static int fm_read_payload( fm_store * st, const fm_entry * e, uint8_t * out )
{
	FILE * f = fopen( st->payload_path, "rb" );
	if( !f ) return -1;
	if( fseek( f, (long)e->offset, SEEK_SET ) != 0 ) { fclose( f ); return -1; }
	if( e->length && fread( out, 1, (size_t)e->length, f ) != (size_t)e->length ) { fclose( f ); return -1; }
	fclose( f );
	return 0;
}

int fm_resolve( fm_store * st, const char * address, uint8_t ** out, size_t * out_len )
{
	const fm_entry * e = fm_find( st, address );
	uint8_t * buf;
	uint8_t digest[32];
	char hex[65];
	if( !e ) return -1;
	buf = (uint8_t *)malloc( e->length ? (size_t)e->length : 1 );
	if( !buf ) return -1;
	if( fm_read_payload( st, e, buf ) != 0 ) { free( buf ); return -1; }
	fm_digest( buf, (size_t)e->length, digest );
	sha256_hex( digest, hex );
	if( strcmp( hex, e->sha256 ) != 0 ) { free( buf ); return -2; } /* digest check, as the layer raises */
	*out = buf;
	if( out_len ) *out_len = (size_t)e->length;
	return 0;
}

int fm_verify_address( fm_store * st, const char * address )
{
	const fm_entry * e = fm_find( st, address );
	uint8_t ekey[32];
	uint8_t digest[32];
	sha256_ctx ctx;
	uint8_t addr_digest[32];
	char hex[65];
	size_t i;
	if( !e ) return 0;
	for( i = 0; i < 32; i++ )
	{
		unsigned hi, lo;
		hi = (unsigned)( e->sha256[i * 2] >= 'a' ? e->sha256[i * 2] - 'a' + 10 : e->sha256[i * 2] - '0' );
		lo = (unsigned)( e->sha256[i * 2 + 1] >= 'a' ? e->sha256[i * 2 + 1] - 'a' + 10 : e->sha256[i * 2 + 1] - '0' );
		digest[i] = (uint8_t)( ( hi << 4 ) | lo );
	}
	fm_epoch_key( e->landing_step, ekey );
	sha256_init( &ctx );
	sha256_update( &ctx, ekey, 32 );
	sha256_update( &ctx, (const uint8_t *)e->name, strlen( e->name ) );
	sha256_update( &ctx, digest, 32 );
	sha256_final( &ctx, addr_digest );
	sha256_hex( addr_digest, hex );
	return strcmp( hex, address ) == 0;
}

double fm_coherence( fm_store * st, const char * address )
{
	const fm_entry * e = fm_find( st, address );
	uint8_t * buf;
	double * recomputed;
	int rlen = 0, compared, matches = 0, i;
	double agreement;
	if( !e ) return 1.0 / 2.0; /* unknown address: sub-threshold, never 0 */
	buf = (uint8_t *)malloc( e->length ? (size_t)e->length : 1 );
	if( !buf ) return 1.0 / 2.0;
	if( fm_read_payload( st, e, buf ) != 0 ) { free( buf ); return 1.0 / 2.0; }
	/* Direct form (derivations SS5): the carrier shape is a
	 * deterministic function of each block's digest, so if the
	 * payload's whole digest still equals the digest recorded at
	 * landing, every block's shape is the landed one and the
	 * agreement is exactly 1.0 — one hash instead of a per-block
	 * walk. On mismatch the agreement is a measured block count;
	 * the corpus gives no closed form for the partial case, and
	 * the measured path below runs unchanged. */
	{
		uint8_t digest[32];
		char hex[65];
		fm_digest( buf, (size_t)e->length, digest );
		sha256_hex( digest, hex );
		if( strcmp( hex, e->sha256 ) == 0 ) { free( buf ); return 1.0; }
	}
	recomputed = (double *)malloc( sizeof( double ) * FM_CARRIER_MAX_BLOCKS );
	fm_carrier_shape( buf, (size_t)e->length, recomputed, &rlen );
	compared = e->carrier_len > 1 ? e->carrier_len : 1;
	for( i = 0; i < e->carrier_len && i < rlen; i++ )
		if( fabs( e->carrier_shape[i] - recomputed[i] ) < 1e-6 ) matches++;
	agreement = (double)matches / (double)compared;
	free( recomputed );
	free( buf );
	if( agreement <= 0.0 ) agreement = 1.0 / (double)( compared + 1 ); /* zero does not exist */
	return agreement;
}

int fm_is_coherent( fm_store * st, const char * address )
{
	return fm_coherence( st, address ) >= FM_COHERENCE_THRESHOLD;
}

void fm_dispatch_unit( const char * address, int * unit, int * kind, double * phase )
{
	unsigned long v = strtoul( (char[]){ address[0], address[1], address[2], address[3], address[4], address[5], address[6], address[7], 0 }, NULL, 16 );
	int u = (int)( v % FM_FIELD_UNITS_TOTAL );
	if( unit ) *unit = u;
	if( kind ) *kind = u < FM_FIELD_GPU_UNITS ? 0 : ( u < FM_FIELD_GPU_UNITS + FM_FIELD_CORE_UNITS ? 1 : 2 );
	if( phase ) *phase = fm_phase_at( u + 1 );
}

/* ---------------- guest memory ---------------- */

fm_guestmem * fm_guestmem_new( fm_store * st, uint32_t ram_size )
{
	fm_guestmem * gm = (fm_guestmem *)calloc( 1, sizeof( fm_guestmem ) );
	uint8_t * rest;
	int i;
	if( !gm ) return NULL;
	gm->store = st;
	fm_store_set_deferred( st, 1 ); /* a VM run re-lands constantly; flush at sync points */
	gm->ram_size = ram_size;
	gm->nregions = (int)( ram_size / FM_REGION_SIZE );
	gm->dir = (char (*)[65])malloc( sizeof( char[65] ) * (size_t)gm->nregions );
	rest = (uint8_t *)calloc( 1, FM_REGION_SIZE );
	/* The resting payload: an untouched region's data. The field
	 * state holding it is the waveform at rest — never a zero state. */
	if( fm_land( st, "guest-ram/rest", rest, FM_REGION_SIZE, gm->rest_address ) != 0 )
	{
		free( rest );
		fm_guestmem_free( gm );
		return NULL;
	}
	free( rest );
	for( i = 0; i < gm->nregions; i++ ) strcpy( gm->dir[i], gm->rest_address );
	gm->last_sync_coherence = 1.0;
	return gm;
}

void fm_guestmem_free( fm_guestmem * gm )
{
	int i;
	if( !gm ) return;
	for( i = 0; i < FM_CACHE_REGIONS; i++ ) free( gm->cache[i].bytes );
	free( gm->dir );
	free( gm );
}

static fm_cache_entry * fm_cache_get( fm_guestmem * gm, int region, int for_write )
{
	int i, slot = -1;
	unsigned long oldest = 0;
	gm->tick++;
	for( i = 0; i < FM_CACHE_REGIONS; i++ )
	{
		if( gm->cache[i].bytes && gm->cache[i].region == region )
		{
			gm->cache[i].last_used = gm->tick;
			gm->cache_hits++;
			return &gm->cache[i];
		}
		if( !gm->cache[i].bytes ) { slot = i; break; }
		if( slot < 0 || gm->cache[i].last_used < oldest ) { oldest = gm->cache[i].last_used; slot = i; }
	}
	{
		fm_cache_entry * ce = &gm->cache[slot];
		uint8_t * payload = NULL;
		size_t plen = 0;
		if( ce->bytes && ce->dirty )
		{
			/* evicting a dirty region: re-land it first */
			char addr[65];
			char name[64];
			snprintf( name, sizeof( name ), "guest-ram/region-%d", ce->region );
			if( fm_land( gm->store, name, ce->bytes, FM_REGION_SIZE, addr ) == 0 )
				strcpy( gm->dir[ce->region], addr );
		}
		free( ce->bytes );
		ce->bytes = NULL;
		if( fm_resolve( gm->store, gm->dir[region], &payload, &plen ) != 0 || plen != FM_REGION_SIZE )
		{
			free( payload );
			return NULL;
		}
		gm->resolves++;
		ce->bytes = payload;
		ce->region = region;
		ce->dirty = 0;
		ce->last_used = gm->tick;
		(void)for_write;
		return ce;
	}
}

static int fm_guestmem_access( fm_guestmem * gm, uint32_t ofs, uint8_t * data, size_t len, int is_write )
{
	while( len )
	{
		int region = (int)( ofs / FM_REGION_SIZE );
		size_t within = ofs % FM_REGION_SIZE;
		size_t take = FM_REGION_SIZE - within;
		fm_cache_entry * ce;
		if( take > len ) take = len;
		if( region < 0 || region >= gm->nregions ) return -1;
		ce = fm_cache_get( gm, region, is_write );
		if( !ce ) return -1;
		if( is_write )
		{
			memcpy( ce->bytes + within, data, take );
			ce->dirty = 1;
		}
		else memcpy( data, ce->bytes + within, take );
		data += take;
		ofs += (uint32_t)take;
		len -= take;
	}
	return 0;
}

int fm_guestmem_read( fm_guestmem * gm, uint32_t ofs, uint8_t * out, size_t len )
{
	return fm_guestmem_access( gm, ofs, out, len, 0 );
}

int fm_guestmem_write( fm_guestmem * gm, uint32_t ofs, const uint8_t * data, size_t len )
{
	return fm_guestmem_access( gm, ofs, (uint8_t *)data, len, 1 );
}

int fm_guestmem_load_image( fm_guestmem * gm, const uint8_t * data, size_t len )
{
	return fm_guestmem_write( gm, 0, data, len ) == 0 ? fm_guestmem_sync( gm ) >= 0.0 ? 0 : -1 : -1;
}

double fm_guestmem_sync( fm_guestmem * gm )
{
	int i, landed = 0;
	double sum = 0.0;
	for( i = 0; i < FM_CACHE_REGIONS; i++ )
	{
		fm_cache_entry * ce = &gm->cache[i];
		if( ce->bytes && ce->dirty )
		{
			char addr[65];
			char name[64];
			snprintf( name, sizeof( name ), "guest-ram/region-%d", ce->region );
			if( fm_land( gm->store, name, ce->bytes, FM_REGION_SIZE, addr ) != 0 ) return -1.0;
			strcpy( gm->dir[ce->region], addr );
			ce->dirty = 0;
			sum += fm_coherence( gm->store, addr );
			landed++;
		}
	}
	gm->last_sync_coherence = landed ? sum / landed : 1.0;
	fm_store_flush( gm->store );
	return gm->last_sync_coherence;
}

const char * fm_guestmem_region_address( fm_guestmem * gm, int region )
{
	if( region < 0 || region >= gm->nregions ) return NULL;
	return gm->dir[region];
}

void fm_guestmem_dir_copy( fm_guestmem * gm, char (**out)[65] )
{
	char (*copy)[65] = (char (*)[65])malloc( sizeof( char[65] ) * (size_t)gm->nregions );
	memcpy( copy, gm->dir, sizeof( char[65] ) * (size_t)gm->nregions );
	*out = copy;
}

void fm_guestmem_dir_restore( fm_guestmem * gm, char (*dir)[65] )
{
	int i;
	memcpy( gm->dir, dir, sizeof( char[65] ) * (size_t)gm->nregions );
	/* cached resolutions may no longer match the directory: drop them */
	for( i = 0; i < FM_CACHE_REGIONS; i++ )
	{
		free( gm->cache[i].bytes );
		gm->cache[i].bytes = NULL;
		gm->cache[i].dirty = 0;
	}
}

/* ---------------- the core's memory bus (little-endian, byte-assembled) ---------------- */

uint32_t fm_load4( fm_guestmem * gm, uint32_t ofs )
{
	uint8_t b[4];
	fm_guestmem_read( gm, ofs, b, 4 );
	return (uint32_t)b[0] | ( (uint32_t)b[1] << 8 ) | ( (uint32_t)b[2] << 16 ) | ( (uint32_t)b[3] << 24 );
}

uint32_t fm_load2( fm_guestmem * gm, uint32_t ofs )
{
	uint8_t b[2];
	fm_guestmem_read( gm, ofs, b, 2 );
	return (uint32_t)b[0] | ( (uint32_t)b[1] << 8 );
}

uint32_t fm_load1( fm_guestmem * gm, uint32_t ofs )
{
	uint8_t b = 0;
	fm_guestmem_read( gm, ofs, &b, 1 );
	return b;
}

void fm_store4( fm_guestmem * gm, uint32_t ofs, uint32_t val )
{
	uint8_t b[4] = { (uint8_t)val, (uint8_t)( val >> 8 ), (uint8_t)( val >> 16 ), (uint8_t)( val >> 24 ) };
	fm_guestmem_write( gm, ofs, b, 4 );
}

void fm_store2( fm_guestmem * gm, uint32_t ofs, uint32_t val )
{
	uint8_t b[2] = { (uint8_t)val, (uint8_t)( val >> 8 ) };
	fm_guestmem_write( gm, ofs, b, 2 );
}

void fm_store1( fm_guestmem * gm, uint32_t ofs, uint32_t val )
{
	uint8_t b = (uint8_t)val;
	fm_guestmem_write( gm, ofs, &b, 1 );
}
