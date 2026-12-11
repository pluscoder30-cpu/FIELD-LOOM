/////////////////////////////////////////////////////////////////////////
// $Id$
/////////////////////////////////////////////////////////////////////////
//
//   Copyright (c) 2006-2026 Stanislav Shwartsman
//          Written by Stanislav Shwartsman [sshwarts at sourceforge net]
//
//  This library is free software; you can redistribute it and/or
//  modify it under the terms of the GNU Lesser General Public
//  License as published by the Free Software Foundation; either
//  version 2 of the License, or (at your option) any later version.
//
//  This library is distributed in the hope that it will be useful,
//  but WITHOUT ANY WARRANTY; without even the implied warranty of
//  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
//  Lesser General Public License for more details.
//
//  You should have received a copy of the GNU Lesser General Public
//  License along with this library; if not, write to the Free Software
//  Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301 USA


#include "bochs.h"

#if BX_INSTRUMENTATION

class bxInstruction_c;


/* ===== FIELD VM conversion (added) =====
 * Constitution-dispatch recording + the field residence of
 * guest RAM + the sync-point dump. See memory/fieldvm_sys.h.
 * Upstream stub bodies above/below are unchanged except the
 * hooks named here. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>
#include <stdint.h>
#include <signal.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/types.h>
#include "memory/memory-bochs.h"

extern "C" {
#include "../../../field_memory.h"
}

unsigned long long fieldvm_phy_reads = 0;
unsigned long long fieldvm_phy_writes = 0;
unsigned long long fieldvm_handler_mmio = 0;
unsigned long long fieldvm_port_inp = 0;
unsigned long long fieldvm_port_outp = 0;

void fieldvm_sys_mem_touch(unsigned long long addr, unsigned len, int rw, int is_mmio, int from_cpu)
{
  (void)addr; (void)len;
  if (!from_cpu) { if (rw) fieldvm_phy_writes++; else fieldvm_phy_reads++; }
  if (is_mmio) fieldvm_handler_mmio++;
}

/* ---- the field residence ----
 * The store handle is this process's own (the session holds
 * another handle on the same store and reloads it at the sync
 * point — fm_store_reload). Registry writes are deferred here;
 * payloads append immediately, and the registry is flushed at
 * the sync point and at close, which are the only moments the
 * session reads it. */

static fm_store *fv_store = NULL;
static int fv_field_mode = 0;

/* The child's page directory: addressing only — one field
 * address per page this process has landed. It starts empty
 * (every page at rest) on every process: a run is a cold
 * boot, and block fills consult only this directory, so a
 * boot's initial RAM is the resting state exactly as it was
 * under Stage A. The store holds the bytes. */
struct fv_page_ref { unsigned int page; char address[65]; };
static fv_page_ref *fv_dir = NULL;
static size_t fv_ndir = 0, fv_capdir = 0;

/* The seed directory: the latest address per sys/page/* name
 * already in the store when this process opened it. Consulted
 * ONLY when landing (the content dedup the session's landing
 * always did — an unchanged page is not re-landed), never
 * when filling a block. */
static fv_page_ref *fv_seed = NULL;
static size_t fv_nseed = 0, fv_capseed = 0;

/* The run's manifest set: every non-rest page landed or
 * confirmed this run, at eviction or at the sync scan. */
static unsigned int *fv_run_pages = NULL;
static size_t fv_nrun = 0, fv_caprun = 0;

int fieldvm_sys_field_mode(void)
{
  return fv_field_mode;
}

int fieldvm_sys_mem_open(unsigned long long ram_bytes)
{
  char dirbuf[1200];
  const char *dir;
  char derived[1200];
  (void)ram_bytes;
  if (fv_store) return 1;
  dir = getenv("FIELDVM_SYS_STORE");
  if (!dir || !dir[0]) {
    const char *dump = getenv("FIELDVM_SYS_DUMP");
    if (dump && dump[0]) {
      snprintf(derived, sizeof(derived), "%s.store", dump);
      dir = derived;
    } else {
      dir = "./field-vm-store";
    }
  }
  snprintf(dirbuf, sizeof(dirbuf), "%s", dir);
  mkdir(dirbuf, 0755);
  fv_store = fm_store_open(dirbuf);
  if (!fv_store) return 0;
  fm_store_set_deferred(fv_store, 1);
  /* seed the landing-dedup directory from the registry as
   * opened: latest landing per sys/page/* name */
  {
    size_t i;
    for (i = 0; i < fv_store->count; i++) {
      const fm_entry *e = &fv_store->entries[i];
      unsigned int page;
      if (strncmp(e->name, "sys/page/", 9) != 0) continue;
      if (sscanf(e->name + 9, "%x", &page) != 1) continue;
      {
        size_t j;
        fv_page_ref *slot = NULL;
        for (j = 0; j < fv_nseed; j++)
          if (fv_seed[j].page == page) { slot = &fv_seed[j]; break; }
        if (!slot) {
          if (fv_nseed == fv_capseed) {
            size_t nc = fv_capseed ? fv_capseed * 2 : 256;
            fv_page_ref *np = (fv_page_ref *)realloc(fv_seed, nc * sizeof(fv_page_ref));
            if (!np) break;
            fv_seed = np; fv_capseed = nc;
          }
          slot = &fv_seed[fv_nseed++];
          slot->page = page;
          slot->address[0] = 0;
        }
        /* entries are in landing order in the registry; the
         * last one seen for a name is its latest landing */
        snprintf(slot->address, sizeof(slot->address), "%s", e->address);
      }
    }
  }
  fv_field_mode = 1;
  return 1;
}

