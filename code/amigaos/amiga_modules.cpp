/*
 * The statically linked game module and renderer for AmigaOS 3.x.
 *
 * OpenJK loads two shared objects: the game (jagame: game, cgame and
 * ICARUS in one) and the renderer (rdsp-vanilla). AmigaOS 3.x has no shared
 * objects, so both are linked into the executable; the Makefile prefixes
 * every global symbol the game defines with "game_" and every one the
 * renderer defines with "rd_" (their own q_shared.cpp, Com_Printf, vmMain,
 * dllEntry...), and brackets each one's .data and .bss with marker symbols.
 *
 * The engine keeps its own code: it "loads" the libraries through
 * Sys_LoadDll / Sys_LoadSPGameDll and looks their entry points up by name
 * with Sys_LoadFunction (sys/sys_loadlib.h maps that to Amiga_LoadFunction
 * here).
 *
 * The engine unloads and reloads the game DLL on every map change, and the
 * renderer on every vid_restart (CL_ShutdownRef); it expects a module's
 * globals to start afresh each time. So the first load takes a copy of
 * the module's .data and .bss and every later load puts it back. The .bss
 * is restored rather than cleared: the modules are C++, and the
 * constructors of their global objects (the STL containers in ICARUS, the
 * navigator, the effects system, the renderer's Ghoul2 tables...) ran
 * before main() and wrote into .bss; zeroes would leave those objects
 * broken. What such an object allocated after the copy was taken is not
 * freed by this (a real unload would run its destructor).
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 */

#include <stdlib.h>
#include <string.h>

#include "qcommon/q_shared.h"
#include "qcommon/qcommon.h"
#include "sys/sys_loadlib.h"

#include "amiga_glimp.h"

/* The modules' entry points, by their prefixed symbol names. All four are
   extern "C" in OpenJK (g_main.cpp, cg_main.cpp, cg_syscalls.cpp,
   rd-vanilla/tr_init.cpp), so the names carry no C++ mangling. Only their
   addresses are taken here; the engine casts them to the right types. */
extern "C" {
void game_GetGameAPI( void ) __asm__( "_game_GetGameAPI" );
void game_vmMain( void ) __asm__( "_game_vmMain" );
void game_dllEntry( void ) __asm__( "_game_dllEntry" );
void rd_GetRefAPI( void ) __asm__( "_rd_GetRefAPI" );

/* amiga_modmark_begin.c / _end.c, renamed by the Makefile. */
extern int game_mod_data_begin, game_mod_data_end;
extern int game_mod_bss_begin, game_mod_bss_end;
extern int rd_mod_data_begin, rd_mod_data_end;
extern int rd_mod_bss_begin, rd_mod_bss_end;
}

/* A module's .data and .bss in the executable, and the copy taken of them
   at its first load. The addresses of these two also serve as the library
   handles the engine gets. */
typedef struct {
	const char	*name;
	char		*data, *dataend;
	char		*bss, *bssend;
	void		*datacopy;
	void		*bsscopy;
	qboolean	loaded;
} module_t;

static module_t gameModule = {
	"game",
	(char *)&game_mod_data_begin, (char *)&game_mod_data_end,
	(char *)&game_mod_bss_begin, (char *)&game_mod_bss_end
};

static module_t rendererModule = {
	"renderer",
	(char *)&rd_mod_data_begin, (char *)&rd_mod_data_end,
	(char *)&rd_mod_bss_begin, (char *)&rd_mod_bss_end
};

static void ResetModule( module_t *mod )
{
	unsigned int datasize = mod->dataend - mod->data;
	unsigned int bsssize = mod->bssend - mod->bss;

	if ( mod->loaded ) {
		Com_Error( ERR_FATAL, "The %s module was loaded again without being unloaded", mod->name );
	}

	if ( mod->datacopy == NULL ) {
		/* First load: only the constructors have run in the module. */
		mod->datacopy = malloc( datasize );
		mod->bsscopy = malloc( bsssize );
		if ( mod->datacopy == NULL || mod->bsscopy == NULL ) {
			Com_Error( ERR_FATAL, "Out of memory for the %s module's copy (%u bytes)", mod->name, datasize + bsssize );
		}
		memcpy( mod->datacopy, mod->data, datasize );
		memcpy( mod->bsscopy, mod->bss, bsssize );
	} else {
		memcpy( mod->data, mod->datacopy, datasize );
		memcpy( mod->bss, mod->bsscopy, bsssize );
	}

	mod->loaded = qtrue;

	Com_DPrintf( "Built-in %s module: %u bytes data, %u bytes bss\n", mod->name, datasize, bsssize );
}

/* The game (and with it cgame: CL_InitCGameVM asks the same handle for
   dllEntry and vmMain). */
void *Sys_LoadSPGameDll( const char *name, GetGameAPIProc **GetGameAPI )
{
	ResetModule( &gameModule );

	Amiga_Trace( "Sys_LoadSPGameDll: built-in game module" );
	*GetGameAPI = (GetGameAPIProc *)game_GetGameAPI;

	return &gameModule;
}

/* The renderer (CL_InitRef); whatever cl_renderer names, there is one. */
void *Sys_LoadDll( const char *name, qboolean useSystemLib )
{
	ResetModule( &rendererModule );

	Com_Printf( "Sys_LoadDll: %s is built in\n", name );

	return &rendererModule;
}

void Sys_UnloadDll( void *dllHandle )
{
	if ( dllHandle == &gameModule || dllHandle == &rendererModule ) {
		( (module_t *)dllHandle )->loaded = qfalse;
	}
}

/* sys/sys_loadlib.h: Sys_LoadLibrary, Sys_UnloadLibrary, Sys_LoadFunction. */
void *Amiga_LoadLibrary( const char *name )
{
	return NULL;
}

void Amiga_UnloadLibrary( void *handle )
{
	Sys_UnloadDll( handle );
}

void *Amiga_LoadFunction( void *handle, const char *name )
{
	if ( handle == &gameModule ) {
		if ( !strcmp( name, "GetGameAPI" ) ) {
			return (void *)game_GetGameAPI;
		}
		if ( !strcmp( name, "vmMain" ) ) {
			return (void *)game_vmMain;
		}
		if ( !strcmp( name, "dllEntry" ) ) {
			return (void *)game_dllEntry;
		}
	} else if ( handle == &rendererModule ) {
		if ( !strcmp( name, "GetRefAPI" ) ) {
			return (void *)rd_GetRefAPI;
		}
	}

	return NULL;
}
