/* fieldvm_glue.c — the x86_64 core glue: blink, converted.
 *
 * Upstream blink lives in this directory line for line except two
 * enumerated hunks (fieldvm_hooks.h). This file is the conversion
 * surface, written for field-vm:
 *   - nonlinear memory (FLAG_nolinear): no linear host mapping of
 *     guest memory exists; every access goes through blink's
 *     page-table translation;
 *   - guest page chunks are carved from a process-lifetime arena
 *     by the fieldvm_big_alloc hook (the field store is the
 *     canonical residence — pages are landed there at every sync
 *     point by the session layer; the arena is the resolution
 *     cache's backing, the same family as the RISC-V core's D2).
 *     The arena lives for the whole process, never per machine:
 *     upstream blink's page allocator keeps a process-global
 *     free-list of recycled pages and a process-global host-page
 *     registry holding raw page pointers, and upstream's pages
 *     are host mmaps that are never unmapped in its one-machine-
 *     per-process life. A per-machine arena freed with its
 *     machine leaves both globals pointing into freed memory, and
 *     the NEXT machine's load then walks stale page tables (the
 *     double-boot crash found by the 2026-12-08 harness check:
 *     X2 booted, any later x86_64 boot died in LoadProgram).
 *     Pages freed at a machine's teardown are zeroed by blink's
 *     ClearPage and recycled through the free-list, so the
 *     shared arena's carve grows to the largest machine's
 *     footprint, not by the number of boots;
 *   - guest exit is a machine halt (trapexit), never a process
 *     exit: the daemon lives on;
 *   - guest syscalls are observed by the constitution dispatch
 *     hook (counted, and the count is the session's record);
 *   - guest stdio: blink's host-fd model means guest fds ARE the
 *     process's fds, so runs redirect 0/1/2 to the guest's
 *     /dev/null + capture pipe and restore them after.
 */
#include "blink/fieldvm_glue.h"

#include <fcntl.h>
#include <setjmp.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "blink/builtin.h"
#include "blink/bus.h"
#include "blink/fds.h"
#include "blink/flag.h"
#include "blink/loader.h"
#include "blink/machine.h"
#include "blink/map.h"
#include "blink/overlays.h"
#include "blink/syscall.h"
#include "blink/vfs.h"
#include "blink/fieldvm_hooks.h"

#define FV_ARENA_BYTES ( (size_t)256 * 1024 * 1024 )
#define FV_PAGE 4096

struct fv_machine {
	struct System * sys;
	struct Machine * m;
	int pipe_r, pipe_w, devnull;
	int saved[3];
	int redirected;
	int exit_code;
	int halt_code;
	int term_sig;
	unsigned long long syscalls;
};

static fv_machine * g_fv;

/* The arena: one per process, allocated on first use and never
 * freed (see the header comment: blink's allocator free-list and
 * host-page registry are process-global and hold raw pointers
 * into it, exactly as they hold pointers into upstream's
 * never-unmapped host mmaps). */
static uint8_t * g_arena;
static size_t g_arena_used;

/* The arena hook (memorymalloc.c): carve 64-page chunks from the
 * process arena. NULL on exhaustion is an allocation
 * failure — never a silent host-mmap fallback. */
static void * fv_big_alloc( void )
{
	void * p;
	if( !g_fv ) return NULL;
	if( !g_arena )
	{
		g_arena = (uint8_t *)calloc( 1, FV_ARENA_BYTES );
		if( !g_arena ) return NULL;
	}
	if( g_arena_used + 64 * FV_PAGE > FV_ARENA_BYTES ) return NULL;
	p = g_arena + g_arena_used;
	g_arena_used += 64 * FV_PAGE;
	return p;
}

static void fv_syscall_hook( unsigned long long nr )
{
	(void)nr;
	if( g_fv ) g_fv->syscalls++;
}

/* Upstream defines TerminateSignal in its two main() programs,
 * where it kills the process (the emulator IS the process there).
 * Here the emulator is a core inside the daemon: a guest signal
 * whose default action is termination halts the MACHINE and is
 * recorded — the daemon lives on, the same conversion as
 * trapexit. Declared by blink's signal headers; defined here. */
void TerminateSignal( struct Machine * m, int sig, int code )
{
	(void)code;
	if( g_fv && g_fv->m == m ) g_fv->term_sig = sig;
	HaltMachine( m, kMachineHalt );
}

