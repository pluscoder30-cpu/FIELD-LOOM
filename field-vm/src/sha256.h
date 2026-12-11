/* sha256.h — SHA-256 (FIPS 180-4), portable C99.
 * Part of the field-vm conversion: the field addressing model is
 * 256-bit hash addressing, so the converted build needs the hash in
 * portable C with no platform dependencies. */
#ifndef FIELDVM_SHA256_H
#define FIELDVM_SHA256_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
	uint32_t h[8];
	uint64_t total_len;
	uint8_t block[64];
	size_t block_len;
} sha256_ctx;

void sha256_init( sha256_ctx * ctx );
void sha256_update( sha256_ctx * ctx, const uint8_t * data, size_t len );
void sha256_final( sha256_ctx * ctx, uint8_t out[32] );
void sha256_once( const uint8_t * data, size_t len, uint8_t out[32] );
void sha256_hex( const uint8_t digest[32], char out[65] );

#endif
