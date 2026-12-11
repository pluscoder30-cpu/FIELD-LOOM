/* fjson.c — see fjson.h. Portable C99, no platform calls. */
#include "fjson.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char * fj_strdup( const char * s )
{
	size_t n = strlen( s ) + 1;
	char * p = (char *)malloc( n );
	if( p ) memcpy( p, s, n );
	return p;
}

fj_value * fj_new( fj_type t )
{
	fj_value * v = (fj_value *)calloc( 1, sizeof( fj_value ) );
	if( v ) v->type = t;
	return v;
}

fj_value * fj_new_str( const char * s )
{
	fj_value * v = fj_new( FJ_STR );
	if( v ) v->str = fj_strdup( s ? s : "" );
	return v;
}

fj_value * fj_new_num( double d )
{
	fj_value * v = fj_new( FJ_NUM );
	if( v ) v->num = d;
	return v;
}

fj_value * fj_new_bool( int b )
{
	fj_value * v = fj_new( FJ_BOOL );
	if( v ) v->num = b ? 1 : 0;
	return v;
}

void fj_free( fj_value * v )
{
	size_t i;
	if( !v ) return;
	for( i = 0; i < v->count; i++ )
	{
		fj_free( v->items[i] );
		if( v->keys ) free( v->keys[i] );
	}
	free( v->items );
	free( v->keys );
	free( v->str );
	free( v );
}

static int fj_grow( fj_value * v )
{
	size_t ncap = v->cap ? v->cap * 2 : 8;
	fj_value ** ni = (fj_value **)realloc( v->items, ncap * sizeof( fj_value * ) );
	if( !ni ) return 0;
	v->items = ni;
	if( v->type == FJ_OBJ )
	{
		char ** nk = (char **)realloc( v->keys, ncap * sizeof( char * ) );
		if( !nk ) return 0;
		v->keys = nk;
	}
	v->cap = ncap;
	return 1;
}

void fj_arr_push( fj_value * arr, fj_value * val )
{
	if( arr->count == arr->cap && !fj_grow( arr ) ) { fj_free( val ); return; }
	arr->items[arr->count++] = val;
}

void fj_obj_set( fj_value * obj, const char * key, fj_value * val )
{
	size_t i;
	for( i = 0; i < obj->count; i++ )
	{
		if( strcmp( obj->keys[i], key ) == 0 )
		{
			fj_free( obj->items[i] );
			obj->items[i] = val;
			return;
		}
	}
	if( obj->count == obj->cap && !fj_grow( obj ) ) { fj_free( val ); return; }
	obj->keys[obj->count] = fj_strdup( key );
	obj->items[obj->count] = val;
	obj->count++;
}

fj_value * fj_obj_get( const fj_value * obj, const char * key )
{
	size_t i;
	if( !obj || obj->type != FJ_OBJ ) return NULL;
	for( i = 0; i < obj->count; i++ )
		if( strcmp( obj->keys[i], key ) == 0 ) return obj->items[i];
	return NULL;
}

/* ---------------- parser ---------------- */

typedef struct { const char * p; char * err; size_t errlen; } fj_parser;

static void fj_fail( fj_parser * ps, const char * msg )
{
	if( ps->err && ps->errlen ) snprintf( ps->err, ps->errlen, "%s", msg );
}

static void fj_ws( fj_parser * ps )
{
	while( *ps->p == ' ' || *ps->p == '\t' || *ps->p == '\n' || *ps->p == '\r' ) ps->p++;
}

static int fj_utf8_encode( fj_buf * b, unsigned cp )
{
	char tmp[4];
	int n = 0;
	if( cp < 0x80 ) { tmp[n++] = (char)cp; }
	else if( cp < 0x800 ) { tmp[n++] = (char)( 0xC0 | ( cp >> 6 ) ); tmp[n++] = (char)( 0x80 | ( cp & 0x3F ) ); }
	else if( cp < 0x10000 ) { tmp[n++] = (char)( 0xE0 | ( cp >> 12 ) ); tmp[n++] = (char)( 0x80 | ( ( cp >> 6 ) & 0x3F ) ); tmp[n++] = (char)( 0x80 | ( cp & 0x3F ) ); }
	else { tmp[n++] = (char)( 0xF0 | ( cp >> 18 ) ); tmp[n++] = (char)( 0x80 | ( ( cp >> 12 ) & 0x3F ) ); tmp[n++] = (char)( 0x80 | ( ( cp >> 6 ) & 0x3F ) ); tmp[n++] = (char)( 0x80 | ( cp & 0x3F ) ); }
	fj_buf_addn( b, tmp, (size_t)n );
	return 1;
}

