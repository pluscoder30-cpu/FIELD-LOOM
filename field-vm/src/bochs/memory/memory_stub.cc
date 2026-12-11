/////////////////////////////////////////////////////////////////////////
// $Id$
/////////////////////////////////////////////////////////////////////////
//
//  Copyright (C) 2023  The Bochs Project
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
//
/////////////////////////////////////////////////////////////////////////

#include "bochs.h"
#include "pc_system.h"
#include "param_names.h"
#include "cpu/cpu.h"
#include "cpu/icache.h"
#include "memory/memory-bochs.h"
#include "fieldvm_sys.h" /* FIELD VM conversion: the field residence */
#define LOG_THIS BX_MEM(0)->

// block size must be power of two
BX_CPP_INLINE bool is_power_of_2(Bit64u x)
{
    return (x & (x - 1)) == 0;
}

// alignment of memory vector, must be a power of 2
#define BX_MEM_VECTOR_ALIGN 4096

#if BX_LARGE_RAMFILE
Bit8u* const BX_MEMORY_STUB_C::swapped_out = ((Bit8u*)NULL - sizeof(Bit8u));
#endif

////////////////////////////////////////////////////////////////////////////////////////////////
// MEMORY_STUB class implements RAM vector only

BX_MEMORY_STUB_C::BX_MEMORY_STUB_C()
{
  put("memory", "MEM0");

  vector = NULL;
  actual_vector = NULL;
  blocks = NULL;
  rom    = NULL;
  bogus  = NULL;
  len    = 0;
  used_blocks = 0;
  allocated   = 0;

  /* FIELD VM conversion */
  fieldvm_mode = false;
  fieldvm_cap_blocks = 0;
  fieldvm_victim = 0;
  fieldvm_raw = NULL;

#if BX_LARGE_RAMFILE
  next_swapout_idx = 0;
  overflow_file = NULL;
#endif
}

BX_MEMORY_STUB_C::~BX_MEMORY_STUB_C()
{
#if BX_LARGE_RAMFILE
  if (overflow_file)
    fclose(BX_MEM_THIS overflow_file);
#endif

  cleanup_memory();
}

Bit64u BX_MEMORY_STUB_C::get_memory_len(void)
{
  return (BX_MEM_THIS len);
}

Bit32u BX_MEMORY_STUB_C::get_num_blocks()
{
  Bit32u num_blocks = BX_MEM_THIS len / BX_MEM_THIS block_size;
  if ((BX_MEM_THIS len % BX_MEM_THIS block_size) != 0)
    num_blocks++;

  return num_blocks;
}

Bit8u* BX_MEMORY_STUB_C::alloc_vector_aligned(Bit64u bytes, Bit64u alignment)
{
  Bit64u test_mask = alignment - 1;
  BX_MEM_THIS actual_vector = new Bit8u [bytes + test_mask];
  if (BX_MEM_THIS actual_vector == NULL) {
    BX_PANIC(("alloc_vector_aligned: unable to allocate host RAM !"));
    return 0;
  }
  // round address forward to nearest multiple of alignment.  Alignment
  // MUST BE a power of two for this to work.
  Bit64u masked = ((Bit64u)(BX_MEM_THIS actual_vector + test_mask)) & ~test_mask;
  Bit8u *vector = (Bit8u *) masked;
  // sanity check: no lost bits during pointer conversion
  assert(sizeof(masked) >= sizeof(vector));
  // sanity check: after realignment, everything fits in allocated space
  assert(vector+bytes <= BX_MEM_THIS actual_vector+bytes+test_mask);
  return vector;
}

