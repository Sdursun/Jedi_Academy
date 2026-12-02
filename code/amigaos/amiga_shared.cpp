/*
 * AmigaOS 3.x: directories, paths and the small system services of
 * OpenJK's sys_public.h that need nothing from the operating system but
 * the C library. Based on shared/sys/sys_unix.cpp and sys_main.cpp.
 *
 * Compiled like the engine (-malign-int); what talks to AmigaOS itself is
 * in amiga_main.cpp.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 */

#include <sys/types.h>
#include <sys/stat.h>
#include <errno.h>
#include <stdio.h>
#include <dirent.h>
#include <unistd.h>
#include <time.h>
#include <math.h>

#include "qcommon/q_shared.h"
#include "qcommon/qcommon.h"
#include "sys/sys_local.h"

#include "amiga_glimp.h"

/* Window focus and minimizing do not exist here (the game has its own
   screen or a borderless window); Com_Frame reads these. */
cvar_t *com_minimized;
cvar_t *com_unfocused;
cvar_t *com_maxfps;
cvar_t *com_maxfpsMinimized;
cvar_t *com_maxfpsUnfocused;

/* Sys_Init's portable half (sys_main.cpp); amiga_main.cpp's Sys_Init calls it. */
void Amiga_SysCvars( void )
{
	Cvar_Get( "arch", OS_STRING " " ARCH_STRING, CVAR_ROM );
	Cvar_Get( "username", Sys_GetCurrentUser(), CVAR_ROM );

	com_unfocused = Cvar_Get( "com_unfocused", "0", CVAR_ROM );
	com_minimized = Cvar_Get( "com_minimized", "0", CVAR_ROM );
	com_maxfps = Cvar_Get( "com_maxfps", "125", CVAR_ARCHIVE );
	com_maxfpsUnfocused = Cvar_Get( "com_maxfpsUnfocused", "0", CVAR_ARCHIVE_ND );
	com_maxfpsMinimized = Cvar_Get( "com_maxfpsMinimized", "50", CVAR_ARCHIVE_ND );
}

//===============================================================================

/* Sys_Milliseconds: amiga_time.cpp (Emu68's ARM counter or timer.device). */

/* FS_CreatePath calls this for every directory on the way to a file it
   writes and takes a failure as fatal, so an existing directory must count
   as success whatever errno libnix makes of dos.library's error. */
qboolean Sys_Mkdir( const char *path )
{
	struct stat st;

	if ( mkdir( path, 0777 ) == 0 || errno == EEXIST )
		return qtrue;

	if ( stat( path, &st ) == 0 && S_ISDIR( st.st_mode ) )
		return qtrue;

	return qfalse;
}

/* returns -1 if not present */
time_t Sys_FileTime( const char *path )
{
	struct stat buf;

	if ( stat( path, &buf ) == -1 )
		return -1;

	return buf.st_mtime;
}

//============================================

#define	MAX_FOUND_FILES	0x1000

