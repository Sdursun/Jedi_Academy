/*
 * AmigaOS port: read cache for the pk3 files, from the Jedi Outcast port
 * (there inside Raven's qcommon/unzip.cpp; OpenJK reads its pk3s with
 * minizip, lib/minizip, whose standard file functions in ioapi.c go
 * through this file on AmigaOS).
 *
 * libnix's stdio reads through a 1 KB buffer, so every 16 KB chunk the
 * inflater asks for costs 16 DOS Read() calls, and its fseek() always
 * drops the buffer and calls DOS Seek(), even to the current position.
 * The unzip code seeks before every read, and seeking far into a large file is
 * slow on some filesystems. Loading escape1 (Jedi Outcast) spent 30 s of its
 * 60 s reading the 783 textures out of the pk3s.
 *
 * Here each pk3 FILE gets a 64 KB window read with a single read() call;
 * seeks only move a position, and reads inside the window never reach
 * DOS. The FILE's own stdio buffer is never used.
 *
 * Only for files opened for reading: nothing here writes (the engine never
 * writes zip files).
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "amiga_unzcache.h"

#define UNZ_MAX_PATH 256

#define UNZCACHE_SLOTS  16
#define UNZCACHE_SIZE   65536   // window for sequential reads (file data)
#define UNZCACHE_SMALL  8192    // window after a seek elsewhere (headers)

// A pk3's central directory (the file list at its end), kept in memory for
// as long as the game runs. Opening a file in a pk3 re-reads its directory
// entry, and seeking there and back for each of the ~1400 files a map
// loads was most of the load time. Found by path, so every handle opened on
// the same pk3 shares it.
#define UNZPINNED_MAX   16

typedef struct {
	char path[UNZ_MAX_PATH];
	long start;
	long len;
	unsigned char   *buf;
} unzpinned_t;

static unzpinned_t unzpinned[UNZPINNED_MAX];

typedef struct {
	FILE            *f;
	unzpinned_t     *pinned;
	long pos;               // logical position
	long ospos;             // position of the DOS file handle, -1 if unknown
	long bufstart;
	long buflen;
	unsigned char   *buf;
	unsigned long lastuse;
	char path[UNZ_MAX_PATH];        // what the FILE was opened as
} unzcache_t;

static unzcache_t unzcache[UNZCACHE_SLOTS];
static unsigned long unzcacheclock;

static unzcache_t *unzcache_get( FILE *f ) {
	unzcache_t *c, *victim = NULL;
	int i;

	for ( i = 0; i < UNZCACHE_SLOTS; i++ ) {
		if ( unzcache[i].f == f ) {
			unzcache[i].lastuse = ++unzcacheclock;
			return &unzcache[i];
		}
	}

	for ( i = 0; i < UNZCACHE_SLOTS; i++ ) {
		c = &unzcache[i];
		if ( !c->f ) {
			victim = c;
			break;
		}
		if ( !victim || c->lastuse < victim->lastuse ) {
			victim = c;
		}
	}

	// every read here is preceded by a seek, so a new (or evicted) handle
	// starting at 0 is harmless
	victim->f = f;
	victim->path[0] = 0;
	victim->pos = 0;
	victim->pinned = NULL;
	victim->ospos = -1;
	victim->bufstart = 0;
	victim->buflen = 0;
	victim->lastuse = ++unzcacheclock;
	if ( !victim->buf ) {
		victim->buf = (unsigned char *)malloc( UNZCACHE_SIZE );
	}
	return victim;
}

static int unzcache_rawread( unzcache_t *c, void *dest, long len ) {
	int fd = fileno( c->f );
	long n;

	if ( c->ospos != c->pos ) {
		if ( lseek( fd, c->pos, SEEK_SET ) < 0 ) {
			c->ospos = -1;
			return -1;
		}
		c->ospos = c->pos;
	}
	n = read( fd, dest, len );
	if ( n < 0 ) {
		c->ospos = -1;
		return -1;
	}
	c->ospos += n;
	return n;
}

// Called by unzOpenInternal (lib/minizip/unzip.c): keeps [start, start + len)
// of the pk3 f was opened on in memory for f and every later handle on the
// same path.
void amiga_unz_pin( FILE *f, long start, long len ) {
	unzcache_t *c = unzcache_get( f );
	unzpinned_t *p = NULL;
	const char *path = c->path;
	long n;
	int i;

	if ( !path[0] ) {
		return;     // not opened through amiga_unz_opened
	}

	for ( i = 0; i < UNZPINNED_MAX; i++ ) {
		if ( unzpinned[i].buf && !strcmp( unzpinned[i].path, path ) ) {
			if ( unzpinned[i].start == start && unzpinned[i].len == len ) {
				c->pinned = &unzpinned[i];
				return;
			}
			p = &unzpinned[i];      // the pk3 changed: reload
			free( p->buf );
			p->buf = NULL;
			break;
		}
	}

	if ( !p ) {
		for ( i = 0; i < UNZPINNED_MAX; i++ ) {
			if ( !unzpinned[i].buf ) {
				p = &unzpinned[i];
				break;
			}
		}
	}

	if ( !p || len <= 0 ) {
		return;     // out of slots: this pk3 just stays slower
	}

	p->buf = (unsigned char *)malloc( len );
	if ( !p->buf ) {
		return;
	}

	c->pos = start;
	n = unzcache_rawread( c, p->buf, len );
	if ( n != len ) {
		free( p->buf );
		p->buf = NULL;
		return;
	}

	strncpy( p->path, path, sizeof( p->path ) - 1 );
	p->path[sizeof( p->path ) - 1] = 0;
	p->start = start;
	p->len = len;
	c->pinned = p;
}

// Called when ioapi.c has opened a file for reading: remembers its path, and
// a new handle on a pk3 that is already pinned gets that directory at once
// (the engine opens a second handle on a pk3 for files it streams).
void amiga_unz_opened( FILE *f, const char *path ) {
	unzcache_t *c = unzcache_get( f );
	int i;

	strncpy( c->path, path, sizeof( c->path ) - 1 );
	c->path[sizeof( c->path ) - 1] = 0;

	for ( i = 0; i < UNZPINNED_MAX; i++ ) {
		if ( unzpinned[i].buf && !strcmp( unzpinned[i].path, c->path ) ) {
			c->pinned = &unzpinned[i];
			return;
		}
	}
}

size_t amiga_unz_fread( void *ptr, size_t size, size_t nmemb, FILE *f ) {
	unzcache_t *c = unzcache_get( f );
	unsigned char *out = (unsigned char *)ptr;
	long total = (long)size * nmemb;
	long done = 0;
	long n;

	if ( !size ) {
		return 0;
	}

	while ( done < total ) {
		if ( c->pinned && c->pos >= c->pinned->start && c->pos < c->pinned->start + c->pinned->len ) {
			n = c->pinned->start + c->pinned->len - c->pos;
			if ( n > total - done ) {
				n = total - done;
			}
			memcpy( out + done, c->pinned->buf + ( c->pos - c->pinned->start ), n );
			c->pos += n;
			done += n;
		} else if ( c->pos >= c->bufstart && c->pos < c->bufstart + c->buflen ) {
			n = c->bufstart + c->buflen - c->pos;
			if ( n > total - done ) {
				n = total - done;
			}
			memcpy( out + done, c->buf + ( c->pos - c->bufstart ), n );
			c->pos += n;
			done += n;
		} else if ( !c->buf || total - done >= UNZCACHE_SIZE ) {
			// big read, or no buffer: straight into the destination
			n = unzcache_rawread( c, out + done, total - done );
			if ( n <= 0 ) {
				break;
			}
			c->pos += n;
			done += n;
		} else {
			// reading on from the end of the window: file data, read a lot;
			// anywhere else: a header, read a little
			long want = c->pos == c->bufstart + c->buflen ? UNZCACHE_SIZE : UNZCACHE_SMALL;

			if ( want < total - done ) {
				want = UNZCACHE_SIZE;
			}
			c->bufstart = c->pos;
			c->buflen = 0;
			n = unzcache_rawread( c, c->buf, want );
			if ( n <= 0 ) {
				break;
			}
			c->buflen = n;
		}
	}

	return done / size;
}

int amiga_unz_fseek( FILE *f, long offset, int whence ) {
	unzcache_t *c = unzcache_get( f );
	long pos;

	if ( whence == SEEK_SET ) {
		pos = offset;
	} else if ( whence == SEEK_CUR ) {
		pos = c->pos + offset;
	} else {
		pos = lseek( fileno( f ), 0, SEEK_END );
		if ( pos < 0 ) {
			return -1;
		}
		c->ospos = pos;
		pos += offset;
	}

	if ( pos < 0 ) {
		return -1;
	}
	c->pos = pos;
	return 0;
}

long amiga_unz_ftell( FILE *f ) {
	return unzcache_get( f )->pos;
}

int amiga_unz_fclose( FILE *f ) {
	int i;

	for ( i = 0; i < UNZCACHE_SLOTS; i++ ) {
		if ( unzcache[i].f == f ) {
			unzcache[i].f = NULL;    // keep the buffer for the next handle
		}
	}
	return fclose( f );
}