static char * fj_parse_string_raw( fj_parser * ps )
{
	fj_buf b;
	unsigned cp;
	if( *ps->p != '"' ) { fj_fail( ps, "expected string" ); return NULL; }
	ps->p++;
	fj_buf_init( &b );
	while( *ps->p && *ps->p != '"' )
	{
		unsigned char c = (unsigned char)*ps->p;
		if( c == '\\' )
		{
			ps->p++;
			switch( *ps->p )
			{
			case '"': fj_buf_addn( &b, "\"", 1 ); break;
			case '\\': fj_buf_addn( &b, "\\", 1 ); break;
			case '/': fj_buf_addn( &b, "/", 1 ); break;
			case 'b': fj_buf_addn( &b, "\b", 1 ); break;
			case 'f': fj_buf_addn( &b, "\f", 1 ); break;
			case 'n': fj_buf_addn( &b, "\n", 1 ); break;
			case 'r': fj_buf_addn( &b, "\r", 1 ); break;
			case 't': fj_buf_addn( &b, "\t", 1 ); break;
			case 'u': {
				int i;
				cp = 0;
				if( strlen( ps->p ) < 5 ) { fj_buf_free( &b ); fj_fail( ps, "bad \\u escape" ); return NULL; }
				for( i = 0; i < 4; i++ )
				{
					char h = ps->p[1 + i];
					cp <<= 4;
					if( h >= '0' && h <= '9' ) cp |= (unsigned)( h - '0' );
					else if( h >= 'a' && h <= 'f' ) cp |= (unsigned)( h - 'a' + 10 );
					else if( h >= 'A' && h <= 'F' ) cp |= (unsigned)( h - 'A' + 10 );
					else { fj_buf_free( &b ); fj_fail( ps, "bad \\u escape" ); return NULL; }
				}
				ps->p += 4;
				/* surrogate pair */
				if( cp >= 0xD800 && cp <= 0xDBFF && strlen( ps->p ) >= 7 && ps->p[1] == '\\' && ps->p[2] == 'u' )
				{
					unsigned lo = 0;
					int ok = 1;
					for( int i = 0; i < 4; i++ )
					{
						char h = ps->p[3 + i];
						lo <<= 4;
						if( h >= '0' && h <= '9' ) lo |= (unsigned)( h - '0' );
						else if( h >= 'a' && h <= 'f' ) lo |= (unsigned)( h - 'a' + 10 );
						else if( h >= 'A' && h <= 'F' ) lo |= (unsigned)( h - 'A' + 10 );
						else ok = 0;
					}
					if( ok && lo >= 0xDC00 && lo <= 0xDFFF )
					{
						cp = 0x10000 + ( ( cp - 0xD800 ) << 10 ) + ( lo - 0xDC00 );
						ps->p += 6;
					}
				}
				fj_utf8_encode( &b, cp );
				break;
			}
			default: fj_buf_free( &b ); fj_fail( ps, "bad escape" ); return NULL;
			}
			ps->p++;
		}
		else
		{
			fj_buf_addn( &b, ps->p, 1 );
			ps->p++;
		}
	}
	if( *ps->p != '"' ) { fj_buf_free( &b ); fj_fail( ps, "unterminated string" ); return NULL; }
	ps->p++;
	if( !b.buf ) return fj_strdup( "" );
	return b.buf;
}

static fj_value * fj_parse_value( fj_parser * ps );

static fj_value * fj_parse_compound( fj_parser * ps, int is_obj )
{
	fj_value * v = fj_new( is_obj ? FJ_OBJ : FJ_ARR );
	if( !v ) return NULL;
	ps->p++; /* [ or { */
	fj_ws( ps );
	if( *ps->p == ( is_obj ? '}' : ']' ) ) { ps->p++; return v; }
	for( ;; )
	{
		if( is_obj )
		{
			char * key;
			fj_value * val;
			fj_ws( ps );
			key = fj_parse_string_raw( ps );
			if( !key ) { fj_free( v ); return NULL; }
			fj_ws( ps );
			if( *ps->p != ':' ) { free( key ); fj_free( v ); fj_fail( ps, "expected :" ); return NULL; }
			ps->p++;
			val = fj_parse_value( ps );
			if( !val ) { free( key ); fj_free( v ); return NULL; }
			if( v->count == v->cap && !fj_grow( v ) ) { free( key ); fj_free( val ); fj_free( v ); return NULL; }
			v->keys[v->count] = key;
			v->items[v->count] = val;
			v->count++;
		}
		else
		{
			fj_value * val = fj_parse_value( ps );
			if( !val ) { fj_free( v ); return NULL; }
			fj_arr_push( v, val );
		}
		fj_ws( ps );
		if( *ps->p == ',' ) { ps->p++; continue; }
		if( *ps->p == ( is_obj ? '}' : ']' ) ) { ps->p++; return v; }
		fj_free( v );
		fj_fail( ps, "expected , or closing bracket" );
		return NULL;
	}
}

