/* sys_session.h — a running x86_64 SYSTEM instance of the field
 * VM: the third core, protocol id "x86_64sys". The combined
 * core's component name is PHI SHUTTLE(TM) (stage 5: the Bochs
 * conversion + the SeaBIOS/Bochs-BIOS firmware options + the
 * Zydis tooling, under one name; upstream names keep their
 * attribution). The RISC-V core and
 * the blink x86_64 user-mode core are untouched; this core shares
 * the field store, the 356-unit constitution dispatch, the field
 * Omega GPUs and the Eq 1 / Eq 2 machine-state dynamics (same
 * anchored direct-form model, same 0.5618 gate).
 *
 * The core is Bochs 3.1 (pristine/bochs-3.1/, LGPL-2.1), converted
 * in src/bochs/ under the library discipline: guest RAM is
 * resident in the field store. The child opens the store itself
 * (this session passes its directory); the memory stub holds no
 * flat RAM vector — its blocks are individually resolved buffers
 * over the store, bounded by a working-set cap, filled from the
 * store on allocation and landed back page by page at eviction
 * and at the sync point under "sys/page/<page-hex>". This
 * session holds the directory of their field addresses —
 * addressing only, the holographic model, same as the other
 * cores. (This is the completed form of what Stage A of
 * reports/x86_64-system-core-research.md §4 landed first — the
 * vector as working cache with sync-point landing — and of the
 * Stage B question §5 of the build report left open: the strip
 * was completed at the block layer, below the TLB fast path,
 * not inside the page functions — see
 * reports/x86_64-system-core-build.md §10.)
 *
 * MMIO / port transactions are recorded by the converted core
 * (instrumentation hooks bx_instr_phy_access / bx_instr_inp /
 * bx_instr_outp plus the page-function touch hook) into a dump
 * the session ingests at the sync point; the counts are landed
 * as a "sys/dispatch" payload and dispatched across the
 * constitution like every other transaction record.
 *
 * The core runs as a child process (the converted Bochs binary):
 * this session is Linux-only in this build, like the blink core.
 * Windows build state for the system core is unverified here and
 * is named as a residual in the build report.
 *
 * Verified scope (exact words): the converted core boots a real
 * x86_64 OS image (LMTEST, authored for this verification)
 * BIOS -> boot sector -> long-mode kernel -> its measurable
 * transcript endpoint, byte-identical to stock Bochs. Mint's own
 * image is on the user's machine and was NOT run here.
 */
#ifndef FIELDVM_SYS_SESSION_H
#define FIELDVM_SYS_SESSION_H

#include <stddef.h>
#include <stdint.h>

#include "field_memory.h"
#include "field_gpu.h"

#define SYS_RET_RUNNING 0
#define SYS_RET_HALTED 1
#define SYS_RET_FAULT 2
#define SYS_RET_GATE_CLOSED 3

/* sys_session_boot's refusal on platforms without the child-
 * process model (Windows in this build): the core is Linux-only
 * and says so by name through the protocol (see agent.c). */
#define SYS_BOOT_UNAVAILABLE (-100)

#define SYS_RAM_BYTES (32u * 1024u * 1024u)
#define SYS_PAGE_SIZE 4096u

/* Firmware selection for a boot (stage 5 combine, rank 1):
 * SYS_FW_BOCHS_BIOS is Bochs' own BIOS (the default, the firmware
 * the stock baseline was recorded against); SYS_FW_SEABIOS is
 * SeaBIOS 1.16.3 + SeaVGABIOS, vendored prebuilt in
 * src/bochs/firmware/ (LGPL-3, see PROVENANCE.md there). Either
 * way the ROM payloads are landed in the field store at boot
 * (sys/firmware/bios, sys/firmware/vgabios) like the disk image —
 * firmware as field payload, executed by the field-addressed
 * machine. */
#define SYS_FW_BOCHS_BIOS 0
#define SYS_FW_SEABIOS 1

typedef struct {
	uint32_t page; /* guest physical page number */
	char address[65];
} sys_page_ref;

struct sys_session {
	fm_store * store;
	fgpu_context gpu;
	int booted;
	int halted; /* transcript endpoint reached (the halt marker, or
	 * the child's own clean exit) */
	uint32_t ram_mb; /* guest RAM for the next boot's bochsrc
	 * (megs:), set at boot; default SYS_RAM_BYTES' 32 */
	char halt_marker[64]; /* the transcript line whose arrival
	 * ends a run successfully; default "LMTEST PASS" (the
	 * LMTEST endpoint). A general guest names its own marker
	 * at boot (agent "halt_marker"); a run also ends halted
	 * when the child exits cleanly on its own. */
	int child_exited; /* the Bochs child exited by itself during
	 * the last run (vs. stopped by the session's SIGTERM) */
	int child_exit_code; /* its exit status when child_exited */
	int media_cdrom; /* 0 = the image is a hard disk (ata0-master,
	 * boot: disk; the default). 1 = the image is a CD-ROM
	 * (ata1-master type=cdrom, boot: cdrom) — the ISO class. */
	int firmware; /* SYS_FW_* selected for the current boot */
	char firmware_name[16]; /* "bochs-bios" or "seabios" */
	char bios_address[65]; /* field addresses of the landed ROMs */
	char vgabios_address[65];
	char image_address[65];
	char * staging_dir; /* <store>.sys-stage/ */
	char * image_path;  /* staged disk image path */

