/* main.c — the field-vm frontend: upstream mini-rv32ima's command
 * line and behaviour, with the RAM image replaced by field memory.
 *
 *   field-vm -f <image> [-m ram] [-c count] [-k cmdline] [-b dtb]
 *            [-l] [-p] [-s] [-d] [-t divisor]
 *   field-vm agent            (JSON-lines protocol on stdin/stdout)
 *   field-vm memtool ...      (field store operations; see memtool.c)
 *   field-vm diagnose [--store DIR] [--image PATH] [--ram BYTES]
 *                             (the staged boot diagnosis as JSON;
 *                              see diagnose.h)
 *
 * Platform specifics arrive only through platform_shim.h. The
 * store directory is $FIELD_STORE_DIR or ./field-vm-store.
 */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "agent.h"
#include "field_memory.h"
#define MINIRV32WARN( ... ) /* keep upstream's GNU-form default from being defined */
#include "mini-rv32ima.h" /* declarations only (no IMPLEMENTATION here) */
#include "platform_shim.h"
#include "vm_session.h"

int memtool_main( int argc, char ** argv );
int diagnose_main( int argc, char ** argv );

static vm_session * g_front_sess;

static void front_uart_out( void * ctx, int byte )
{
	(void)ctx;
	putchar( byte );
	fflush( stdout );
}

static int front_kb_hit( void * ctx )
{
	(void)ctx;
	return plat_kb_hit();
}

static int front_kb_read( void * ctx )
{
	(void)ctx;
	return plat_kb_read();
}

static void front_text_out( void * ctx, const char * text )
{
	(void)ctx;
	fputs( text, stdout );
	fflush( stdout );
}

static void DumpState( vm_session * s )
{
	struct MiniRV32IMAState * core = s->core;
	uint32_t pc = core->pc;
	uint32_t pc_offset = pc - MINIRV32_RAM_IMAGE_OFFSET;
	uint32_t ir = 0;
	uint32_t * regs = core->regs;

	printf( "PC: %08x ", pc );
	if( pc_offset < s->ram_amt - 3 )
	{
		ir = fm_load4( s->mem, pc_offset );
		printf( "[0x%08x] ", ir );
	}
	else
		printf( "[xxxxxxxxxx] " );
	printf( "Z:%08x ra:%08x sp:%08x gp:%08x tp:%08x t0:%08x t1:%08x t2:%08x s0:%08x s1:%08x a0:%08x a1:%08x a2:%08x a3:%08x a4:%08x a5:%08x ",
		regs[0], regs[1], regs[2], regs[3], regs[4], regs[5], regs[6], regs[7],
		regs[8], regs[9], regs[10], regs[11], regs[12], regs[13], regs[14], regs[15] );
	printf( "a6:%08x a7:%08x s2:%08x s3:%08x s4:%08x s5:%08x s6:%08x s7:%08x s8:%08x s9:%08x s10:%08x s11:%08x t3:%08x t4:%08x t5:%08x t6:%08x\n",
		regs[16], regs[17], regs[18], regs[19], regs[20], regs[21], regs[22], regs[23],
		regs[24], regs[25], regs[26], regs[27], regs[28], regs[29], regs[30], regs[31] );
}

static void FrontCtrlC( int sig )
{
	(void)sig;
	if( g_front_sess ) DumpState( g_front_sess );
	exit( 0 );
}

