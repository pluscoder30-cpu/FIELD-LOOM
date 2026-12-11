/* disasm.c — see disasm.h. Compiled with the Zydis amalgamation
 * (src/zydis/Zydis.c) at C11; this translation unit is the only
 * place Zydis is called. */
#include "disasm.h"

#include <stdio.h>
#include <string.h>

#include "zydis/Zydis.h"

int fv_disasm( const uint8_t * bytes, size_t len, uint64_t address, int mode,
	fv_disasm_insn * out, int max_out )
{
	ZydisMachineMode mm;
	int n = 0;
	size_t off = 0;

	switch( mode )
	{
		case 16: mm = ZYDIS_MACHINE_MODE_LEGACY_16; break;
		case 32: mm = ZYDIS_MACHINE_MODE_LEGACY_32; break;
		case 64: mm = ZYDIS_MACHINE_MODE_LONG_64; break;
		default: return -1;
	}
	while( off < len && n < max_out )
	{
		ZydisDisassembledInstruction insn;
		const char * mn;
		if( !ZYAN_SUCCESS( ZydisDisassembleIntel( mm, address + off,
			bytes + off, len - off, &insn ) ) )
			break;
		out[n].address = address + off;
		out[n].length = insn.info.length;
		mn = ZydisMnemonicGetString( insn.info.mnemonic );
		snprintf( out[n].mnemonic, sizeof( out[n].mnemonic ), "%s", mn ? mn : "" );
		snprintf( out[n].text, sizeof( out[n].text ), "%s", insn.text );
		off += insn.info.length;
		n++;
	}
	return n;
}
