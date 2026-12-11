/* platform_shim.h — the converted build's ONLY platform surface.
 *
 * Everything platform-specific in the VM (wall clock, sleep,
 * keyboard, terminal raw mode) sits behind these functions,
 * with one implementation
 * per platform:
 *   shim_posix.c   — Linux/macOS (termios, ioctl, gettimeofday)
 *   shim_windows.c — Windows (conio, QueryPerformanceCounter, Sleep)
 * The core, the field memory, the frontend logic and the agent
 * protocol use no platform calls at all; the agent protocol path
 * uses plain stdin/stdout only, identically on every platform.
 *
 * Upstream mini-rv32ima.c carried the same split inline (a _WIN32
 * branch and a POSIX branch in the middle of the frontend); the
 * conversion names it and isolates it, per the platform requirement.
 * The Windows implementation adapts upstream's own Windows branch.
 */
#ifndef FIELDVM_PLATFORM_SHIM_H
#define FIELDVM_PLATFORM_SHIM_H

#include <stdint.h>

/* Put stdout/stderr into binary mode. The agent protocol and the
 * guest transcripts are byte-exact: Windows text mode would turn
 * every LF into CRLF on the way out and corrupt both. A no-op on
 * POSIX (no text mode exists there). Called once at startup. */
void plat_binary_stdio( void );

/* Microseconds since an unspecified epoch (monotonic enough for
 * the emulator's elapsed-time accounting). */
uint64_t plat_time_us( void );

/* Sleep ~1 ms (the frontend's WFI idle path). */
void plat_sleep_ms( int ms );

/* Keyboard for the interactive frontend: 1 if a byte is waiting,
 * 0 if not, -1 on end-of-input. plat_kb_read returns the byte or -1. */
int plat_kb_hit( void );
int plat_kb_read( void );

/* Terminal raw mode for interactive use (agent mode never calls
 * these: its stdin is a pipe and stays untouched). */
void plat_terminal_raw_begin( void );
void plat_terminal_raw_end( void );

/* Create a directory (the field store's home). 0 on success or if
 * it already exists. */
int plat_mkdir( const char * path );

/* Remove an (empty) directory — the boot diagnosis cleans up its
 * probe store with this. 0 on success. */
int plat_rmdir( const char * path );

#endif