static fj_value * fj_parse_value( fj_parser * ps )
{
	fj_ws( ps );
	switch( *ps->p )
	{
	case '{': return fj_parse_compound( ps, 1 );
	case '[': return fj_parse_compound( ps, 0 );
	case '"': {
		char * s = fj_parse_string_raw( ps );
		fj_value * v;
		if( !s ) return NULL;
		v = fj_new( FJ_STR );
		if( v ) v->str = s; else free( s );
		return v;
	}
	case 't':
		if( strncmp( ps->p, "true", 4 ) == 0 ) { ps->p += 4; return fj_new_bool( 1 ); }
		break;
	case 'f':
		if( strncmp( ps->p, "false", 5 ) == 0 ) { ps->p += 5; return fj_new_bool( 0 ); }
		break;
	case 'n':
		if( strncmp( ps->p, "null", 4 ) == 0 ) { ps->p += 4; return fj_new( FJ_NULL ); }
		break;
	default:
		if( *ps->p == '-' || ( *ps->p >= '0' && *ps->p <= '9' ) )
		{
			char * end = NULL;
			double d = strtod( ps->p, &end );
			fj_value * v;
			if( end == ps->p ) break;
			ps->p = end;
			v = fj_new( FJ_NUM );
			if( v ) v->num = d;
			return v;
		}
		break;
	}
	fj_fail( ps, "unexpected character" );
	return NULL;
}

fj_value * fj_parse( const char * text, char * err, size_t errlen )
{
	fj_parser ps;
	fj_value * v;
	ps.p = text; ps.err = err; ps.errlen = errlen;
	v = fj_parse_value( &ps );
	if( !v ) return NULL;
	fj_ws( &ps );
	if( *ps.p ) { fj_free( v ); fj_fail( &ps, "trailing characters" ); return NULL; }
	return v;
}

/* ---------------- buffer ---------------- */

void fj_buf_init( fj_buf * b )
{
	b->buf = NULL;
	b->len = 0;
	b->cap = 0;
}

static int fj_buf_reserve( fj_buf * b, size_t extra )
{
	if( b->len + extra + 1 > b->cap )
	{
		size_t ncap = b->cap ? b->cap : 256;
		char * nb;
		while( ncap < b->len + extra + 1 ) ncap *= 2;
		nb = (char *)realloc( b->buf, ncap );
		if( !nb ) return 0;
		b->buf = nb;
		b->cap = ncap;
	}
	return 1;
}

void fj_buf_addn( fj_buf * b, const char * s, size_t n )
{
	if( !fj_buf_reserve( b, n ) ) return;
	memcpy( b->buf + b->len, s, n );
	b->len += n;
	b->buf[b->len] = 0;
}

void fj_buf_add( fj_buf * b, const char * s )
{
	fj_buf_addn( b, s, strlen( s ) );
}

void fj_buf_addf( fj_buf * b, const char * fmt, ... )
{
	char tmp[1024];
	va_list ap;
	va_start( ap, fmt );
	vsnprintf( tmp, sizeof( tmp ), fmt, ap );
	va_end( ap );
	fj_buf_add( b, tmp );
}

void fj_buf_add_json_string( fj_buf * b, const char * s )
{
	const unsigned char * p = (const unsigned char *)( s ? s : "" );
	fj_buf_addn( b, "\"", 1 );
	for( ; *p; p++ )
	{
		switch( *p )
		{
		case '"': fj_buf_add( b, "\\\"" ); break;
		case '\\': fj_buf_add( b, "\\\\" ); break;
		case '\n': fj_buf_add( b, "\\n" ); break;
		case '\r': fj_buf_add( b, "\\r" ); break;
		case '\t': fj_buf_add( b, "\\t" ); break;
		case '\b': fj_buf_add( b, "\\b" ); break;
		case '\f': fj_buf_add( b, "\\f" ); break;
		default:
			if( *p < 0x20 ) fj_buf_addf( b, "\\u%04x", *p );
			else fj_buf_addn( b, (const char *)p, 1 );
			break;
		}
	}
	fj_buf_addn( b, "\"", 1 );
}

void fj_buf_free( fj_buf * b )
{
	free( b->buf );
	b->buf = NULL;
	b->len = b->cap = 0;
}

/* ---------------- hex ---------------- */

static int fj_hexval( char c )
{
	if( c >= '0' && c <= '9' ) return c - '0';
	if( c >= 'a' && c <= 'f' ) return c - 'a' + 10;
	if( c >= 'A' && c <= 'F' ) return c - 'A' + 10;
	return -1;
}

int fj_hex_decode( const char * hex, unsigned char * out, size_t outcap, size_t * outlen )
{
	size_t n = strlen( hex ), i;
	if( n % 2 ) return 0;
	if( n / 2 > outcap ) return 0;
	for( i = 0; i < n / 2; i++ )
	{
		int hi = fj_hexval( hex[i * 2] ), lo = fj_hexval( hex[i * 2 + 1] );
		if( hi < 0 || lo < 0 ) return 0;
		out[i] = (unsigned char)( ( hi << 4 ) | lo );
	}
	if( outlen ) *outlen = n / 2;
	return 1;
}

void fj_hex_encode( const unsigned char * data, size_t len, fj_buf * out )
{
	static const char hexd[] = "0123456789abcdef";
	size_t i;
	if( !fj_buf_reserve( out, len * 2 ) ) return;
	for( i = 0; i < len; i++ )
	{
		out->buf[out->len++] = hexd[data[i] >> 4];
		out->buf[out->len++] = hexd[data[i] & 15];
	}
	out->buf[out->len] = 0;
}