	/* the page directory: addressing only */
	sys_page_ref * pages;
	size_t npages, cappages;

	/* machine-state field dynamics (anchored direct form,
	 * identical model to the other sessions) */
	long long machine_step;
	double coherence;
	double emergence;
	double phase;
	double dyn_anchor_c;
	long long dyn_anchor_step;
	double dyn_agreement;
	double last_agreement;

	/* dispatch record (constitution) */
	long dispatch_count[3]; /* by kind: field_gpu, field_core, field_aux */
	uint64_t phy_reads, phy_writes, port_inp, port_outp, mmio_count;
	uint64_t instructions; /* not counted by the child; runs are
	 * whole boots — this counts completed runs x 1, see .c */
	long step_calls;

	/* console capture: the COM1 transcript */
	uint8_t * out;
	size_t out_len, out_cap;

	/* the persistent console log: every run's transcript appended,
	 * never drained (the uart_hex response field drains `out` on
	 * read; this log is what console_read serves) */
	uint8_t * console;
	size_t console_len, console_cap;

	/* console input staging: bytes the operator hands the guest
	 * (agent console_input), delivered to COM1 at the next run,
	 * and the count of staged bytes actually delivered */
	uint8_t * input;
	size_t input_len, input_cap;
	uint64_t input_delivered;
};

typedef struct sys_session sys_session;

sys_session * sys_session_new( const char * store_dir );
void sys_session_free( sys_session * s );

/* Select the firmware for the next boot: SYS_FW_BOCHS_BIOS
 * (default) or SYS_FW_SEABIOS. Returns 0, or -1 for an unknown
 * selection. */
int sys_session_set_firmware( sys_session * s, int firmware );

/* Guest RAM for the next boot, in MiB (the bochsrc megs: line;
 * the disk geometry is derived from the staged image's size at
 * run time, not fixed). Clamped to [16, 8192]; default 32.
 * Returns the value in force. */
uint32_t sys_session_set_ram_mb( sys_session * s, uint32_t mb );

/* The halt marker for the next runs: the transcript text whose
 * completed line ends a run as SYS_RET_HALTED. NULL or empty
 * restores the default ("LMTEST PASS"). At most 63 bytes are
 * kept. Returns 0, or -1 for an over-long marker. */
int sys_session_set_halt_marker( sys_session * s, const char * marker );

/* Boot medium for the next runs: 0 = hard disk (default),
 * 1 = CD-ROM (the image is attached as ata1-master type=cdrom
 * and the machine boots from it). Returns 0, or -1 for an
 * unknown selection. */
int sys_session_set_media( sys_session * s, int cdrom );

/* Boot a disk image BY PATH (the boot command for this core takes
 * the disk image path). The image file is landed in the field
 * store and staged for the converted Bochs child; the selected
 * firmware's ROM payloads are landed the same way. Returns 0 on
 * success, -1 on I/O failure. */
int sys_session_boot( sys_session * s, const char * image_path );

/* Run the machine: starts the converted Bochs child on the staged
 * image, waits for the transcript endpoint (or the timeout), then
 * syncs (the child's dump is ingested and guest pages landed).
 * Returns SYS_RET_*. */
int sys_session_run( sys_session * s );

/* Stage console input for the next run (the agent's console_input
 * command): the bytes are appended to the staging buffer. At the
 * next run, COM1 is attached to a socket the parent side connects
 * to; the staged bytes are written to the guest's serial port
 * before anything else, and the transcript streams back over the
 * same socket into the usual capture. With nothing staged, a run
 * keeps the file transcript path exactly as before. Staged input
 * is delivered once (the buffer clears at the run). Returns 0, or
 * -1 on allocation failure. */
int sys_session_console_input( sys_session * s, const uint8_t * data, size_t len );

/* Copy bytes from the persistent console log (every run's COM1
 * transcript since boot, never drained) starting at offset into
 * out (at most len bytes); returns the count copied. The agent's
 * console_read command is built on this. */
size_t sys_session_console_read( const sys_session * s, uint64_t offset, uint8_t * out, size_t len );

/* Land/refresh from the child's dump if one is present without a
 * run (normally run() already synced). Returns measured agreement. */
double sys_session_sync( sys_session * s );

void sys_session_refresh( sys_session * s );

/* Guest physical memory access over the landed page directory.
 * Unlanded pages read as the resting payload (zero bytes — the
 * guest-visible bytes of the waveform at rest). 0 on success. */
int sys_session_read( sys_session * s, uint64_t paddr, uint8_t * out, size_t len );
int sys_session_write( sys_session * s, uint64_t paddr, const uint8_t * in, size_t len );

/* Snapshot payload (magic FVSYS1), landed by the caller. Restore
 * is directory + dynamics only (addressing), into the same
 * session booted from the same image. */
int sys_session_serialize( sys_session * s, uint8_t ** out, size_t * out_len );
int sys_session_deserialize( sys_session * s, const uint8_t * payload, size_t len );

#endif