void BX_MEMORY_STUB_C::init_memory(Bit64u guest, Bit64u host, Bit32u block_size)
{
  // accept only memory size which is multiply of 1M
  BX_ASSERT((host & 0xfffff) == 0);
  BX_ASSERT((guest & 0xfffff) == 0);

  if (! is_power_of_2(block_size)) {
    BX_PANIC(("Block size %d is not power of two !", block_size));
  }

  /* FIELD VM conversion: guest RAM is resident in the field
   * store (memory/fieldvm_sys.h). The flat RAM vector upstream
   * allocated here is gone — what is allocated below is the
   * ROM/bogus tail only; RAM blocks are resolved from the
   * store on first touch (allocate_block) into a bounded
   * working set, and their changed pages land back at
   * eviction and at the sync point. The store is engaged
   * first: the converted core does not run guest RAM without
   * it, and says so rather than falling back to a vector. */
  if (!fieldvm_sys_mem_open(guest)) {
    BX_PANIC(("init_memory: the field store could not be opened - the converted core does not run guest RAM without it"));
    return;
  }
  BX_MEM_THIS fieldvm_mode = true;

  if (BX_MEM_THIS blocks != NULL) {
    BX_INFO(("freeing existing memory blocks"));
    fieldvm_free_blocks();
  }
  if (BX_MEM_THIS actual_vector != NULL) {
    delete [] BX_MEM_THIS actual_vector;
    BX_MEM_THIS actual_vector = NULL;
    BX_MEM_THIS vector = NULL;
  }
  BX_MEM_THIS actual_vector = new Bit8u [BIOSROMSZ + EXROMSIZE + 4096 + BX_MEM_VECTOR_ALIGN];
  {
    Bit64u masked = ((Bit64u)(BX_MEM_THIS actual_vector + BX_MEM_VECTOR_ALIGN - 1)) & ~(Bit64u)(BX_MEM_VECTOR_ALIGN - 1);
    BX_MEM_THIS vector = (Bit8u *) masked;
  }
  BX_INFO(("field store engaged for guest RAM; ROM tail at %p, block_size = %dK",
        BX_MEM_THIS vector, block_size/1024));

  BX_MEM_THIS len = guest;
  BX_MEM_THIS allocated = host;
  BX_MEM_THIS rom   = BX_MEM_THIS vector;
  BX_MEM_THIS bogus = &BX_MEM_THIS vector[BIOSROMSZ + EXROMSIZE];
  memset(BX_MEM_THIS rom, 0xff, BIOSROMSZ + EXROMSIZE + 4096);

  BX_MEM_THIS block_size = block_size;
  // block must be large enough to fit num_blocks in 32-bit
  BX_ASSERT((BX_MEM_THIS len / BX_MEM_THIS block_size) <= 0xffffffff);

  Bit32u num_blocks = get_num_blocks();
  BX_INFO(("%.2fMB", (float)(BX_MEM_THIS len / (1024.0*1024.0))));
  BX_INFO(("mem block size = 0x%08x, blocks=%u", BX_MEM_THIS block_size, num_blocks));
  BX_MEM_THIS blocks = new Bit8u* [num_blocks];
  BX_MEM_THIS fieldvm_raw = new Bit8u* [num_blocks];
  for (unsigned idx = 0; idx < num_blocks; idx++) {
    BX_MEM_THIS blocks[idx] = NULL;
    BX_MEM_THIS fieldvm_raw[idx] = NULL;
  }
  BX_MEM_THIS used_blocks = 0;
  /* The bounded working set: 8 MiB of resolved payload in
   * flight at once — the same shape as the RISC-V core's
   * resolution cache (32 x 64 KiB there), here in blocks.
   * Everything beyond it rests in the store. */
  BX_MEM_THIS fieldvm_cap_blocks = (8u * 1024u * 1024u) / block_size;
  if (BX_MEM_THIS fieldvm_cap_blocks < 64) BX_MEM_THIS fieldvm_cap_blocks = 64;
  if (BX_MEM_THIS fieldvm_cap_blocks > num_blocks) BX_MEM_THIS fieldvm_cap_blocks = num_blocks;
  BX_MEM_THIS fieldvm_victim = 0;
}