/* The filter form: every file below basedir whose path matches. */
static void Sys_ListFilteredFiles( const char *basedir, char *subdirs, char *filter, char **list, int *numfiles )
{
	char		search[MAX_OSPATH], newsubdirs[MAX_OSPATH];
	char		filename[MAX_OSPATH];
	DIR			*fdir;
	struct dirent *d;
	struct stat st;

	if ( *numfiles >= MAX_FOUND_FILES - 1 ) {
		return;
	}

	if ( strlen( subdirs ) ) {
		Com_sprintf( search, sizeof( search ), "%s/%s", basedir, subdirs );
	} else {
		Com_sprintf( search, sizeof( search ), "%s", basedir );
	}

	if ( ( fdir = opendir( search ) ) == NULL ) {
		return;
	}

	while ( ( d = readdir( fdir ) ) != NULL ) {
		Com_sprintf( filename, sizeof( filename ), "%s/%s", search, d->d_name );
		if ( stat( filename, &st ) == -1 )
			continue;

		if ( S_ISDIR( st.st_mode ) ) {
			if ( Q_stricmp( d->d_name, "." ) && Q_stricmp( d->d_name, ".." ) ) {
				if ( strlen( subdirs ) ) {
					Com_sprintf( newsubdirs, sizeof( newsubdirs ), "%s/%s", subdirs, d->d_name );
				} else {
					Com_sprintf( newsubdirs, sizeof( newsubdirs ), "%s", d->d_name );
				}
				Sys_ListFilteredFiles( basedir, newsubdirs, filter, list, numfiles );
			}
		}
		if ( *numfiles >= MAX_FOUND_FILES - 1 ) {
			break;
		}
		Com_sprintf( filename, sizeof( filename ), "%s/%s", subdirs, d->d_name );
		if ( !Com_FilterPath( filter, filename, qfalse ) )
			continue;
		list[ *numfiles ] = CopyString( filename );
		( *numfiles )++;
	}

	closedir( fdir );
}

char **Sys_ListFiles( const char *directory, const char *extension, char *filter, int *numfiles, qboolean wantsubs )
{
	struct dirent *d;
	DIR		*fdir;
	qboolean dironly = wantsubs;
	char		search[MAX_OSPATH];
	int			nfiles;
	char		**listCopy;
	char		*list[MAX_FOUND_FILES];
	int			i;
	struct stat st;

	if ( filter ) {
		nfiles = 0;
		Sys_ListFilteredFiles( directory, "", filter, list, &nfiles );

		list[ nfiles ] = 0;
		*numfiles = nfiles;

		if ( !nfiles )
			return NULL;

		listCopy = (char **)Z_Malloc( ( nfiles + 1 ) * sizeof( *listCopy ), TAG_LISTFILES, qfalse );
		for ( i = 0 ; i < nfiles ; i++ ) {
			listCopy[i] = list[i];
		}
		listCopy[i] = NULL;

		return listCopy;
	}

	if ( !extension )
		extension = "";

	if ( extension[0] == '/' && extension[1] == 0 ) {
		extension = "";
		dironly = qtrue;
	}

	size_t extLen = strlen( extension );

	nfiles = 0;

	if ( ( fdir = opendir( directory ) ) == NULL ) {
		*numfiles = 0;
		return NULL;
	}

	while ( ( d = readdir( fdir ) ) != NULL ) {
		Com_sprintf( search, sizeof( search ), "%s/%s", directory, d->d_name );
		if ( stat( search, &st ) == -1 )
			continue;
		if ( ( dironly && !S_ISDIR( st.st_mode ) ) ||
			( !dironly && S_ISDIR( st.st_mode ) ) )
			continue;

		if ( *extension ) {
			if ( strlen( d->d_name ) < extLen ||
				Q_stricmp(
					d->d_name + strlen( d->d_name ) - extLen,
					extension ) ) {
				continue; // didn't match
			}
		}

		if ( nfiles == MAX_FOUND_FILES - 1 )
			break;
		list[ nfiles ] = CopyString( d->d_name );
		nfiles++;
	}

	list[ nfiles ] = 0;

	closedir( fdir );

	*numfiles = nfiles;

	if ( !nfiles ) {
		return NULL;
	}

	listCopy = (char **)Z_Malloc( ( nfiles + 1 ) * sizeof( *listCopy ), TAG_LISTFILES, qfalse );
	for ( i = 0 ; i < nfiles ; i++ ) {
		listCopy[i] = list[i];
	}
	listCopy[i] = NULL;

	return listCopy;
}

void Sys_FreeFileList( char **fileList )
{
	int		i;

	if ( !fileList ) {
		return;
	}

	for ( i = 0 ; fileList[i] ; i++ ) {
		Z_Free( fileList[i] );
	}

	Z_Free( fileList );
}

//============================================

