/* fieldvm_sys.h — FIELD VM conversion glue for the Bochs system
 * core.
 *
 * Two surfaces live here, both implemented in
 * instrument/fieldvm/instrument.cc:
 *
 * (1) The constitution-dispatch recording. BX_MEM_C::
 * readPhysicalPage / writePhysicalPage call
 * fieldvm_sys_mem_touch for every access that reaches them;
 * handler-dispatched accesses are reported with is_mmio=1. The
 * instrumentation hooks (bx_instr_phy_access / bx_instr_inp /
 * bx_instr_outp) feed the same counters from the CPU/device
 * side.
 *
 * (2) The field residence of guest RAM (the silicon strip,
 * completed 2026-12-10 — reports/x86_64-system-core-build.md
 * §10). There is no flat RAM vector in this core: the memory
 * stub's blocks are individually resolved buffers over the
 * field store, bounded by a working-set cap, and the stub
 * holds addressing (this glue's per-page directory) for the
 * rest. A block is filled from the store when it is allocated,
 * its changed pages are landed back when it is evicted, and
 * every resident block's changed pages are landed at the sync
 * point. The store directory is resolved from the environment:
 * FIELDVM_SYS_STORE (the session passes its own store dir),
 * else $FIELDVM_SYS_DUMP.store beside the sync-point dump,
 * else ./field-vm-store (the front end's default). The child's
 * per-process page directory starts at rest — a run is a cold
 * boot, as it was under Stage A — and is populated by the
 * child's own landings; the session's cumulative directory is
 * adopted from the same registry at the sync point.
 *
 * At the sync point the session stops the child with SIGTERM;
 * the handler installed by bx_instr_init_env sweeps the guest
 * address space through the core's own accessor, landing every
 * non-rest page (and the VGA text region) into the store, and
 * writes the manifest — a first line
 * "field_store 1", one "page <n>" line per non-rest page, and
 * the counters — to $FIELDVM_SYS_DUMP.txt, which the session
 * ingests (adopting the landed addresses from the registry) —
 * see field-vm/src/syscore/sys_session.c.
 */
#ifndef FIELDVM_SYS_H
#define FIELDVM_SYS_H

#include "config.h"

extern unsigned long long fieldvm_phy_reads;
extern unsigned long long fieldvm_phy_writes;
extern unsigned long long fieldvm_handler_mmio;
extern unsigned long long fieldvm_port_inp;
extern unsigned long long fieldvm_port_outp;

/* rw: 0 = read, 1 = write. is_mmio: the access was dispatched to
 * a registered memory handler (a device), not plain RAM.
 * Counting rule (no double count): CPU accesses are counted by
 * the bx_instr_phy_access hook; the page-function touch counts
 * only non-CPU (device/DMA, cpu == NULL) accesses, plus every
 * handler dispatch as an MMIO transaction. */
void fieldvm_sys_mem_touch(unsigned long long addr, unsigned len, int rw, int is_mmio, int from_cpu);

/* ---- the field residence (surface 2) ---- */

/* 1 when the field store is engaged for guest RAM. */
int fieldvm_sys_field_mode(void);

/* Open the field store and start the child's page directory at
 * rest. Called by the memory stub's init_memory. Returns 1 on
 * success; on failure the stub panics — the converted core does
 * not run guest RAM without its store. */
int fieldvm_sys_mem_open(unsigned long long ram_bytes);

/* Flush the registry and close the store. The caller lands
 * first (the stub's fieldvm_land_resident at the sync point
 * and at cleanup). */
void fieldvm_sys_mem_close(void);

/* Fill a freshly allocated block buffer from the store: each
 * 4 KiB page the child's directory holds is resolved into
 * place; pages it does not hold are the resting waveform
 * (zero bytes). */
void fieldvm_sys_block_fill(unsigned int block, unsigned char *buf, unsigned int block_size);

/* Land one evicted block's changed pages before its buffer is
 * freed (per-page, content-compared against the directory, as
 * the session's landing always was). */
void fieldvm_sys_block_land(unsigned int block, const unsigned char *buf, unsigned int block_size);

/* Land one 4 KiB guest page if its content differs from the
 * current payload for it — this run's landing, or the store's
 * latest from before this process opened it (the seed the
 * landing dedup consults; block fills never consult the seed,
 * so a boot's initial RAM stays the resting state). An
 * all-zero page is the resting waveform and is never landed.
 * Records the page in the run's manifest set either way when
 * it is non-rest. Returns 1 when the page is non-rest
 * (manifest-listed). */
int fieldvm_sys_page_land(unsigned int page, const unsigned char *bytes);

/* Write the run's manifest page lines ("page <n>", ascending)
 * to txt. The caller writes the header and counter lines. */
void fieldvm_sys_write_manifest(void *txt_file);

#endif