void BX_MEMORY_STUB_C::fieldvm_free_blocks()
{
  if (BX_MEM_THIS blocks != NULL) {
    Bit32u num_blocks = get_num_blocks();
    for (Bit32u idx = 0; idx < num_blocks; idx++) {
      if (BX_MEM_THIS blocks[idx] != NULL) {
        delete [] BX_MEM_THIS fieldvm_raw[idx];
        BX_MEM_THIS blocks[idx] = NULL;
        BX_MEM_THIS fieldvm_raw[idx] = NULL;
      }
    }
    delete [] BX_MEM_THIS blocks;
    BX_MEM_THIS blocks = NULL;
    delete [] BX_MEM_THIS fieldvm_raw;
    BX_MEM_THIS fieldvm_raw = NULL;
  }
  BX_MEM_THIS used_blocks = 0;
}

void BX_MEMORY_STUB_C::fieldvm_land_resident()
{
  Bit32u num_blocks = get_num_blocks();
  for (Bit32u idx = 0; idx < num_blocks; idx++) {
    if (BX_MEM_THIS blocks[idx] != NULL)
      fieldvm_sys_block_land(idx, BX_MEM_THIS blocks[idx], BX_MEM_THIS block_size);
  }
}

Bit8u* BX_MEMORY_STUB_C::get_vector(bx_phy_address addr)
{
  Bit32u block = (Bit32u)(addr / BX_MEM_THIS block_size);
#if (BX_LARGE_RAMFILE)
  if (!BX_MEM_THIS blocks[block] || (BX_MEM_THIS blocks[block] == BX_MEM_THIS swapped_out))
#else
  if (!BX_MEM_THIS blocks[block])
#endif
    allocate_block(block);

  return BX_MEM_THIS blocks[block] + (Bit32u)(addr & (BX_MEM_THIS block_size-1));
}

#if BX_LARGE_RAMFILE
void BX_MEMORY_STUB_C::read_block(Bit32u block)
{
  const Bit64u block_address = Bit64u(block) * BX_MEM_THIS block_size;

  if (fseeko64(BX_MEM_THIS overflow_file, block_address, SEEK_SET))
    BX_PANIC(("FATAL ERROR: Could not seek to 0x" FMT_LL "x in memory overflow file!", block_address));

  // We could legitimately get an EOF condition if we are reading the last bit of memory.ram
  if ((fread(BX_MEM_THIS blocks[block], BX_MEM_THIS block_size, 1, BX_MEM_THIS overflow_file) != 1) &&
      (!feof(BX_MEM_THIS overflow_file)))
    BX_PANIC(("FATAL ERROR: Could not read from 0x" FMT_LL "x in memory overflow file!", block_address));
}
#endif

