/* fieldvm_glue.h — the C99-clean surface of the x86_64 core glue.
 *
 * The glue itself (fieldvm_glue.c, compiled with blink's own
 * flags) is the ONLY field-vm file that includes blink headers:
 * blink needs C11, the rest of the VM is C99. Everything blink —
 * the Machine, the System, the page tables — stays behind this
 * surface; the session layer sees opaque handles and plain values.
 *
 * This file and fieldvm_glue.c are field-vm conversion files, not
 * upstream blink (pristine copy in ../../pristine/blink/).
 */
#ifndef FIELDVM_GLUE_H
#define FIELDVM_GLUE_H

#include <stddef.h>
#include <stdint.h>

typedef struct fv_machine fv_machine;

/* Create a System + Machine in 64-bit long mode with nonlinear
 * (page-table) memory: every guest access funnels through blink's
 * page-table translation, and guest page chunks are carved from
 * the glue's arena by the fieldvm_big_alloc hook. Guest fds 0/1/2
 * are wired to /dev/null and a capture pipe (see fv_run_begin).
 * trapexit is set: a guest exit halts the machine, never the
 * daemon. Returns NULL on failure. */
fv_machine * fv_machine_new( void );
void fv_machine_free( fv_machine * fv );

/* Load an x86_64 ELF from a filesystem path (blink's loader needs
 * a path; the session resolves the field-landed image to a
 * staging file — the store stays the canonical residence). */
int fv_machine_load( fv_machine * fv, const char * path );

/* Guest stdio runs on the process's real fds 0/1/2 (blink's host
 * fd model), so a run redirects them to the guest's /dev/null +
 * capture pipe for its duration and restores them afterwards.
 * The agent protocol never writes responses mid-run, so the
 * redirection is invisible outside the run. */
void fv_run_begin( fv_machine * fv );
void fv_run_end( fv_machine * fv );

/* Execute exactly one guest instruction (the interpreter; the JIT
 * is disabled in this tree — see config.h). Returns 0 = executed,
 * 1 = guest exited (fv_machine_exit_code), 2 = halted otherwise
 * (fault; fv_machine_halt_code). */
int fv_machine_step( fv_machine * fv );
int fv_machine_exit_code( fv_machine * fv );
int fv_machine_halt_code( fv_machine * fv );
int fv_machine_term_sig( fv_machine * fv );

/* Drain the guest console capture pipe (nonblocking). Returns the
 * byte count read (0 = nothing waiting). */
int fv_machine_read_output( fv_machine * fv, uint8_t * out, size_t cap );

/* Architectural state accessors. Register index is the x86
 * encoding order: rax rcx rdx rbx rsp rbp rsi rdi r8..r15. */
uint64_t fv_machine_ip( fv_machine * fv );
uint64_t fv_machine_reg( fv_machine * fv, int idx );
uint32_t fv_machine_flags( fv_machine * fv );

/* Guest memory access through blink's own user-copy path (the
 * same translation syscalls use). 0 on success. */
int fv_machine_copy_from( fv_machine * fv, uint64_t va, void * out, size_t n );
int fv_machine_copy_to( fv_machine * fv, uint64_t va, const void * in, size_t n );

/* Enumerate committed 4 KiB leaf pages: the callback receives the
 * page's guest virtual address and its bytes (read through the
 * user-copy path). Huge pages (2 MiB / 1 GiB leaves) are counted
 * in *huge_pages and not enumerated — named scope. Returns the
 * number of enumerated pages, or -1 on a walk failure. */
typedef void ( *fv_page_fn )( void * ctx, uint64_t va, const uint8_t * page );
int fv_machine_walk_pages( fv_machine * fv, fv_page_fn cb, void * ctx, int * huge_pages );
int fv_machine_page_writable( fv_machine * fv, uint64_t va );
void fv_machine_invalidate( fv_machine * fv );

/* Syscalls dispatched since machine creation (the constitution
 * dispatch observation hook's count). */
uint64_t fv_machine_syscalls( fv_machine * fv );

/* CPU-state blob for snapshots: opaque layout owned by the glue
 * (instruction pointer, flags, register file, vector/FPU state,
 * fs/gs bases, brk state). Memory pages travel separately. */
int fv_machine_state_size( void );
int fv_machine_save_state( fv_machine * fv, uint8_t * out, size_t cap );
int fv_machine_restore_state( fv_machine * fv, const uint8_t * in, size_t n );

#endif
