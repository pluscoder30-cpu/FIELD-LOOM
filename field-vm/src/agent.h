/* agent.h — the agent protocol's entry points (agent.c).
 *
 * The protocol is one handler with one driver: the stdin/stdout
 * daemon (field-vm agent), which feeds the handler one command at
 * a time against the resident session. Session semantics live in
 * agent.c alone; the driver only moves lines. */
#ifndef FIELDVM_AGENT_H
#define FIELDVM_AGENT_H

#include "fjson.h"

/* The JSON-lines daemon on stdin/stdout. */
int agent_main( int argc, char ** argv );

/* Run one protocol line (a single JSON command object, no trailing
 * newline) and append the one-object JSON response to out (no
 * trailing newline). Returns 1 when the daemon should exit (the
 * halt command). */
int agent_handle_line( const char * line, fj_buf * out );

#endif