void BX_MEMORY_STUB_C::allocate_block(Bit32u block)
{
  /* FIELD VM conversion: a block is an individually resolved
   * buffer over the field store -- never a slice of a RAM
   * vector, and never swapped out to a host file (upstream's
   * overflow file is not used in this core). At the working
   * set's bound, the longest-waiting resident block no CPU
   * holds in a TLB buffer -- upstream's own swap-out safety
   * check -- is evicted: its changed pages land in the store
   * first, then its buffer is freed. If every resident block
   * is TLB-held, the set grows past its bound rather than
   * faulting the machine: the store, not host RAM, is the
   * residence either way, and eviction resumes at the next
   * allocation once the TLB pressure passes. */
  if (BX_MEM_THIS used_blocks >= BX_MEM_THIS fieldvm_cap_blocks) {
    Bit32u num_blocks = get_num_blocks();
    Bit32u scanned = 0;
    while (scanned < num_blocks) {
      Bit32u victim = BX_MEM_THIS fieldvm_victim;
      Bit8u *buffer;
      bool used_for_tlb = false;
      BX_MEM_THIS fieldvm_victim = (victim + 1) % num_blocks;
      scanned++;
      buffer = BX_MEM_THIS blocks[victim];
      if (!buffer || victim == block) continue;
      // Don't replace it if any CPU is using it as a TLB entry
      {
        const Bit8u* buffer_end = buffer + BX_MEM_THIS block_size;
        for (int i=0; i<BX_SMP_PROCESSORS && !used_for_tlb;i++)
          used_for_tlb = BX_CPU(i)->check_addr_in_tlb_buffers(buffer, buffer_end);
      }
      if (used_for_tlb) continue;
      fieldvm_sys_block_land(victim, buffer, BX_MEM_THIS block_size);
      delete [] BX_MEM_THIS fieldvm_raw[victim];
      BX_MEM_THIS blocks[victim] = NULL;
      BX_MEM_THIS fieldvm_raw[victim] = NULL;
      BX_MEM_THIS used_blocks--;
      BX_DEBUG(("allocate_block: block=0x%x, evicted 0x%x to the field store", block, victim));
      break;
    }
  }
  {
    Bit8u *raw = new Bit8u [BX_MEM_THIS block_size + BX_MEM_VECTOR_ALIGN];
    Bit64u masked = ((Bit64u)(raw + BX_MEM_VECTOR_ALIGN - 1)) & ~(Bit64u)(BX_MEM_VECTOR_ALIGN - 1);
    Bit8u *buffer = (Bit8u *) masked;
    fieldvm_sys_block_fill(block, buffer, BX_MEM_THIS block_size);
    BX_MEM_THIS fieldvm_raw[block] = raw;
    BX_MEM_THIS blocks[block] = buffer;
    BX_MEM_THIS used_blocks++;
  }
  BX_DEBUG(("allocate_block: block=0x%x used 0x%x of cap 0x%x", block, BX_MEM_THIS used_blocks, BX_MEM_THIS fieldvm_cap_blocks));
}

void BX_MEMORY_STUB_C::cleanup_memory()
{
  /* FIELD VM conversion: a clean exit lands like a sync point
   * does, then the store closes. */
  if (BX_MEM_THIS fieldvm_mode) {
    fieldvm_land_resident();
    fieldvm_free_blocks();
    fieldvm_sys_mem_close();
    BX_MEM_THIS fieldvm_mode = false;
  }
  if (BX_MEM_THIS vector != NULL) {
    delete [] BX_MEM_THIS actual_vector;
    BX_MEM_THIS actual_vector = NULL;
    BX_MEM_THIS vector = NULL;
    BX_MEM_THIS rom = NULL;
    BX_MEM_THIS bogus = NULL;
    delete [] BX_MEM_THIS blocks;
    BX_MEM_THIS blocks = NULL;
    BX_MEM_THIS used_blocks = 0;
    BX_MEM_THIS allocated = 0;
    BX_MEM_THIS len = 0;
  }
}

bool BX_MEMORY_STUB_C::dbg_fetch_mem(BX_CPU_C *cpu, bx_phy_address addr, unsigned len, Bit8u *buf)
{
  bx_phy_address a20addr = A20ADDR(addr);
  bool ret = true;

  for (; len>0; len--) {
    if (bx_is_pci_hole_addr(a20addr)) {
      *buf = 0xff;
      ret = false;
    }
    else {
      bx_phy_address linear_addr = bx_translate_gpa_to_linear(a20addr);
      if (linear_addr < BX_MEM_THIS len) {
        *buf = *(BX_MEM_THIS get_vector(linear_addr));
      }
      else {
        *buf = 0xff;
        ret = false; // error, beyond limits of memory
      }
    }
    buf++;
    a20addr = A20ADDR(a20addr + 1);
  }

  return ret;
}

