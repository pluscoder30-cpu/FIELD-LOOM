/* shim_posix.c — POSIX implementation of platform_shim.h.
 * Adapted from upstream mini-rv32ima.c's POSIX branch (same calls,
 * same behaviour), isolated here by the conversion. */
#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE 1
#include "platform_shim.h"

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <termios.h>
#include <unistd.h>

int plat_mkdir( const char * path )
{
	return mkdir( path, 0777 ) == 0 || errno == EEXIST ? 0 : -1;
}

int plat_rmdir( const char * path )
{
	return rmdir( path ) == 0 ? 0 : -1;
}

uint64_t plat_time_us( void )
{
	struct timeval tv;
	gettimeofday( &tv, 0 );
	return tv.tv_usec + ( (uint64_t)tv.tv_sec ) * 1000000LL;
}

void plat_sleep_ms( int ms )
{
	usleep( (useconds_t)ms * 500 ); /* upstream MiniSleep: usleep(500) */
	(void)ms;
}

static int shim_eofd;

int plat_kb_hit( void )
{
	int byteswaiting;
	if( shim_eofd ) return -1;
	ioctl( 0, FIONREAD, &byteswaiting );
	if( !byteswaiting && write( fileno( stdin ), 0, 0 ) != 0 ) { shim_eofd = 1; return -1; }
	return !!byteswaiting;
}

int plat_kb_read( void )
{
	char rxchar = 0;
	int rread;
	if( shim_eofd ) return -1;
	rread = read( fileno( stdin ), &rxchar, 1 );
	if( rread > 0 ) return (unsigned char)rxchar;
	return -1;
}

void plat_binary_stdio( void )
{
	/* POSIX has no text mode: stdio is already byte-exact. */
}

void plat_terminal_raw_begin( void )
{
	struct termios term;
	tcgetattr( 0, &term );
	term.c_lflag &= ~( ICANON | ECHO );
	tcsetattr( 0, TCSANOW, &term );
}

void plat_terminal_raw_end( void )
{
	struct termios term;
	tcgetattr( 0, &term );
	term.c_lflag |= ICANON | ECHO;
	tcsetattr( 0, TCSANOW, &term );
}