void fieldvm_sys_mem_close(void)
{
  if (fv_store) {
    fm_store_flush(fv_store);
    fm_store_close(fv_store);
    fv_store = NULL;
  }
  fv_field_mode = 0;
  free(fv_dir); fv_dir = NULL; fv_ndir = 0; fv_capdir = 0;
  free(fv_seed); fv_seed = NULL; fv_nseed = 0; fv_capseed = 0;
  free(fv_run_pages); fv_run_pages = NULL; fv_nrun = 0; fv_caprun = 0;
}

static fv_page_ref *fv_dir_find(unsigned int page)
{
  size_t i;
  for (i = 0; i < fv_ndir; i++)
    if (fv_dir[i].page == page) return &fv_dir[i];
  return NULL;
}

static void fv_dir_set(unsigned int page, const char *address)
{
  fv_page_ref *ref = fv_dir_find(page);
  if (!ref) {
    if (fv_ndir == fv_capdir) {
      size_t nc = fv_capdir ? fv_capdir * 2 : 256;
      fv_page_ref *np = (fv_page_ref *)realloc(fv_dir, nc * sizeof(fv_page_ref));
      if (!np) return;
      fv_dir = np; fv_capdir = nc;
    }
    ref = &fv_dir[fv_ndir++];
    ref->page = page;
  }
  snprintf(ref->address, sizeof(ref->address), "%s", address);
}

static void fv_run_add(unsigned int page)
{
  size_t i;
  for (i = 0; i < fv_nrun; i++)
    if (fv_run_pages[i] == page) return;
  if (fv_nrun == fv_caprun) {
    size_t nc = fv_caprun ? fv_caprun * 2 : 256;
    unsigned int *np = (unsigned int *)realloc(fv_run_pages, nc * sizeof(unsigned int));
    if (!np) return;
    fv_run_pages = np; fv_caprun = nc;
  }
  fv_run_pages[fv_nrun++] = page;
}

int fieldvm_sys_page_land(unsigned int page, const unsigned char *bytes)
{
  int i;
  bool rest = true;
  const char *current = NULL;
  fv_page_ref *ref;
  if (!fv_store) return 0;
  for (i = 0; i < 4096; i++) if (bytes[i]) { rest = false; break; }
  if (rest) return 0; /* the resting waveform: represented by absence */
  /* the page's current payload: this run's landing if it has
   * one, else the seed (the store's latest from before) */
  ref = fv_dir_find(page);
  if (ref) {
    current = ref->address;
  } else {
    size_t j;
    for (j = 0; j < fv_nseed; j++)
      if (fv_seed[j].page == page) { current = fv_seed[j].address; break; }
  }
  if (current) {
    unsigned char *cur = NULL;
    size_t cur_len = 0;
    if (fm_resolve(fv_store, current, &cur, &cur_len) == 0 && cur &&
        cur_len == 4096 && memcmp(cur, bytes, 4096) == 0) {
      free(cur);
      fv_dir_set(page, current); /* this run now holds the page at this address */
      fv_run_add(page);
      return 1;
    }
    free(cur);
  }
  {
    char name[96], address[65];
    snprintf(name, sizeof(name), "sys/page/%x", page);
    if (fm_land(fv_store, name, bytes, 4096, address) != 0) return 0;
    fv_dir_set(page, address);
  }
  fv_run_add(page);
  return 1;
}

void fieldvm_sys_block_land(unsigned int block, const unsigned char *buf, unsigned int block_size)
{
  unsigned int pages = block_size / 4096, i;
  for (i = 0; i < pages; i++)
    fieldvm_sys_page_land(block * pages + i, buf + i * 4096);
}

