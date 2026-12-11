/* shim_windows.c — Windows implementation of platform_shim.h.
 * Adapted from upstream mini-rv32ima.c's own _WIN32 branch (the
 * arrow-key translation, QueryPerformanceCounter clock and Sleep
 * are upstream's), isolated here by the conversion.
 *
 * NOT compiled or run on the machine that produced this build
 * (Linux) — it is Windows-ready by construction: it uses only
 * windows.h / conio.h facilities upstream itself used, behind the
 * same shim interface the POSIX file implements. The README's
 * Windows build commands select this file instead of shim_posix.c.
 */
#include "platform_shim.h"

#include <conio.h>
#include <windows.h>

#if defined( _WIN32 )
#include <fcntl.h>
#include <io.h>
#include <stdio.h>
#endif

void plat_binary_stdio( void )
{
#if defined( _WIN32 )
	/* FV-1: byte-exact output. Windows text mode doubles every LF
	 * into CRLF, which would corrupt the agent protocol's JSON
	 * lines and every byte-compared guest transcript. */
	_setmode( _fileno( stdout ), _O_BINARY );
	_setmode( _fileno( stderr ), _O_BINARY );
#endif
}

uint64_t plat_time_us( void )
{
	static LARGE_INTEGER lpf;
	LARGE_INTEGER li;
	if( !lpf.QuadPart ) QueryPerformanceFrequency( &lpf );
	QueryPerformanceCounter( &li );
	return ( (uint64_t)li.QuadPart * 1000000LL ) / (uint64_t)lpf.QuadPart;
}

void plat_sleep_ms( int ms )
{
	Sleep( ms > 0 ? (DWORD)ms : 1 );
}

int plat_kb_hit( void )
{
	return _kbhit();
}

int plat_kb_read( void )
{
	/* Upstream's translation of Windows arrow keys to VT100. */
	static int is_escape_sequence = 0;
	int r;
	if( is_escape_sequence == 1 )
	{
		is_escape_sequence++;
		return '[';
	}
	r = _getch();
	if( is_escape_sequence )
	{
		is_escape_sequence = 0;
		switch( r )
		{
		case 'H': return 'A'; /* Up */
		case 'P': return 'B'; /* Down */
		case 'K': return 'D'; /* Left */
		case 'M': return 'C'; /* Right */
		case 'G': return 'H'; /* Home */
		case 'O': return 'F'; /* End */
		default: return r;
		}
	}
	switch( r )
	{
	case 13: return 10; /* cr->lf */
	case 224: is_escape_sequence = 1; return 27; /* Escape: arrow keys follow */
	default: return r;
	}
}

int plat_mkdir( const char * path )
{
	return CreateDirectoryA( path, NULL ) || GetLastError() == ERROR_ALREADY_EXISTS ? 0 : -1;
}

int plat_rmdir( const char * path )
{
	return RemoveDirectoryA( path ) ? 0 : -1;
}

void plat_terminal_raw_begin( void )
{
	system( "" ); /* Poorly documented tick: enable VT100 Windows mode (upstream). */
}

void plat_terminal_raw_end( void )
{
	/* Nothing to restore: conio reads are uncooked by nature. */
}