char *Sys_Cwd( void )
{
	static char cwd[MAX_OSPATH];

	if ( getcwd( cwd, sizeof( cwd ) - 1 ) == NULL )
		cwd[0] = '\0';
	else
		cwd[MAX_OSPATH-1] = '\0';

	return cwd;
}

/* main() changes to PROGDIR:, so the current directory is where the
   executable and its base/ directory are. That is the install path
   (fs_basepath), whatever Sys_SetDefaultInstallPath is told. */
static char installPath[MAX_OSPATH];

void Sys_SetDefaultInstallPath( const char *path )
{
	Q_strncpyz( installPath, path, sizeof( installPath ) );
}

char *Sys_DefaultInstallPath( void )
{
	if ( *installPath )
		return installPath;

	return Sys_Cwd();
}

/* The same directory: configs, saves and screenshots stay under the game
   directory, as in the Jedi Outcast port (an Amiga has no home directory;
   files.cpp does not add a second search path when the two are equal). */
char *Sys_DefaultHomePath( void )
{
	return Sys_DefaultInstallPath();
}

/* Full OS paths; true if they name the same file. */
bool Sys_PathCmp( const char *path1, const char *path2 )
{
	return !Q_stricmp( path1, path2 );
}

/* The part of an AmigaOS path after the last '/' or ':'. */
const char *Sys_Basename( const char *path )
{
	const char *p = path + strlen( path );

	while ( p > path && p[-1] != '/' && p[-1] != ':' )
		p--;

	return p;
}

/* And the part before it ("Work:Games/JA/jasp" -> "Work:Games/JA",
   "Work:jasp" -> "Work:", "jasp" -> ""). */
const char *Sys_Dirname( const char *path )
{
	static char buf[MAX_OSPATH];
	int len = Sys_Basename( path ) - path;

	if ( len > (int)sizeof( buf ) - 1 )
		len = sizeof( buf ) - 1;
	memcpy( buf, path, len );
	if ( len > 0 && buf[len - 1] == '/' )
		len--;
	buf[len] = 0;

	return buf;
}

//============================================

char *Sys_GetCurrentUser( void )
{
	return "player";
}

/* Not cryptographic: there is no entropy source to ask. A xorshift
   generator seeded from the clocks. */
bool Sys_RandomBytes( byte *string, int len )
{
	static unsigned int state;
	int i;

	state ^= Amiga_Micros() ^ ( (unsigned int)time( NULL ) * 2654435761u );
	if ( !state )
		state = 0x2545F491;

	for ( i = 0; i < len; i++ ) {
		state ^= state << 13;
		state ^= state >> 17;
		state ^= state << 5;
		string[i] = (byte)( state >> 11 );
	}

	return true;
}

/* Round to nearest, ties to even: rintf through amiga_libfix.c's rint (the
   portable shared/sys/snapvector.cpp wants <fenv.h>, which libnix lacks).
   Nothing in the single player engine calls it. */
extern "C" void Sys_SnapVector( float *v )
{
	v[0] = (float)rint( v[0] );
	v[1] = (float)rint( v[1] );
	v[2] = (float)rint( v[2] );
}

void Sys_SetErrorText( const char *text )
{
}

/* One CPU. */
void Sys_SetProcessorAffinity( void )
{
}

/* The game module is linked in: nothing to unpack from a pk3. */
UnpackDLLResult Sys_UnpackDLL( const char *name )
{
	return UnpackDLLResult();
}

bool Sys_DLLNeedsUnpacking()
{
	return false;
}

/* No clipboard (it would need iffparse.library and the display, which
   MiniGL keeps locked): pasting does nothing. */
char *Sys_GetClipboardData( void )
{
	return NULL;
}

/* For pasted text; the game's fonts are Windows-1252, like Latin-1 in the
   range that matters. */
uint8_t ConvertUTF32ToExpectedCharset( uint32_t utf32 )
{
	return utf32 < 256 ? (uint8_t)utf32 : '?';
}
