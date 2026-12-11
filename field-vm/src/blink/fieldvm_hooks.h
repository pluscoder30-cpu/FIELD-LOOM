/* fieldvm_hooks.h - the ONLY field-vm additions to the vendored blink tree.
 *
 * Two installable hooks; everything else in this directory is upstream
 * blink, line for line (pristine copy in ../../pristine/blink/).
 *
 * 1. fieldvm_big_alloc_hook: installed by the x86_64 session glue. When
 *    non-NULL, AllocateAnonymousPage() carves its 64-page chunks from this
 *    hook instead of a host anonymous mmap. The hook returns a 256 KiB,
 *    zeroed chunk owned by the glue's process-lifetime arena (never a
 *    per-session arena: blink's allocator free-list and host-page
 *    registry are process-global and hold raw pointers into the chunks,
 *    as they do into upstream's never-unmapped host mmaps), or NULL on
 *    exhaustion (allocation failure - never a silent host fallback).
 * 2. fieldvm_syscall_hook: called at the top of OpSyscall() with the
 *    guest syscall number, so the session can route the call through the
 *    VM's constitution dispatch record. Observation only: the hook cannot
 *    alter the syscall's behaviour.
 */
#ifndef FIELDVM_HOOKS_H
#define FIELDVM_HOOKS_H

extern void *(*fieldvm_big_alloc_hook)(void);
extern void (*fieldvm_syscall_hook)(unsigned long long nr);

#endif
