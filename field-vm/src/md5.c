/* md5.c — see md5.h. Straight RFC 1321: four rounds of sixteen
 * operations over 64-byte blocks, little-endian length padding. */
#include "md5.h"

#include <math.h>
#include <string.h>

static const uint8_t MD5_S[64] = {
	7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22,
	5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20,
	4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23,
	6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21
};

static uint32_t md5_k( int i )
{
	/* K[i] = floor(4294967296 * abs(sin(i + 1))), the RFC's definition */
	return (uint32_t)( fabs( sin( (double)( i + 1 ) ) ) * 4294967296.0 );
}

static uint32_t rotl32( uint32_t x, int n )
{
	return ( x << n ) | ( x >> ( 32 - n ) );
}

static void md5_block( md5_ctx * c, const uint8_t * p )
{
	uint32_t a = c->h[0], b = c->h[1], d = c->h[3], e = c->h[2];
	uint32_t m[16];
	int i;
	for( i = 0; i < 16; i++ )
		m[i] = (uint32_t)p[i * 4] | ( (uint32_t)p[i * 4 + 1] << 8 ) |
			( (uint32_t)p[i * 4 + 2] << 16 ) | ( (uint32_t)p[i * 4 + 3] << 24 );
	for( i = 0; i < 64; i++ )
	{
		uint32_t f;
		int g;
		if( i < 16 )      { f = ( b & e ) | ( ~b & d ); g = i; }
		else if( i < 32 ) { f = ( d & b ) | ( ~d & e ); g = ( 5 * i + 1 ) & 15; }
		else if( i < 48 ) { f = b ^ e ^ d;              g = ( 3 * i + 5 ) & 15; }
		else              { f = e ^ ( b | ~d );         g = ( 7 * i ) & 15; }
		{
			uint32_t tmp = d;
			d = e;
			e = b;
			b = b + rotl32( a + f + md5_k( i ) + m[g], MD5_S[i] );
			a = tmp;
		}
	}
	c->h[0] += a;
	c->h[1] += b;
	c->h[2] += e;
	c->h[3] += d;
}

void md5_init( md5_ctx * c )
{
	c->h[0] = 0x67452301u;
	c->h[1] = 0xefcdab89u;
	c->h[2] = 0x98badcfeu;
	c->h[3] = 0x10325476u;
	c->total = 0;
	c->block_len = 0;
}

void md5_update( md5_ctx * c, const uint8_t * data, size_t len )
{
	c->total += len;
	while( len )
	{
		size_t take = 64 - c->block_len;
		if( take > len ) take = len;
		memcpy( c->block + c->block_len, data, take );
		c->block_len += take;
		data += take;
		len -= take;
		if( c->block_len == 64 )
		{
			md5_block( c, c->block );
			c->block_len = 0;
		}
	}
}

void md5_final( md5_ctx * c, uint8_t out[16] )
{
	uint64_t bits = c->total * 8;
	uint8_t pad = 0x80;
	uint8_t zero = 0;
	uint8_t lenbuf[8];
	int i;
	md5_update( c, &pad, 1 );
	while( c->block_len != 56 ) md5_update( c, &zero, 1 );
	for( i = 0; i < 8; i++ ) lenbuf[i] = (uint8_t)( ( bits >> ( i * 8 ) ) & 0xFF );
	/* feed the length through the block machinery directly: total
	 * must not grow, so bypass md5_update's accounting */
	memcpy( c->block + 56, lenbuf, 8 );
	md5_block( c, c->block );
	for( i = 0; i < 4; i++ )
	{
		out[i * 4] = (uint8_t)( c->h[i] & 0xFF );
		out[i * 4 + 1] = (uint8_t)( ( c->h[i] >> 8 ) & 0xFF );
		out[i * 4 + 2] = (uint8_t)( ( c->h[i] >> 16 ) & 0xFF );
		out[i * 4 + 3] = (uint8_t)( ( c->h[i] >> 24 ) & 0xFF );
	}
}

void md5_hex( const uint8_t digest[16], char out[33] )
{
	static const char * hexd = "0123456789abcdef";
	int i;
	for( i = 0; i < 16; i++ )
	{
		out[i * 2] = hexd[digest[i] >> 4];
		out[i * 2 + 1] = hexd[digest[i] & 15];
	}
	out[32] = 0;
}
