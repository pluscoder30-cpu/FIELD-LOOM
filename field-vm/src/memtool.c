/* memtool.c — field store operations from the C side, used by the
 * check battery to cross-verify the C adapter against the
 * byte-identical Python field layer (each reads the other's store).
 *
 *   field-vm memtool <store_dir> land <name> <hex>     -> address
 *   field-vm memtool <store_dir> resolve <address>     -> hex
 *   field-vm memtool <store_dir> verify <address>      -> true|false
 *   field-vm memtool <store_dir> coherence <address>   -> number
 *   field-vm memtool <store_dir> dispatch <address>    -> unit kind phase
 *   field-vm memtool <store_dir> phase <step>          -> number
 *   field-vm memtool <store_dir> gate <coherence> <step> -> Eq 2 E
 *   field-vm memtool <store_dir> entries               -> count bytes
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "field_memory.h"
#include "fjson.h"
#include "platform_shim.h"
#include "vm_session.h"

int memtool_main( int argc, char ** argv )
{
	const char * dir, * op;
	fm_store * st;
	if( argc < 4 )
	{
		fprintf( stderr, "usage: field-vm memtool <store_dir> <op> [args]\n" );
		return 2;
	}
	dir = argv[2];
	op = argv[3];
	plat_mkdir( dir );
	st = fm_store_open( dir );
	if( !st ) { fprintf( stderr, "could not open store\n" ); return 2; }

	if( strcmp( op, "land" ) == 0 && argc >= 6 )
	{
		uint8_t * buf = (uint8_t *)malloc( strlen( argv[5] ) / 2 + 1 );
		size_t len = 0;
		char address[65];
		if( !buf || fj_hex_decode( argv[5], buf, strlen( argv[5] ) / 2 + 1, &len ) == 0 ) return 2;
		if( fm_land( st, argv[4], buf, len, address ) != 0 ) return 2;
		fm_store_flush( st );
		printf( "%s\n", address );
		free( buf );
	}
	else if( strcmp( op, "resolve" ) == 0 && argc >= 5 )
	{
		size_t len = 0, i;
		uint8_t * payload = NULL;
		if( fm_resolve( st, argv[4], &payload, &len ) != 0 || !payload ) return 3;
		for( i = 0; i < len; i++ ) printf( "%02x", payload[i] );
		printf( "\n" );
		free( payload );
	}
	else if( strcmp( op, "verify" ) == 0 && argc >= 5 )
	{
		printf( "%s\n", fm_verify_address( st, argv[4] ) ? "true" : "false" );
	}
	else if( strcmp( op, "coherence" ) == 0 && argc >= 5 )
	{
		printf( "%.17g\n", fm_coherence( st, argv[4] ) );
	}
	else if( strcmp( op, "dispatch" ) == 0 && argc >= 5 )
	{
		int unit, kind;
		double phase;
		fm_dispatch_unit( argv[4], &unit, &kind, &phase );
		printf( "%d %d %.17g\n", unit, kind, phase );
	}
	else if( strcmp( op, "phase" ) == 0 && argc >= 5 )
	{
		printf( "%.17g\n", fm_phase_at( strtoll( argv[4], NULL, 10 ) ) );
	}
	else if( strcmp( op, "gate" ) == 0 && argc >= 6 )
	{
		printf( "%.17g\n", vm_eq2_emergence( strtod( argv[4], NULL ), strtoll( argv[5], NULL, 10 ) ) );
	}
	else if( strcmp( op, "entries" ) == 0 )
	{
		printf( "%lu %llu\n", (unsigned long)st->count, (unsigned long long)st->payload_end );
	}
	else
	{
		fprintf( stderr, "unknown memtool op\n" );
		fm_store_close( st );
		return 2;
	}
	fm_store_close( st );
	return 0;
}