void fieldvm_sys_block_fill(unsigned int block, unsigned char *buf, unsigned int block_size)
{
  unsigned int pages = block_size / 4096, i;
  for (i = 0; i < pages; i++) {
    unsigned int page = block * pages + i;
    fv_page_ref *ref = fv_dir_find(page);
    bool filled = false;
    if (ref) {
      unsigned char *cur = NULL;
      size_t cur_len = 0;
      if (fm_resolve(fv_store, ref->address, &cur, &cur_len) == 0 && cur && cur_len == 4096) {
        memcpy(buf + i * 4096, cur, 4096);
        filled = true;
      }
      free(cur);
    }
    if (!filled) memset(buf + i * 4096, 0, 4096); /* at rest */
  }
}

static int fv_cmp_u32(const void *a, const void *b)
{
  unsigned int x = *(const unsigned int *)a, y = *(const unsigned int *)b;
  return (x > y) - (x < y);
}

void fieldvm_sys_write_manifest(void *txt_file)
{
  FILE *txt = (FILE *)txt_file;
  size_t i;
  if (fv_nrun) qsort(fv_run_pages, fv_nrun, sizeof(unsigned int), fv_cmp_u32);
  for (i = 0; i < fv_nrun; i++)
    fprintf(txt, "page %u\n", fv_run_pages[i]);
}

static void fieldvm_dump(int sig)
{
  (void)sig;
  const char *base = getenv("FIELDVM_SYS_DUMP");
  if (base && BX_MEM(0)) {
    char txtpath[1024], binpath[1024];
    snprintf(txtpath, sizeof(txtpath), "%s.txt", base);
    snprintf(binpath, sizeof(binpath), "%s.bin", base);
    FILE *txt = fopen(txtpath, "wb");
    if (txt) {
      unsigned long long mmio = fieldvm_handler_mmio;
      if (fieldvm_sys_field_mode()) {
        /* The field sync point: sweep the guest address space
         * through the core's own accessor (dbg_fetch_mem, the
         * same read the Stage A dump made of its vector) and
         * land every non-rest page into the store, then the
         * VGA text region; flush the registry and write the
         * manifest the session adopts from. No page bytes
         * travel in the dump any more — they are already home.
         * The sweep, not the resident set, is the coverage:
         * pages the core serves from anywhere (a block evicted
         * earlier and already landed, the shadow areas) are
         * confirmed or landed by the same content-compared
         * landing, exactly as the session's landing always
         * treated the Stage A dump's pages. */
        Bit8u page[4096];
        Bit64u ram = BX_MEM(0)->get_memory_len();
        fprintf(txt, "field_store 1\n");
        for (Bit64u addr = 0; addr < ram; addr += 4096) {
          if (!BX_MEM(0)->dbg_fetch_mem(NULL, (bx_phy_address)addr, 4096, page)) continue;
          fieldvm_sys_page_land((unsigned int)(addr / 4096), page);
        }
        for (Bit64u addr = 0xa0000; addr < 0xc0000; addr += 4096) {
          if (!BX_MEM(0)->dbg_fetch_mem(NULL, (bx_phy_address)addr, 4096, page)) continue;
          if (fieldvm_sys_page_land((unsigned int)(addr / 4096), page)) mmio++;
        }
        fieldvm_sys_write_manifest(txt);
        fprintf(txt, "phy_reads %llu\n", fieldvm_phy_reads);
        fprintf(txt, "phy_writes %llu\n", fieldvm_phy_writes);
        fprintf(txt, "port_inp %llu\n", fieldvm_port_inp);
        fprintf(txt, "port_outp %llu\n", fieldvm_port_outp);
        fprintf(txt, "mmio %llu\n", mmio);
        fclose(txt);
        fieldvm_sys_mem_close(); /* flush: the registry is complete before the session reads it */
      } else {
        /* No store engaged (the memory stub panics before a
         * run can reach this handler without one; this is the
         * Stage A dump shape, kept so the handler stays total). */
        FILE *bin = fopen(binpath, "wb");
        if (bin) {
          Bit64u ram = BX_MEM(0)->get_memory_len();
          Bit8u page[4096];
          for (Bit64u addr = 0; addr < ram; addr += 4096) {
            if (!BX_MEM(0)->dbg_fetch_mem(NULL, (bx_phy_address)addr, 4096, page)) continue;
            bool rest = true;
            for (int i = 0; i < 4096; i++) if (page[i]) { rest = false; break; }
            if (rest) continue; /* the resting waveform: not landed per page */
            fprintf(txt, "page %llu\n", (unsigned long long)(addr / 4096));
            fwrite(page, 1, 4096, bin);
          }
          /* VGA text region 0xA0000-0xBFFFF is device memory, not RAM:
           * try it through the same accessor and land what answers. */
          for (Bit64u addr = 0xa0000; addr < 0xc0000; addr += 4096) {
            if (!BX_MEM(0)->dbg_fetch_mem(NULL, (bx_phy_address)addr, 4096, page)) continue;
            bool rest = true;
            for (int i = 0; i < 4096; i++) if (page[i]) { rest = false; break; }
            if (rest) continue;
            fprintf(txt, "page %llu\n", (unsigned long long)(addr / 4096));
            fwrite(page, 1, 4096, bin);
            mmio++;
          }
          fprintf(txt, "phy_reads %llu\n", fieldvm_phy_reads);
          fprintf(txt, "phy_writes %llu\n", fieldvm_phy_writes);
          fprintf(txt, "port_inp %llu\n", fieldvm_port_inp);
          fprintf(txt, "port_outp %llu\n", fieldvm_port_outp);
          fprintf(txt, "mmio %llu\n", mmio);
          fclose(bin);
        }
        fclose(txt);
      }
    }
  }
  _exit(0);
}