#if BX_DEBUGGER || BX_GDBSTUB
bool BX_MEMORY_STUB_C::dbg_set_mem(BX_CPU_C *cpu, bx_phy_address addr, unsigned len, Bit8u *buf)
{
  bx_phy_address a20addr = A20ADDR(addr);
  unsigned remaining = len;

  // validate the whole range up front, reject PCI-hole and out-of-RAM accesses, and then writes through translated linear addresses
  while (remaining > 0) {
    if (bx_is_pci_hole_addr(a20addr)) {
      return false;
    }

    bx_phy_address linear_addr = bx_translate_gpa_to_linear(a20addr);
    if (linear_addr >= BX_MEM_THIS len) {
      return false; // error, beyond limits of memory
    }

    // use 4KB steps for speed
    if (remaining < 0x1000) break;

    a20addr = A20ADDR(a20addr + 0x1000);
    remaining -= 0x1000;
  }

  a20addr = A20ADDR(addr);
  for (; len>0; len--) {
    bx_phy_address linear_addr = bx_translate_gpa_to_linear(a20addr);
    *(BX_MEM_THIS get_vector(linear_addr)) = *buf;
    buf++;
    a20addr = A20ADDR(a20addr + 1);
  }
  return true;
}

bool BX_MEMORY_STUB_C::dbg_crc32(bx_phy_address addr1, bx_phy_address addr2, Bit32u *crc)
{
  *crc = 0;
  if (addr1 > addr2)
    return false;

  bx_phy_address remaining = (addr2 - addr1) + 1;
  if (remaining == 0)
    return false;

  bx_phy_address addr = addr1;

  while (remaining > 0) {
    bx_phy_address a20addr = A20ADDR(addr);
    if (bx_is_pci_hole_addr(a20addr)) {
      return false;
    }

    bx_phy_address linear_addr = bx_translate_gpa_to_linear(a20addr);
    if (linear_addr >= BX_MEM_THIS len) {
      return false;
    }

    bx_phy_address remainsInPage = (bx_phy_address) 0x1000 - (a20addr & (bx_phy_address) 0xfff);
    bx_phy_address access_length = (remaining < remainsInPage) ? remaining : remainsInPage;
    if (access_length > (BX_MEM_THIS len - linear_addr)) {
      return false;
    }

    *crc = crc32_extend(*crc, BX_MEM_THIS get_vector(linear_addr), (int) access_length);
    addr += access_length;
    remaining -= access_length;
  }

  return true;
}
#endif

//
// Return a host address corresponding to the guest physical memory
// address (with A20 already applied), given that the calling
// code will perform an 'op' operation.  This address will be
// used for direct access to guest memory.
// Values of 'op' are { BX_READ, BX_WRITE, BX_EXECUTE, BX_RW }.
//

//
// The other assumption is that the calling code _only_ accesses memory
// directly within the page that encompasses the address requested.
//

Bit8u *BX_MEMORY_STUB_C::getHostMemAddr(BX_CPU_C *cpu, bx_phy_address addr, unsigned rw)
{
  bx_phy_address a20addr = A20ADDR(addr);

  // Never allow direct access in the PCI/MMIO hole. Without a handler this
  // address range must not alias into the RAM backing store.
  if (bx_is_pci_hole_addr(a20addr)) {
    return(NULL);
  }

  bool write = rw & 1;

#if BX_SUPPORT_MONITOR_MWAIT
  // MWAIT monitors physical pages - must use a20addr, not post-PCI-hole linear_addr
  if (write && BX_MEM_THIS is_monitor(a20addr & ~((bx_phy_address)(0xfff)), 0xfff)) {
    // Vetoed! Write monitored page !
    return(NULL);
  }
#endif

  // Translate guest physical address to linear memory offset (handles PCI hole)
  bx_phy_address linear_addr = bx_translate_gpa_to_linear(a20addr);

  if (! write) {
    if (linear_addr < BX_MEM_THIS len)
      return BX_MEM_THIS get_vector(linear_addr);
    else
      // Error, requested addr is out of bounds.
      return (Bit8u *) &BX_MEM_THIS bogus[a20addr & 0xfff];
  }
  else
  { // op == {BX_WRITE, BX_RW}
    if (linear_addr >= BX_MEM_THIS len)
      return(NULL); // Error, requested addr is out of bounds.
    return BX_MEM_THIS get_vector(linear_addr);
  }
}