static int64_t SimpleReadNumberInt( const char * number, int64_t defaultNumber )
{
	if( !number || !number[0] ) return defaultNumber;
	{
		int radix = 10;
		char * endptr;
		uint64_t ret;
		if( number[0] == '0' )
		{
			char nc = number[1];
			number += 2;
			if( nc == 0 ) return 0;
			else if( nc == 'x' ) radix = 16;
			else if( nc == 'b' ) radix = 2;
			else { number--; radix = 8; }
		}
		ret = strtoll( number, &endptr, radix );
		if( endptr == number ) return defaultNumber;
		return (int64_t)ret;
	}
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

static int frontend_main( int argc, char ** argv )
{
	uint32_t ram_amt = 64 * 1024 * 1024;
	int i;
	long long instct = -1;
	int show_help = 0;
	int time_divisor = 1;
	int fixed_update = 0;
	int do_sleep = 1;
	int single_step = 0;
	int fail_on_all_faults = 0;
	const char * image_file_name = 0;
	const char * dtb_file_name = 0;
	const char * kernel_command_line = 0;
	const char * store_dir;
	vm_io io;
	uint8_t * image = NULL;
	size_t image_len = 0;
	uint8_t * dtb = NULL;
	size_t dtb_len = 0;
	int dtb_mode = 0; /* 0 default, 1 file, 2 disable */

	for( i = 1; i < argc; i++ )
	{
		const char * param = argv[i];
		int param_continue = 0;
		do
		{
			if( param[0] == '-' || param_continue )
			{
				switch( param[1] )
				{
				case 'm': if( ++i < argc ) ram_amt = (uint32_t)SimpleReadNumberInt( argv[i], ram_amt ); break;
				case 'c': if( ++i < argc ) instct = SimpleReadNumberInt( argv[i], -1 ); break;
				case 'k': if( ++i < argc ) kernel_command_line = argv[i]; break;
				case 'f': image_file_name = ( ++i < argc ) ? argv[i] : 0; break;
				case 'b': dtb_file_name = ( ++i < argc ) ? argv[i] : 0; break;
				case 'l': param_continue = 1; fixed_update = 1; break;
				case 'p': param_continue = 1; do_sleep = 0; break;
				case 's': param_continue = 1; single_step = 1; break;
				case 'd': param_continue = 1; fail_on_all_faults = 1; break;
				case 't': if( ++i < argc ) time_divisor = (int)SimpleReadNumberInt( argv[i], 1 ); break;
				default:
					if( param_continue ) param_continue = 0;
					else show_help = 1;
					break;
				}
			}
			else
			{
				show_help = 1;
				break;
			}
			param++;
		} while( param_continue );
	}
	if( show_help || image_file_name == 0 || time_divisor <= 0 )
	{
		fprintf( stderr, "./field-vm [parameters]\n\t-m [ram amount]\n\t-f [running image]\n\t-k [kernel command line]\n\t-b [dtb file, or 'disable']\n\t-c instruction count\n\t-s single step with full processor state\n\t-t time divion base\n\t-l lock time base to instruction count\n\t-p disable sleep when wfi\n\t-d fail out immediately on all faults\n" );
		return 1;
	}

	image = read_whole_file( image_file_name, &image_len );
	if( !image )
	{
		fprintf( stderr, "Error: \"%s\" not found\n", image_file_name );
		return -5;
	}
	if( (long long)image_len > (long long)ram_amt )
	{
		fprintf( stderr, "Error: Could not fit RAM image (%lu bytes) into %u\n", (unsigned long)image_len, ram_amt );
		return -6;
	}
	if( dtb_file_name )
	{
		if( strcmp( dtb_file_name, "disable" ) == 0 ) dtb_mode = 2;
		else
		{
			dtb = read_whole_file( dtb_file_name, &dtb_len );
			if( !dtb )
			{
				fprintf( stderr, "Error: \"%s\" not found\n", dtb_file_name );
				return -5;
			}
			dtb_mode = 1;
		}
	}

	store_dir = getenv( "FIELD_STORE_DIR" );
	if( !store_dir || !store_dir[0] ) store_dir = "./field-vm-store";
	plat_mkdir( store_dir );

	io.uart_out = front_uart_out;
	io.kb_hit = front_kb_hit;
	io.kb_read = front_kb_read;
	io.text_out = front_text_out;
	io.ctx = NULL;

	g_front_sess = vm_session_new( store_dir, ram_amt, &io );
	if( !g_front_sess )
	{
		fprintf( stderr, "Error: could not open field store at %s\n", store_dir );
		return -4;
	}
	g_front_sess->fail_on_all_faults = fail_on_all_faults;

	plat_terminal_raw_begin();
	atexit( plat_terminal_raw_end );
	signal( SIGINT, FrontCtrlC );

restart:
	if( vm_session_boot( g_front_sess, image, image_len,
		dtb_mode == 2 ? NULL : dtb, dtb_mode == 2 ? (size_t)-1 : dtb_len,
		kernel_command_line ) != 0 )
	{
		fprintf( stderr, "Error: boot failed\n" );
		return -7;
	}

	{
		uint64_t rt;
		uint64_t lastTime = fixed_update ? 0 : ( plat_time_us() / (uint64_t)time_divisor );
		int instrs_per_flip = single_step ? 1 : 1024;
		for( rt = 0; rt < (uint64_t)( instct + 1 ) || instct < 0; rt += (uint64_t)instrs_per_flip )
		{
			uint64_t ccount = vm_session_cycles( g_front_sess );
			uint32_t elapsedUs = 0;
			int ret;
			if( fixed_update )
				elapsedUs = (uint32_t)( ccount / (uint64_t)time_divisor - lastTime );
			else
				elapsedUs = (uint32_t)( plat_time_us() / (uint64_t)time_divisor - lastTime );
			lastTime += elapsedUs;

			if( single_step ) DumpState( g_front_sess );

			ret = vm_session_step( g_front_sess, elapsedUs, instrs_per_flip );
			switch( ret )
			{
			case 0: break;
			case 1:
				if( do_sleep ) plat_sleep_ms( 1 );
				vm_session_set_cycles( g_front_sess, vm_session_cycles( g_front_sess ) + (uint64_t)instrs_per_flip );
				break;
			case 3: instct = 0; break;
			case 0x7777: goto restart;
			case 0x5555:
				printf( "POWEROFF@0x%08x%08x\n", g_front_sess->core->cycleh, g_front_sess->core->cyclel );
				vm_session_free( g_front_sess );
				free( image );
				free( dtb );
				return 0;
			default: printf( "Unknown failure\n" ); break;
			}
		}
	}

	DumpState( g_front_sess );
	vm_session_free( g_front_sess );
	free( image );
	free( dtb );
	return 0;
}

int main( int argc, char ** argv )
{
	plat_binary_stdio(); /* FV-1: byte-exact protocol/transcripts on Windows */
	if( argc > 1 && strcmp( argv[1], "agent" ) == 0 ) return agent_main( argc, argv );
	if( argc > 1 && strcmp( argv[1], "memtool" ) == 0 ) return memtool_main( argc, argv );
	if( argc > 1 && strcmp( argv[1], "diagnose" ) == 0 ) return diagnose_main( argc, argv );
	return frontend_main( argc, argv );
}