void bx_instr_init_env(void)
{
  /* the sync point: the session stops the child, the dump is
   * written, the process exits */
  signal(SIGTERM, fieldvm_dump);
  signal(SIGINT, fieldvm_dump);
}

void bx_instr_exit_env(void) {}

void bx_instr_initialize(unsigned cpu) {}
void bx_instr_exit(unsigned cpu) {}
void bx_instr_reset(unsigned cpu, unsigned type) {}
void bx_instr_hlt(unsigned cpu) {}
void bx_instr_mwait(unsigned cpu, bx_phy_address addr, unsigned len, Bit32u flags) {}

void bx_instr_debug_promt() {}
void bx_instr_debug_cmd(const char *cmd) {}

void bx_instr_near_branch_taken(unsigned cpu, unsigned what, bx_address branch_eip, bx_address new_eip) {}
void bx_instr_near_branch_not_taken(unsigned cpu, bx_address branch_eip) {}
void bx_instr_far_branch(unsigned cpu, unsigned what, Bit16u prev_cs, bx_address prev_eip, Bit16u new_cs, bx_address new_eip) {}
void bx_instr_opcode(unsigned cpu, bxInstruction_c *i, const Bit8u *opcode, unsigned len, bool is32, bool is64) {}

void bx_instr_interrupt(unsigned cpu, unsigned vector) {}
void bx_instr_exception(unsigned cpu, unsigned vector, unsigned error_code) {}
void bx_instr_hwinterrupt(unsigned cpu, unsigned vector, Bit16u cs, bx_address eip) {}

void bx_instr_tlb_cntrl(unsigned cpu, unsigned what, bx_phy_address new_cr3) {}
void bx_instr_clflush(unsigned cpu, bx_address laddr, bx_phy_address paddr) {}
void bx_instr_cache_cntrl(unsigned cpu, unsigned what) {}
void bx_instr_prefetch_hint(unsigned cpu, unsigned what, unsigned seg, bx_address offset) {}

void bx_instr_before_execution(unsigned cpu, bxInstruction_c *i) {}
void bx_instr_after_execution(unsigned cpu, bxInstruction_c *i) {}
void bx_instr_repeat_iteration(unsigned cpu, bxInstruction_c *i) {}

void bx_instr_inp(Bit16u addr, unsigned len) { (void)addr; (void)len; fieldvm_port_inp++; }
void bx_instr_inp2(Bit16u addr, unsigned len, unsigned val) { (void)addr; (void)len; (void)val; fieldvm_port_inp++; }
void bx_instr_outp(Bit16u addr, unsigned len, unsigned val) { (void)addr; (void)len; (void)val; fieldvm_port_outp++; }

void bx_instr_lin_access(unsigned cpu, bx_address lin, bx_address phy, unsigned len, unsigned memtype, unsigned rw) {}
void bx_instr_phy_access(unsigned cpu, bx_address phy, unsigned len, unsigned memtype, unsigned rw) { (void)cpu; (void)phy; (void)len; (void)memtype; if (rw == 1) fieldvm_phy_writes++; else fieldvm_phy_reads++; }

void bx_instr_cpuid(unsigned cpu) {}

void bx_instr_wrmsr(unsigned cpu, unsigned addr, Bit64u value) {}

void bx_instr_vmexit(unsigned cpu, Bit32u reason, Bit64u qualification) {}

#endif