void BX_MEMORY_STUB_C::writePhysicalPage(BX_CPU_C *cpu, bx_phy_address addr, unsigned len, void *data)
{
  Bit8u *data_ptr;
  bx_phy_address a20addr = A20ADDR(addr);

  // Translate guest physical address to linear memory offset (handles PCI hole)
  bx_phy_address linear_addr = bx_translate_gpa_to_linear(a20addr);
  bx_phy_address phys_addr = a20addr;

  // Note: accesses should always be contained within a single page
  if ((addr>>12) != ((addr+len-1)>>12)) {
    BX_PANIC(("writePhysicalPage: cross page access at address 0x" FMT_PHY_ADDRX ", len=%d", addr, len));
  }

#if BX_SUPPORT_MONITOR_MWAIT
  // MWAIT monitors physical pages - must use a20addr, not post-PCI-hole linear_addr.
  BX_MEM_THIS check_monitor(a20addr, len);
#endif

  // all memory access fits in single 4K page
  if (linear_addr < BX_MEM_THIS len) {
    // Check if address is in PCI hole - do not access RAM backing store!
    if (bx_is_pci_hole_addr(a20addr)) {
      return;
    }

    // all of data is within limits of physical memory
    if (len == 8) {
      pageWriteStampTable.decWriteStamp(phys_addr, 8);
      WriteHostQWordToLittleEndian((Bit64u*) BX_MEM_THIS get_vector(linear_addr), *(Bit64u*)data);
      return;
    }
    if (len == 4) {
      pageWriteStampTable.decWriteStamp(phys_addr, 4);
      WriteHostDWordToLittleEndian((Bit32u*) BX_MEM_THIS get_vector(linear_addr), *(Bit32u*)data);
      return;
    }
    if (len == 2) {
      pageWriteStampTable.decWriteStamp(phys_addr, 2);
      WriteHostWordToLittleEndian((Bit16u*) BX_MEM_THIS get_vector(linear_addr), *(Bit16u*)data);
      return;
    }
    if (len == 1) {
      pageWriteStampTable.decWriteStamp(phys_addr, 1);
      * (BX_MEM_THIS get_vector(linear_addr)) = * (Bit8u *) data;
      return;
    }
    // len == other, just fall thru to special cases handling

#ifdef BX_LITTLE_ENDIAN
    data_ptr = (Bit8u *) data;
#else // BX_BIG_ENDIAN
    data_ptr = (Bit8u *) data + (len - 1);
#endif

    while(1) {
      // Write in chunks of 8 bytes if we can
      if ((len & 7) == 0) {
      pageWriteStampTable.decWriteStamp(phys_addr, 8);
        WriteHostQWordToLittleEndian((Bit64u*) BX_MEM_THIS get_vector(linear_addr), *(Bit64u*)data_ptr);
        len -= 8;
      phys_addr += 8;
        linear_addr += 8;
#ifdef BX_LITTLE_ENDIAN
        data_ptr += 8;
#else
        data_ptr -= 8;
#endif
        if (len == 0) return;
      } else {
        pageWriteStampTable.decWriteStamp(phys_addr, 1);
        *(BX_MEM_THIS get_vector(linear_addr)) = *data_ptr;
        if (len == 1) return;
        len--;
        phys_addr++;
        linear_addr++;
#ifdef BX_LITTLE_ENDIAN
        data_ptr++;
#else // BX_BIG_ENDIAN
        data_ptr--;
#endif
      }
    }

    pageWriteStampTable.decWriteStamp(phys_addr);

  } else {
    // access outside limits of physical memory, ignore
    BX_DEBUG(("Write outside the limits of physical memory (0x" FMT_PHY_ADDRX " -> linear 0x" FMT_PHY_ADDRX ") (ignore)", a20addr, linear_addr));
  }
}