int fv_machine_term_sig( fv_machine * fv ) { return fv->term_sig; }

fv_machine * fv_machine_new( void )
{
	fv_machine * fv = (fv_machine *)calloc( 1, sizeof( fv_machine ) );
	int pfd[2];
	if( !fv ) return NULL;
	fv->pipe_r = fv->pipe_w = fv->devnull = -1;
	if( pipe( pfd ) != 0 ) { free( fv ); return NULL; }
	fv->pipe_r = pfd[0];
	fv->pipe_w = pfd[1];
	fcntl( fv->pipe_r, F_SETFL, O_NONBLOCK );
	fcntl( fv->pipe_w, F_SETPIPE_SZ, 1024 * 1024 ); /* best effort */
	fv->devnull = open( "/dev/null", O_RDONLY );
	if( fv->devnull < 0 ) { fv_machine_free( fv ); return NULL; }

	g_fv = fv;
	fieldvm_big_alloc_hook = fv_big_alloc;
	fieldvm_syscall_hook = fv_syscall_hook;
	FLAG_nolinear = true; /* no linear mapping: page tables or nothing */
	{ static int map_ready = 0; if( !map_ready ) { InitMap(); InitBus(); WriteErrorInit(); SetOverlays( "", false ); map_ready = 1; } }

	fv->sys = NewSystem( XED_MACHINE_MODE_LONG );
	if( !fv->sys ) { fv_machine_free( fv ); return NULL; }
	fv->sys->trapexit = true; /* guest exit halts the machine, not the daemon */
	fv->m = NewMachine( fv->sys, NULL );
	if( !fv->m ) { fv_machine_free( fv ); return NULL; }

	/* Register guest fds 0/1/2. blink's Fd table keys on the host
	 * fd number, so registration happens with 0/1/2 temporarily
	 * redirected to the guest's own endpoints (flags are captured
	 * at registration); the run-time redirection in fv_run_begin
	 * is what the guest's reads and writes actually meet. */
	{
		int s0 = dup( 0 ), s1 = dup( 1 ), s2 = dup( 2 );
		dup2( fv->devnull, 0 );
		dup2( fv->pipe_w, 1 );
		dup2( fv->pipe_w, 2 );
		AddStdFd( &fv->sys->fds, 0 );
		AddStdFd( &fv->sys->fds, 1 );
		AddStdFd( &fv->sys->fds, 2 );
		if( s0 >= 0 ) { dup2( s0, 0 ); close( s0 ); }
		if( s1 >= 0 ) { dup2( s1, 1 ); close( s1 ); }
		if( s2 >= 0 ) { dup2( s2, 2 ); close( s2 ); }
	}
	return fv;
}

void fv_machine_free( fv_machine * fv )
{
	if( !fv ) return;
	if( fv->redirected ) fv_run_end( fv );
	if( fv->m ) FreeMachine( fv->m ); /* frees the System with the last machine */
	else if( fv->sys ) FreeSystem( fv->sys );
	if( fv->pipe_r >= 0 ) close( fv->pipe_r );
	if( fv->pipe_w >= 0 ) close( fv->pipe_w );
	if( fv->devnull >= 0 ) close( fv->devnull );
	/* the arena is process-lifetime (g_arena): deliberately not
	 * freed here — blink's global allocator state still points
	 * into it, and the next machine recycles its zeroed pages */
	if( g_fv == fv ) g_fv = NULL;
	free( fv );
}

int fv_machine_load( fv_machine * fv, const char * path )
{
	char * argv[2];
	char * envp[1];
	argv[0] = (char *)path;
	argv[1] = NULL;
	envp[0] = NULL;
	g_fv = fv;
	LoadProgram( fv->m, (char *)path, (char *)path, argv, envp, NULL );
	return 0;
}

void fv_run_begin( fv_machine * fv )
{
	if( fv->redirected ) return;
	fv->saved[0] = dup( 0 );
	fv->saved[1] = dup( 1 );
	fv->saved[2] = dup( 2 );
	dup2( fv->devnull, 0 );
	dup2( fv->pipe_w, 1 );
	dup2( fv->pipe_w, 2 );
	fv->redirected = 1;
	g_fv = fv;
}

