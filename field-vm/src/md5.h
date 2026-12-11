/* md5.h — MD5 message digest (RFC 1321), portable C99.
 *
 * In the build for one job: the boot diagnosis verifies the
 * byte-identical field layer by the same md5 the project's
 * records carry (field_layer.py: 29458ebe5af20dee81f8d09396ff1ad3).
 * The K constants are computed from their definition,
 * K[i] = floor(2^32 * abs(sin(i+1))), not transcribed.
 */
#ifndef FIELDVM_MD5_H
#define FIELDVM_MD5_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
	uint32_t h[4];
	uint64_t total;      /* bytes fed so far */
	uint8_t block[64];
	size_t block_len;
} md5_ctx;

void md5_init( md5_ctx * c );
void md5_update( md5_ctx * c, const uint8_t * data, size_t len );
void md5_final( md5_ctx * c, uint8_t out[16] );
void md5_hex( const uint8_t digest[16], char out[33] );

#endif