void BX_MEMORY_STUB_C::readPhysicalPage(BX_CPU_C *cpu, bx_phy_address addr, unsigned len, void *data)
{
  Bit8u *data_ptr;
  bx_phy_address a20addr = A20ADDR(addr);

  // Translate guest physical address to linear memory offset (handles PCI hole)
  bx_phy_address linear_addr = bx_translate_gpa_to_linear(a20addr);

  // Note: accesses should always be contained within a single page
  if ((addr>>12) != ((addr+len-1)>>12)) {
    BX_PANIC(("readPhysicalPage: cross page access at address 0x" FMT_PHY_ADDRX ", len=%d", addr, len));
  }

  if (linear_addr < BX_MEM_THIS len) {
    // Check if address is in PCI hole - do not access RAM backing store!
    if (bx_is_pci_hole_addr(a20addr)) {
      memset(data, 0xff, len);
      return;
    }

    if (len == 8) {
      * (Bit64u*) data = ReadHostQWordFromLittleEndian((Bit64u*) BX_MEM_THIS get_vector(linear_addr));
      return;
    }
    if (len == 4) {
      * (Bit32u*) data = ReadHostDWordFromLittleEndian((Bit32u*) BX_MEM_THIS get_vector(linear_addr));
      return;
    }
    if (len == 2) {
      * (Bit16u*) data = ReadHostWordFromLittleEndian((Bit16u*) BX_MEM_THIS get_vector(linear_addr));
      return;
    }
    if (len == 1) {
      * (Bit8u *) data = * (BX_MEM_THIS get_vector(linear_addr));
      return;
    }
    // len == other case can just fall thru to special cases handling

#ifdef BX_LITTLE_ENDIAN
    data_ptr = (Bit8u *) data;
#else // BX_BIG_ENDIAN
    data_ptr = (Bit8u *) data + (len - 1);
#endif

    // addr *not* in range 000A0000 .. 000FFFFF
    while(1) {
      // Read in chunks of 8 bytes if we can
      if ((len & 7) == 0) {
        *((Bit64u*)data_ptr) = ReadHostQWordFromLittleEndian((Bit64u*) BX_MEM_THIS get_vector(linear_addr));
        len -= 8;
        linear_addr += 8;
#ifdef BX_LITTLE_ENDIAN
        data_ptr += 8;
#else
        data_ptr -= 8;
#endif

        if (len == 0) return;
      } else {
        *data_ptr = *(BX_MEM_THIS get_vector(linear_addr));
        if (len == 1) return;
        len--;
        linear_addr++;
#ifdef BX_LITTLE_ENDIAN
        data_ptr++;
#else // BX_BIG_ENDIAN
        data_ptr--;
#endif
      }
    }
  }
  else  // access outside limits of physical memory
  {
    // bogus memory
    memset(data, 0xFF, len);
  }
}

#if BX_SUPPORT_MONITOR_MWAIT

//
// MONITOR/MWAIT - x86arch way to optimize idle loops in CPU
//

bool BX_MEMORY_STUB_C::is_monitor(bx_phy_address begin_addr, unsigned len)
{
  for (int i=0; i<BX_SMP_PROCESSORS;i++) {
    if (BX_CPU(i)->is_monitor(begin_addr, len))
      return true;
  }

  return false; // this is NOT monitored page
}

void BX_MEMORY_STUB_C::check_monitor(bx_phy_address begin_addr, unsigned len)
{
  for (int i=0; i<BX_SMP_PROCESSORS;i++) {
    BX_CPU(i)->check_monitor(begin_addr, len);
  }
}

#endif