void fv_run_end( fv_machine * fv )
{
	if( !fv->redirected ) return;
	if( fv->saved[0] >= 0 ) { dup2( fv->saved[0], 0 ); close( fv->saved[0] ); }
	if( fv->saved[1] >= 0 ) { dup2( fv->saved[1], 1 ); close( fv->saved[1] ); }
	if( fv->saved[2] >= 0 ) { dup2( fv->saved[2], 2 ); close( fv->saved[2] ); }
	fv->redirected = 0;
}

int fv_machine_step( fv_machine * fv )
{
	struct Machine * m = fv->m;
	int code;
	g_fv = fv;
	g_machine = m; /* blink's thread-local current machine: the exit
	 * path (KillOtherThreads) dereferences it */
	m->canhalt = true;
	code = sigsetjmp( m->onhalt, 1 );
	if( code != 0 )
	{
		if( code == kMachineExitTrap || fv->sys->exited )
		{
			fv->exit_code = fv->sys->exitcode;
			return 1;
		}
		fv->halt_code = code;
		return 2;
	}
	ExecuteInstruction( m );
	if( m->attention ) CheckForSignals( m );
	if( fv->sys->exited )
	{
		fv->exit_code = fv->sys->exitcode;
		return 1;
	}
	return 0;
}

int fv_machine_exit_code( fv_machine * fv ) { return fv->exit_code; }
int fv_machine_halt_code( fv_machine * fv ) { return fv->halt_code; }

int fv_machine_read_output( fv_machine * fv, uint8_t * out, size_t cap )
{
	ssize_t n = read( fv->pipe_r, out, cap );
	return n > 0 ? (int)n : 0;
}

uint64_t fv_machine_ip( fv_machine * fv ) { return fv->m->ip; }

uint64_t fv_machine_reg( fv_machine * fv, int idx )
{
	uint64_t v = 0;
	if( idx < 0 || idx > 15 ) return 0;
	memcpy( &v, fv->m->weg[idx], 8 );
	return v;
}

uint32_t fv_machine_flags( fv_machine * fv ) { return fv->m->flags; }

int fv_machine_copy_from( fv_machine * fv, uint64_t va, void * out, size_t n )
{
	return CopyFromUser( fv->m, out, (i64)va, (u64)n ) == 0 ? 0 : -1;
}

int fv_machine_copy_to( fv_machine * fv, uint64_t va, const void * in, size_t n )
{
	return CopyToUser( fv->m, (i64)va, (void *)in, (u64)n ) == 0 ? 0 : -1;
}

/* ---------------- page-table walk ---------------- */

typedef struct {
	fv_machine * fv;
	fv_page_fn cb;
	void * ctx;
	int huge;
	int pages;
	int failed;
} fv_walk;

static void fv_walk_level( fv_walk * w, u64 table_entry, int shift, uint64_t base, int is_cr3 )
{
	u8 * table = GetPageAddress( w->fv->sys, table_entry, is_cr3 != 0 );
	int i;
	if( !table ) { w->failed = 1; return; }
	for( i = 0; i < 512; i++ )
	{
		u64 e;
		uint64_t va = base | ( (uint64_t)i << shift );
		memcpy( &e, table + i * 8, 8 );
		if( !( e & PAGE_V ) ) continue;
		if( shift == 12 )
		{
			uint8_t page[FV_PAGE];
			if( fv_machine_copy_from( w->fv, va, page, FV_PAGE ) == 0 )
			{
				w->cb( w->ctx, va, page );
				w->pages++;
			}
		}
		else if( e & PAGE_PS )
		{
			w->huge++; /* 2 MiB / 1 GiB leaf: counted, not enumerated (named scope) */
		}
		else
		{
			fv_walk_level( w, e, shift - 9, va, 0 );
		}
	}
}

int fv_machine_walk_pages( fv_machine * fv, fv_page_fn cb, void * ctx, int * huge_pages )
{
	fv_walk w;
	memset( &w, 0, sizeof( w ) );
	w.fv = fv;
	w.cb = cb;
	w.ctx = ctx;
	fv_walk_level( &w, fv->sys->cr3, 39, 0, 1 );
	if( huge_pages ) *huge_pages = w.huge;
	return w.failed ? -1 : w.pages;
}

/* 1 when the leaf PTE for va is present and guest-writable,
 * 0 when present-but-read-only or absent, -1 on a broken walk.
 * CopyToUser memcpy's straight through LookupAddress, so a
 * write to a read-only page (RELRO, file-backed text) faults
 * the HOST instead of failing — callers must ask first. */
