# Copyright (C) 2001  The Bochs Project
#
# This library is free software; you can redistribute it and/or
# modify it under the terms of the GNU Lesser General Public
# License as published by the Free Software Foundation; either
# version 2 of the License, or (at your option) any later version.
#
# This library is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
# Lesser General Public License for more details.
#
# You should have received a copy of the GNU Lesser General Public
# License along with this library; if not, write to the Free Software
# Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301 USA



.SUFFIXES: .cc

srcdir = ../../../../field-vm/src/bochs/instrument/fieldvm
VPATH = ../../../../field-vm/src/bochs/instrument/fieldvm

SHELL = /bin/bash



CC = gcc
CFLAGS = -g -O2 -D_FILE_OFFSET_BITS=64 -D_LARGE_FILES 
CXX = g++
CXXFLAGS = -g -O2 -D_FILE_OFFSET_BITS=64 -D_LARGE_FILES 
CPPFLAGS =  -D_FILE_OFFSET_BITS=64 -D_LARGE_FILES

LDFLAGS = 
LIBS = 
RANLIB = ranlib
AR = ar


# ===========================================================
# end of configurable options
# ===========================================================


BX_OBJS = \
  instrument.o \
  field_memory.o \
  fjson.o \
  sha256.o

BX_INCLUDES =

BX_INCDIRS = -I../.. -I$(srcdir)/../.. -I. -I$(srcdir)/.

.cc.o:
	$(CXX) -c $(BX_INCDIRS) $(CPPFLAGS) $(CXXFLAGS) $< -o $@


.c.o:
	$(CC) -c $(BX_INCDIRS) $(CPPFLAGS) $(CFLAGS) $< -o $@


# FIELD VM conversion: the field layer adapter the conversion
# glue links (field_memory.c + fjson.c + sha256.c, in
# field-vm/src/ — three levels up from this directory in the
# source tree). Compiled with the C compiler under the same
# flags as the main build; each source includes its own
# headers from its own directory.
field_memory.o: $(srcdir)/../../../field_memory.c $(srcdir)/../../../field_memory.h $(srcdir)/../../../fjson.h $(srcdir)/../../../sha256.h
	$(CC) -c $(BX_INCDIRS) $(CPPFLAGS) $(CFLAGS) $(srcdir)/../../../field_memory.c -o $@

fjson.o: $(srcdir)/../../../fjson.c $(srcdir)/../../../fjson.h
	$(CC) -c $(BX_INCDIRS) $(CPPFLAGS) $(CFLAGS) $(srcdir)/../../../fjson.c -o $@

sha256.o: $(srcdir)/../../../sha256.c $(srcdir)/../../../sha256.h
	$(CC) -c $(BX_INCDIRS) $(CPPFLAGS) $(CFLAGS) $(srcdir)/../../../sha256.c -o $@



libinstrument.a: $(BX_OBJS)
	rm -f  libinstrument.a
	$(AR) rv $@ $(BX_OBJS)
	$(RANLIB) libinstrument.a

$(BX_OBJS): $(BX_INCLUDES)


clean:
	rm -f  *.o
	rm -f  *.a

dist-clean: clean
	rm -f  Makefile
