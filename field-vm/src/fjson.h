/* fjson.h — minimal JSON for the field-vm build, portable C99.
 * Two jobs: parse the field store registry (written by field layer
 * v2's json.dump or by field_memory.c — the same schema either way),
 * and parse/build the agent protocol's JSON-lines messages.
 * Numbers are doubles; strings are NUL-terminated UTF-8 (escapes
 * decoded, \uXXXX for the BMP encoded as UTF-8). */
#ifndef FIELDVM_FJSON_H
#define FIELDVM_FJSON_H

#include <stddef.h>

typedef enum { FJ_NULL, FJ_BOOL, FJ_NUM, FJ_STR, FJ_ARR, FJ_OBJ } fj_type;

typedef struct fj_value fj_value;
struct fj_value {
	fj_type type;
	double num;          /* FJ_NUM, FJ_BOOL (0/1) */
	char * str;          /* FJ_STR (owned) */
	fj_value ** items;   /* FJ_ARR items / FJ_OBJ values */
	char ** keys;        /* FJ_OBJ keys (owned), NULL for FJ_ARR */
	size_t count, cap;
};

/* Parse a complete JSON text. Returns NULL on error (err filled). */
fj_value * fj_parse( const char * text, char * err, size_t errlen );
void fj_free( fj_value * v );

fj_value * fj_new( fj_type t );
void fj_obj_set( fj_value * obj, const char * key, fj_value * val ); /* takes ownership of val */
void fj_arr_push( fj_value * arr, fj_value * val );                  /* takes ownership of val */
fj_value * fj_obj_get( const fj_value * obj, const char * key );
fj_value * fj_new_str( const char * s );
fj_value * fj_new_num( double d );
fj_value * fj_new_bool( int b );

/* Growable string buffer + JSON string escaping. */
typedef struct { char * buf; size_t len, cap; } fj_buf;
void fj_buf_init( fj_buf * b );
void fj_buf_addn( fj_buf * b, const char * s, size_t n );
void fj_buf_add( fj_buf * b, const char * s );
void fj_buf_addf( fj_buf * b, const char * fmt, ... );
void fj_buf_add_json_string( fj_buf * b, const char * s ); /* quoted + escaped */
void fj_buf_free( fj_buf * b );

/* Hex helpers (agent protocol payloads travel as hex strings). */
int fj_hex_decode( const char * hex, unsigned char * out, size_t outcap, size_t * outlen );
void fj_hex_encode( const unsigned char * data, size_t len, fj_buf * out );

#endif