int fv_machine_page_writable( fv_machine * fv, uint64_t va )
{
	u64 table_entry = fv->sys->cr3;
	int shift = 39, is_cr3 = 1;
	for( ;; )
	{
		u8 * table = GetPageAddress( fv->sys, table_entry, is_cr3 != 0 );
		u64 e;
		if( !table ) return -1;
		memcpy( &e, table + ( ( va >> shift ) & 511 ) * 8, 8 );
		if( !( e & PAGE_V ) ) return 0;
		if( shift == 12 || ( e & PAGE_PS ) ) return ( e & PAGE_RW ) ? 1 : 0;
		table_entry = e;
		shift -= 9;
		is_cr3 = 0;
	}
}

uint64_t fv_machine_syscalls( fv_machine * fv ) { return fv->syscalls; }

/* drop the TLB and the decoded-instruction cache after an
 * out-of-band memory write (snapshot restore, agent write):
 * the same invalidation blink performs for mmap/mprotect */
void fv_machine_invalidate( fv_machine * fv )
{
	InvalidateSystem( fv->sys, true, true );
}

/* ---------------- CPU-state blob ---------------- */
/* layout: u64 ip | u32 flags | u32 fpu_len | u8 weg[128] |
 * u8 xmm[256] | u32 mxcsr | u64 fs_base | u64 gs_base |
 * u64 brk | u64 brkcur | struct MachineFpu raw (fpu_len bytes) */

int fv_machine_state_size( void )
{
	return (int)( 8 + 4 + 4 + 128 + 256 + 4 + 8 + 8 + 8 + 8 + sizeof( struct MachineFpu ) );
}

int fv_machine_save_state( fv_machine * fv, uint8_t * out, size_t cap )
{
	uint8_t * p = out;
	uint32_t v32;
	uint64_t v64;
	if( (int)cap < fv_machine_state_size() ) return -1;
	v64 = fv->m->ip; memcpy( p, &v64, 8 ); p += 8;
	v32 = fv->m->flags; memcpy( p, &v32, 4 ); p += 4;
	v32 = (uint32_t)sizeof( struct MachineFpu ); memcpy( p, &v32, 4 ); p += 4;
	memcpy( p, fv->m->weg, 128 ); p += 128;
	memcpy( p, fv->m->xmm, 256 ); p += 256;
	v32 = fv->m->mxcsr; memcpy( p, &v32, 4 ); p += 4;
	v64 = fv->m->fs.base; memcpy( p, &v64, 8 ); p += 8;
	v64 = fv->m->gs.base; memcpy( p, &v64, 8 ); p += 8;
	v64 = (uint64_t)fv->sys->brk; memcpy( p, &v64, 8 ); p += 8;
	v64 = (uint64_t)fv->sys->brkcur; memcpy( p, &v64, 8 ); p += 8;
	memcpy( p, &fv->m->fpu, sizeof( struct MachineFpu ) ); p += sizeof( struct MachineFpu );
	return (int)( p - out );
}

int fv_machine_restore_state( fv_machine * fv, const uint8_t * in, size_t n )
{
	const uint8_t * p = in;
	uint32_t v32;
	uint64_t v64;
	if( (int)n < fv_machine_state_size() ) return -1;
	memcpy( &v64, p, 8 ); p += 8; fv->m->ip = v64;
	memcpy( &v32, p, 4 ); p += 4; fv->m->flags = v32;
	memcpy( &v32, p, 4 ); p += 4;
	if( v32 != (uint32_t)sizeof( struct MachineFpu ) ) return -1;
	memcpy( fv->m->weg, p, 128 ); p += 128;
	memcpy( fv->m->xmm, p, 256 ); p += 256;
	memcpy( &v32, p, 4 ); p += 4; fv->m->mxcsr = v32;
	memcpy( &v64, p, 8 ); p += 8; fv->m->fs.base = v64;
	memcpy( &v64, p, 8 ); p += 8; fv->m->gs.base = v64;
	memcpy( &v64, p, 8 ); p += 8; fv->sys->brk = (i64)v64;
	memcpy( &v64, p, 8 ); p += 8; fv->sys->brkcur = (i64)v64;
	memcpy( &fv->m->fpu, p, sizeof( struct MachineFpu ) );
	return 0;
}
