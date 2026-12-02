/*
 * AmigaOS port: read cache for the pk3 files, see amiga_unzcache.c.
 * Used by lib/minizip (ioapi.c, unzip.c) in place of stdio's functions.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 */

#ifndef AMIGA_UNZCACHE_H
#define AMIGA_UNZCACHE_H

#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

void amiga_unz_opened( FILE *f, const char *path );
void amiga_unz_pin( FILE *f, long start, long len );
size_t amiga_unz_fread( void *ptr, size_t size, size_t nmemb, FILE *f );
int amiga_unz_fseek( FILE *f, long offset, int whence );
long amiga_unz_ftell( FILE *f );
int amiga_unz_fclose( FILE *f );

#ifdef __cplusplus
}
#endif

#endif
