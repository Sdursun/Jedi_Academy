# Star Wars Jedi Knight: Jedi Academy single player (OpenJK) for AmigaOS 3.x
# (68k), rendering through minigl.library (PiStorm3D or any other
# implementation). Follows the Jedi Outcast and Return to Castle Wolfenstein
# SP ports.
#
# Needs bebbo's m68k-amigaos-gcc toolchain; build.sh runs this Makefile in
# the sacredbanana/amiga-compiler Docker image. Output: objects/jasp, or
# with VULKAN=1 objects_vk/jasp_vk (vulkan.library instead of MiniGL).
#
# OpenJK builds three binaries: the engine, the game module (jagame: game,
# cgame and ICARUS in one) and the renderer (rdsp-vanilla). AmigaOS 3.x has
# no shared objects, so all three are linked into one executable. Every
# global symbol the game module defines gets a "game_" prefix and every one
# the renderer defines an "rd_" prefix (objcopy --redefine-syms), so their
# private copies of q_shared.cpp, q_math.c, Com_Printf, vmMain... do not
# clash with the engine's or with each other (the ui module is part of the
# engine here, as on the PC). See amiga_modules.cpp for the entry points and
# for how the modules are reset between loads.

CC      = m68k-amigaos-gcc
CXX     = m68k-amigaos-g++
NM      = m68k-amigaos-nm
OBJCOPY = m68k-amigaos-objcopy
STRIP   = m68k-amigaos-strip

# The OpenJK tree (code/, shared/, lib/).
SRC     = ../..
# PiStorm3D / minigl.library 30.0 SDK (the SDK/ directory of the release).
# Its libminigl.a refuses a library whose dispatch table is smaller than the
# one compiled in, so the program needs minigl.library 29.1 or newer.
MINIGL ?= ../../../PiStorm3D/SDK
# The toolchain's install location differs: the Docker image has it in
# /opt/m68k-amigaos, a native install usually in /opt/amiga.
SWAPSTACK ?= $(firstword $(wildcard /opt/m68k-amigaos/m68k-amigaos/libnix/lib/swapstack.o                                     /opt/amiga/m68k-amigaos/libnix/lib/swapstack.o))

# -m68881 is required. Newer builds of gcc 6.5.0b make soft-float code with
# -m68040 alone (slow, with calls to __mulsf3), and crash on every float to int
# conversion when -malign-int is added. Older builds made FPU code either way.
CPU     = -m68040 -m68881

# See the RTCW port's Makefile for the float math flags: libnix's float
# functions return in the wrong register (amiga_libfix.c) and gcc must not
# merge sin+cos into libnix's broken cexp. No -fomit-frame-pointer (broke
# the view on hardware in the RTCW port).
#
# gen/ holds qcommon/q_version.h, which CMake generates on other systems.
# GL_INCLUDES: MiniGL's headers, or the Vulkan SDK's (VULKAN=1, below).
BASEFLAGS = -O2 -noixemul $(CPU) -fsigned-char -fno-strict-aliasing -fno-math-errno \
            -fno-builtin-sin -fno-builtin-cos -fno-builtin-sinf -fno-builtin-cosf \
            -DNDEBUG -DFINAL_BUILD $(GL_INCLUDES) \
            -Igen -I$(SRC)/shared -I$(SRC)/code -I$(SRC)/lib/gsl-lite/include \
            -Wno-write-strings -Wno-narrowing \
            -fbbb=- -fno-cse-follow-jumps \
            -MMD -MP

# -fno-cse-follow-jumps: gcc 6.5.0b copies a small structure (passing it by
# value) with "move.l (a2)+,(a0)+", which advances a2, but CSE across jumps
# goes on believing a2 still holds the structure's address. Found in build
# 0.1.7: CL_ConnectionlessPacket( netadr_t from, msg_t *msg ) loaded
# "lea 8(a5),a2" once, passed "from" to NET_AdrToString (a2 += 12), and then
# passed 12 bytes from the advanced a2, starting with the msg pointer, to
# NET_CompareBaseAdr: "connectResponse from a different address" for ever,
# no map ever started. With the flag the lea is repeated before each copy
# (7 instead of 1 in that function). -fno-auto-inc-dec, -fno-gcse and
# -fno-optimize-sibling-calls do not help; -O1 does.

# -fbbb=-: bebbo's extra optimizer pass ("bbb") miscompiles. Found in
# build 0.1.6 of the first Jedi Academy attempt: G2_Init_Bolt_List
# (vector::clear on a reference argument) came out as
#	move.l ([8,a5],0),4(a0)
# with the load of a0 folded into the source operand but the destination
# still using the never loaded a0; it overwrote the caller's return
# address (a0 happened to hold the caller's frame pointer). Without bbb:
#	movea.l 8(a5),a0 / move.l (a0),4(a0)

# Game code: 4-byte aligned ints, as on the PC, so that data files read
# straight into structures line up.
GAME_CFLAGS = $(BASEFLAGS) -malign-int

# Code that talks to the operating system: the NDK structures assume the
# 68k's native 2-byte alignment, so no -malign-int here.
OS_CFLAGS = $(BASEFLAGS)

# The engine throws from Com_Error (common.cpp) through game module and
# renderer frames, so everything keeps exceptions enabled. The C files get
# unwind tables as well (C has none by default): a throw through a frame
# without them ends in std::terminate, as amiga_libfix.c's qsort showed.
CXXONLY = -std=gnu++11 -fpermissive
CONLY   = -fexceptions

# The bundled libraries of openjk/lib (there are no system ones): zlib and
# minizip for the pk3 files, jpeg-9a and libpng for the renderer. minizip:
# plain fopen/fseek/ftell, libnix has no 64 bit file functions.
LIB_INCLUDES = -I$(SRC)/lib/zlib/include -I$(SRC)/lib/minizip/include \
               -I$(SRC)/lib/jpeg-9a/include -I$(SRC)/lib/libpng/include \
               -DUSE_FILE32API

# "_JK2EXE" means the single player executable, not Jedi Outcast (that
# would be JK2_MODE, which stays undefined).
ENGINE_DEFS = -D_JK2EXE $(LIB_INCLUDES)

# The modules additionally need -fno-common, so every variable a module
# defines lands in .data or .bss between its marker objects.
#
# And -fno-weak: C++ inline functions and templates then become local copies
# in each object instead of weak definitions in their own .text.<name>
# sections. The amiga BFD of binutils 2.46 (sacredbanana image) divides by
# zero reading such sections, so nm and objcopy below crash on them; and the
# modules get private copies anyway (see syms.txt). gcc warns about the one
# static local an inline function of the modules' headers has ("semantics of
# inline function static data 'gsl::cstring_span empty' are wrong",
# genericparser2.h): a constant empty span, so nothing is duplicated that
# must be unique.
MOD_CFLAGS = $(GAME_CFLAGS) -fno-common
MOD_CXXFLAGS = -fno-weak

game_DEFS = -DSP_GAME -I$(SRC)/code/game
rd_DEFS   = -DRENDERER -D_JK2EXE -I$(SRC)/code/rd-vanilla -I$(SRC)/code/rd-common $(LIB_INCLUDES)

GL_INCLUDES = -I$(MINIGL)/minigl-shared-library/include
LIBS = -L$(MINIGL)/lib -lminigl -lm -Wl,-Map,$(OBJDIR)/$(EXE).map

OBJDIR = objects
EXE = jasp

# "./build.sh VULKAN=1": the Vulkan build, jasp_vk, brought over from the
# Jedi Outcast port. The renderer draws through vulkan.library (VulkanV3D on
# the Pi's GPU, QuarkTex NG in WinUAE) with the desktop GL 1.x it calls
# emulated in vk/amiga_vkgl.c. Everything is compiled again, into objects_vk
# (only the renderer module and the display files differ, but one object
# directory per build keeps the two from ever mixing); no MiniGL header is
# seen and no MiniGL library linked. The build number is shared with jasp.
# VULKANSDK is QuarkTex NG's vulkan-sdk (include/, lib/libvulkan.a); build.sh
# mounts it there.
#
# Where the three Vulkan files are compiled, and why:
#
#   vk/amiga_vkgl.c       OS side (OS_OBJS, no -malign-int): the GL emulation,
#                         the only file that sees Vulkan's and the NDK's
#                         headers, whose structures need the 68k's 2-byte
#                         alignment. Its globals (vk_glFoo, VKGL_Foo) keep
#                         their names.
#   vk/amiga_vkglimp.cpp  OS side: WIN_Init, WIN_Present... for the engine's
#                         import table, as amiga_glimp.cpp for MiniGL.
#   vk/amiga_vkrdext.cpp  renderer module (rd_OBJS): Amiga_InitExtensions,
#                         Amiga_VkFrame and amiga_mtexVertexColor, which
#                         tr_init.cpp, tr_cmds.cpp and tr_shader.cpp refer
#                         to; both sides get the rd_ prefix, as with
#                         amiga_rdext.cpp.
#
# The renderer calls the emulation as vk_glFoo (vk/vk_gl.h maps glFoo to it).
# Those are undefined references in the renderer's objects, and the rd_
# prefix is only given to symbols the module defines (rd/syms.txt), so they
# link against amiga_vkgl.o by their plain names. That works across the
# alignment settings because the GL calls pass only scalars and pointers to
# arrays of floats, ints and bytes, never a structure.
VULKAN ?=
VULKANSDK ?= /vulkan-sdk
ifneq ($(VULKAN),)
OBJDIR = objects_vk
EXE = jasp_vk
GL_INCLUDES = -DAMIGA_VULKAN -I$(VULKANSDK)/include
LIBS = -L$(VULKANSDK)/lib -lvulkan -lm -Wl,-Map,$(OBJDIR)/$(EXE).map
GLIMP_OBJS = code/amigaos/vk/amiga_vkglimp.o code/amigaos/vk/amiga_vkgl.o code/amigaos/vk/amiga_udptrace.o
RDEXT_OBJS = code/amigaos/vk/amiga_vkrdext.o
else
GLIMP_OBJS = code/amigaos/amiga_glimp.o
RDEXT_OBJS = code/amigaos/amiga_rdext.o
endif

# "./build.sh NC=1" (with or without VULKAN=1): the nativecall build, jasp_nc
# or jasp_vk_nc. Some work goes to the PiStorm's ARM cores through
# emu68-native-call (Project/NativeARM, nativecall.library; on WinUAE with
# its x64 backend to the PC's cores; as 68k code anywhere else). nc/ holds
# the kernels (ja_kernels.c) and the only file that talks to the SDK
# (amiga_nc.c); build.sh first makes the native modules there with the SDK's
# own Docker image (nc/Makefile), then this Makefile compiles the 68k side:
# the kernels again as fallback, the modules' C image, the SDK's
# ncsupport.c. NCSDK is the SDK's sdk/ directory; build.sh mounts it there.
# What the kernels do: rd-vanilla/tr_ghoul2.cpp, RB_AmigaSkinBatch.
NC ?=
NCSDK ?= /nc-sdk
ifneq ($(NC),)
OBJDIR := $(OBJDIR)_nc
EXE := $(EXE)_nc
BASEFLAGS += -DAMIGA_NC
NC_OBJS = code/amigaos/nc/amiga_nc.o code/amigaos/nc/ja_kernels.o code/amigaos/nc/build/native/ja_image.o
NC_SUPPORT = $(OBJDIR)/os/ncsupport.o
endif

###########################################################################
# Source lists, from OpenJK's CMake files (code/CMakeLists.txt,
# code/game/CMakeLists.txt, code/rd-vanilla/CMakeLists.txt) without the SDL,
# Windows and Unix system files (shared/sys, shared/sdl: replaced by
# amiga_*.cpp; shared/sys/sys_event.cpp is portable and kept).
# game_OBJS, rd_OBJS: the marker objects must stay first and last.

ENGINE_OBJS = \
	code/client/cl_cgame.o \
	code/client/cl_cin.o \
	code/client/cl_console.o \
	code/client/cl_input.o \
	code/client/cl_keys.o \
	code/client/cl_main.o \
	code/client/cl_mp3.o \
	code/client/cl_parse.o \
	code/client/cl_scrn.o \
	code/client/cl_ui.o \
	code/client/snd_ambient.o \
	code/client/snd_dma.o \
	code/client/snd_mem.o \
	code/client/snd_mix.o \
	code/client/snd_music.o \
	code/client/vmachine.o \
	code/qcommon/cm_load.o \
	code/qcommon/cm_patch.o \
	code/qcommon/cm_polylib.o \
	code/qcommon/cm_test.o \
	code/qcommon/cm_trace.o \
	code/qcommon/cmd.o \
	code/qcommon/common.o \
	code/qcommon/cvar.o \
	code/qcommon/files.o \
	code/qcommon/md4.o \
	code/qcommon/msg.o \
	code/qcommon/net_chan.o \
	code/qcommon/q_shared.o \
	code/qcommon/stringed_ingame.o \
	code/qcommon/stringed_interface.o \
	code/qcommon/strip.o \
	code/qcommon/persistence.o \
	code/qcommon/z_memman_pc.o \
	code/qcommon/ojk_saved_game.o \
	shared/qcommon/safe/files.o \
	code/server/exe_headers.o \
	code/server/sv_ccmds.o \
	code/server/sv_client.o \
	code/server/sv_game.o \
	code/server/sv_init.o \
	code/server/sv_main.o \
	code/server/sv_savegame.o \
	code/server/sv_snapshot.o \
	code/server/sv_world.o \
	code/game/genericparser2.o \
	code/mp3code/cdct.o \
	code/mp3code/csbt.o \
	code/mp3code/csbtb.o \
	code/mp3code/csbtl3.o \
	code/mp3code/cup.o \
	code/mp3code/cupini.o \
	code/mp3code/cupl1.o \
	code/mp3code/cupl3.o \
	code/mp3code/cwin.o \
	code/mp3code/cwinb.o \
	code/mp3code/cwinm.o \
	code/mp3code/hwin.o \
	code/mp3code/l3dq.o \
	code/mp3code/l3init.o \
	code/mp3code/mdct.o \
	code/mp3code/mhead.o \
	code/mp3code/msis.o \
	code/mp3code/towave.o \
	code/mp3code/uph.o \
	code/mp3code/upsf.o \
	code/mp3code/wavep.o \
	code/ui/ui_atoms.o \
	code/ui/ui_connect.o \
	code/ui/ui_main.o \
	code/ui/ui_saber.o \
	code/ui/ui_shared.o \
	code/ui/ui_syscalls.o \
	shared/qcommon/q_color.o \
	shared/qcommon/q_math.o \
	shared/qcommon/q_string.o \
	shared/qcommon/safe/string.o \
	shared/sys/sys_event.o \
	code/amigaos/amiga_layout.o \
	code/amigaos/amiga_modules.o \
	code/amigaos/amiga_shared.o \
	code/amigaos/amiga_unzcache.o

LIB_OBJS = \
	lib/zlib/adler32.o \
	lib/zlib/compress.o \
	lib/zlib/crc32.o \
	lib/zlib/deflate.o \
	lib/zlib/infback.o \
	lib/zlib/inffast.o \
	lib/zlib/inflate.o \
	lib/zlib/inftrees.o \
	lib/zlib/trees.o \
	lib/zlib/uncompr.o \
	lib/zlib/zutil.o \
	lib/minizip/ioapi.o \
	lib/minizip/unzip.o \
	lib/jpeg-9a/jaricom.o \
	lib/jpeg-9a/jcapimin.o \
	lib/jpeg-9a/jcapistd.o \
	lib/jpeg-9a/jcarith.o \
	lib/jpeg-9a/jccoefct.o \
	lib/jpeg-9a/jccolor.o \
	lib/jpeg-9a/jcdctmgr.o \
	lib/jpeg-9a/jchuff.o \
	lib/jpeg-9a/jcinit.o \
	lib/jpeg-9a/jcmainct.o \
	lib/jpeg-9a/jcmarker.o \
	lib/jpeg-9a/jcmaster.o \
	lib/jpeg-9a/jcomapi.o \
	lib/jpeg-9a/jcparam.o \
	lib/jpeg-9a/jcprepct.o \
	lib/jpeg-9a/jcsample.o \
	lib/jpeg-9a/jctrans.o \
	lib/jpeg-9a/jdapimin.o \
	lib/jpeg-9a/jdapistd.o \
	lib/jpeg-9a/jdarith.o \
	lib/jpeg-9a/jdatadst.o \
	lib/jpeg-9a/jdatasrc.o \
	lib/jpeg-9a/jdcoefct.o \
	lib/jpeg-9a/jdcolor.o \
	lib/jpeg-9a/jddctmgr.o \
	lib/jpeg-9a/jdhuff.o \
	lib/jpeg-9a/jdinput.o \
	lib/jpeg-9a/jdmainct.o \
	lib/jpeg-9a/jdmarker.o \
	lib/jpeg-9a/jdmaster.o \
	lib/jpeg-9a/jdmerge.o \
	lib/jpeg-9a/jdpostct.o \
	lib/jpeg-9a/jdsample.o \
	lib/jpeg-9a/jdtrans.o \
	lib/jpeg-9a/jerror.o \
	lib/jpeg-9a/jfdctflt.o \
	lib/jpeg-9a/jfdctfst.o \
	lib/jpeg-9a/jfdctint.o \
	lib/jpeg-9a/jidctflt.o \
	lib/jpeg-9a/jidctfst.o \
	lib/jpeg-9a/jidctint.o \
	lib/jpeg-9a/jmemmgr.o \
	lib/jpeg-9a/jmemnobs.o \
	lib/jpeg-9a/jquant1.o \
	lib/jpeg-9a/jquant2.o \
	lib/jpeg-9a/jutils.o \
	lib/libpng/png.o \
	lib/libpng/pngerror.o \
	lib/libpng/pngget.o \
	lib/libpng/pngmem.o \
	lib/libpng/pngpread.o \
	lib/libpng/pngread.o \
	lib/libpng/pngrio.o \
	lib/libpng/pngrtran.o \
	lib/libpng/pngrutil.o \
	lib/libpng/pngset.o \
	lib/libpng/pngtrans.o \
	lib/libpng/pngwio.o \
	lib/libpng/pngwrite.o \
	lib/libpng/pngwtran.o \
	lib/libpng/pngwutil.o

rd_OBJS = \
	code/amigaos/amiga_modmark_begin.o \
	code/rd-vanilla/G2_API.o \
	code/rd-vanilla/G2_bolts.o \
	code/rd-vanilla/G2_bones.o \
	code/rd-vanilla/G2_misc.o \
	code/rd-vanilla/G2_surfaces.o \
	code/qcommon/matcomp.o \
	code/qcommon/q_shared.o \
	code/rd-vanilla/tr_arb.o \
	code/rd-vanilla/tr_backend.o \
	code/rd-vanilla/tr_bsp.o \
	code/rd-vanilla/tr_cmds.o \
	code/rd-vanilla/tr_curve.o \
	code/rd-vanilla/tr_draw.o \
	code/rd-vanilla/tr_ghoul2.o \
	code/rd-vanilla/tr_image.o \
	code/rd-vanilla/tr_init.o \
	code/rd-vanilla/tr_light.o \
	code/rd-vanilla/tr_main.o \
	code/rd-vanilla/tr_marks.o \
	code/rd-vanilla/tr_mesh.o \
	code/rd-vanilla/tr_model.o \
	code/rd-vanilla/tr_quicksprite.o \
	code/rd-vanilla/tr_scene.o \
	code/rd-vanilla/tr_shade.o \
	code/rd-vanilla/tr_shade_calc.o \
	code/rd-vanilla/tr_shader.o \
	code/rd-vanilla/tr_shadows.o \
	code/rd-vanilla/tr_skin.o \
	code/rd-vanilla/tr_sky.o \
	code/rd-vanilla/tr_stl.o \
	code/rd-vanilla/tr_subs.o \
	code/rd-vanilla/tr_surface.o \
	code/rd-vanilla/tr_surfacesprites.o \
	code/rd-vanilla/tr_world.o \
	code/rd-vanilla/tr_WorldEffects.o \
	code/rd-common/tr_font.o \
	code/rd-common/tr_image_load.o \
	code/rd-common/tr_image_jpg.o \
	code/rd-common/tr_image_tga.o \
	code/rd-common/tr_image_png.o \
	code/rd-common/tr_noise.o \
	shared/qcommon/q_color.o \
	shared/qcommon/q_math.o \
	shared/qcommon/q_string.o \
	shared/qcommon/safe/string.o \
	$(RDEXT_OBJS) \
	code/amigaos/amiga_modmark_end.o

game_OBJS = \
	code/amigaos/amiga_modmark_begin.o \
	code/game/AI_Animal.o \
	code/game/AI_AssassinDroid.o \
	code/game/AI_Atst.o \
	code/game/AI_BobaFett.o \
	code/game/AI_Civilian.o \
	code/game/AI_Default.o \
	code/game/AI_Droid.o \
	code/game/AI_GalakMech.o \
	code/game/AI_Grenadier.o \
	code/game/AI_HazardTrooper.o \
	code/game/AI_Howler.o \
	code/game/AI_ImperialProbe.o \
	code/game/AI_Interrogator.o \
	code/game/AI_Jedi.o \
	code/game/AI_Mark1.o \
	code/game/AI_Mark2.o \
	code/game/AI_MineMonster.o \
	code/game/AI_Rancor.o \
	code/game/AI_Remote.o \
	code/game/AI_RocketTrooper.o \
	code/game/AI_SaberDroid.o \
	code/game/AI_SandCreature.o \
	code/game/AI_Seeker.o \
	code/game/AI_Sentry.o \
	code/game/AI_Sniper.o \
	code/game/AI_Stormtrooper.o \
	code/game/AI_Tusken.o \
	code/game/AI_Utils.o \
	code/game/AI_Wampa.o \
	code/game/g_active.o \
	code/game/g_breakable.o \
	code/game/g_camera.o \
	code/game/g_client.o \
	code/game/g_cmds.o \
	code/game/g_combat.o \
	code/game/g_emplaced.o \
	code/game/g_functions.o \
	code/game/g_fx.o \
	code/game/g_inventory.o \
	code/game/g_itemLoad.o \
	code/game/g_items.o \
	code/game/g_main.o \
	code/game/g_mem.o \
	code/game/g_misc.o \
	code/game/g_misc_model.o \
	code/game/g_missile.o \
	code/game/g_mover.o \
	code/game/g_nav.o \
	code/game/g_navigator.o \
	code/game/g_navnew.o \
	code/game/g_object.o \
	code/game/g_objectives.o \
	code/game/g_rail.o \
	code/game/g_ref.o \
	code/game/g_roff.o \
	code/game/g_savegame.o \
	code/game/g_session.o \
	code/game/g_spawn.o \
	code/game/g_svcmds.o \
	code/game/g_target.o \
	code/game/G_Timer.o \
	code/game/g_trigger.o \
	code/game/g_turret.o \
	code/game/g_usable.o \
	code/game/g_utils.o \
	code/game/g_weapon.o \
	code/game/g_weaponLoad.o \
	code/game/genericparser2.o \
	code/game/NPC.o \
	code/game/NPC_behavior.o \
	code/game/NPC_combat.o \
	code/game/NPC_goal.o \
	code/game/NPC_misc.o \
	code/game/NPC_move.o \
	code/game/NPC_reactions.o \
	code/game/NPC_senses.o \
	code/game/NPC_sounds.o \
	code/game/NPC_spawn.o \
	code/game/NPC_stats.o \
	code/game/NPC_utils.o \
	code/game/wp_atst.o \
	code/game/wp_blaster_pistol.o \
	code/game/wp_blaster_rifle.o \
	code/game/wp_bot_laser.o \
	code/game/wp_bowcaster.o \
	code/game/wp_concussion.o \
	code/game/wp_demp2.o \
	code/game/wp_det_pack.o \
	code/game/wp_disruptor.o \
	code/game/wp_emplaced_gun.o \
	code/game/wp_flechette.o \
	code/game/wp_melee.o \
	code/game/wp_noghri_stick.o \
	code/game/wp_repeater.o \
	code/game/wp_rocket_launcher.o \
	code/game/wp_saber.o \
	code/game/wp_saberLoad.o \
	code/game/wp_stun_baton.o \
	code/game/wp_thermal.o \
	code/game/wp_trip_mine.o \
	code/game/wp_tusken.o \
	code/game/Q3_Interface.o \
	code/game/bg_misc.o \
	code/game/bg_pangles.o \
	code/game/bg_panimate.o \
	code/game/bg_pmove.o \
	code/game/bg_slidemove.o \
	code/game/AnimalNPC.o \
	code/game/bg_vehicleLoad.o \
	code/game/FighterNPC.o \
	code/game/g_vehicles.o \
	code/game/SpeederNPC.o \
	code/game/WalkerNPC.o \
	code/cgame/cg_camera.o \
	code/cgame/cg_consolecmds.o \
	code/cgame/cg_credits.o \
	code/cgame/cg_draw.o \
	code/cgame/cg_drawtools.o \
	code/cgame/cg_effects.o \
	code/cgame/cg_ents.o \
	code/cgame/cg_event.o \
	code/cgame/cg_headers.o \
	code/cgame/cg_info.o \
	code/cgame/cg_lights.o \
	code/cgame/cg_localents.o \
	code/cgame/cg_main.o \
	code/cgame/cg_marks.o \
	code/cgame/cg_players.o \
	code/cgame/cg_playerstate.o \
	code/cgame/cg_predict.o \
	code/cgame/cg_scoreboard.o \
	code/cgame/cg_servercmds.o \
	code/cgame/cg_snapshot.o \
	code/cgame/cg_syscalls.o \
	code/cgame/cg_text.o \
	code/cgame/cg_view.o \
	code/cgame/cg_weapons.o \
	code/cgame/FX_ATSTMain.o \
	code/cgame/FX_Blaster.o \
	code/cgame/FX_Bowcaster.o \
	code/cgame/FX_BryarPistol.o \
	code/cgame/FX_Concussion.o \
	code/cgame/FX_DEMP2.o \
	code/cgame/FX_Disruptor.o \
	code/cgame/FX_Emplaced.o \
	code/cgame/FX_Flechette.o \
	code/cgame/FX_HeavyRepeater.o \
	code/cgame/FX_NoghriShot.o \
	code/cgame/FX_RocketLauncher.o \
	code/cgame/FX_TuskenShot.o \
	code/cgame/FxPrimitives.o \
	code/cgame/FxScheduler.o \
	code/cgame/FxSystem.o \
	code/cgame/FxTemplate.o \
	code/cgame/FxUtil.o \
	code/ui/gameinfo.o \
	code/qcommon/tri_coll_test.o \
	code/qcommon/q_shared.o \
	shared/qcommon/safe/files.o \
	code/icarus/BlockStream.o \
	code/icarus/IcarusImplementation.o \
	code/icarus/Sequence.o \
	code/icarus/Sequencer.o \
	code/icarus/TaskManager.o \
	code/Ratl/ratl.o \
	code/Ravl/CBounds.o \
	code/Ravl/CVec.o \
	code/Rufl/hfile.o \
	code/Rufl/hstring.o \
	shared/qcommon/q_color.o \
	shared/qcommon/q_math.o \
	shared/qcommon/q_string.o \
	shared/qcommon/safe/string.o \
	code/amigaos/amiga_modmark_end.o

OS_OBJS = \
	$(GLIMP_OBJS) \
	code/amigaos/amiga_in.o \
	code/amigaos/amiga_layout.o \
	code/amigaos/amiga_exitlog.o \
	code/amigaos/amiga_libfix.o \
	code/amigaos/amiga_main.o \
	code/amigaos/amiga_snd.o \
	code/amigaos/amiga_time.o \
	code/amigaos/amiga_watchdog.o 	$(NC_OBJS)

###########################################################################

all: $(OBJDIR)/$(EXE)

ENGINE = $(addprefix $(OBJDIR)/engine/,$(ENGINE_OBJS))
OS     = $(addprefix $(OBJDIR)/os/,$(OS_OBJS)) $(NC_SUPPORT)
LIB    = $(addprefix $(OBJDIR)/lib/,$(LIB_OBJS))

$(OBJDIR)/engine/code/amigaos/amiga_layout.o: EXTRA_DEFS = -DAMIGA_LAYOUT_ENGINE

# The MP3 decoder (music and some sound effects, decoded while playing):
# -O3 makes it about 30 % faster on the A1200 (tests/mp3bench). Values stay
# in FPU registers longer, so a few samples differ by 1 (0.04 %, inaudible).
$(OBJDIR)/engine/code/mp3code/%.o: EXTRA_DEFS = -O3

# Replaces C library functions; see the comments in the file.
# Built without -malign-int: it shares no structures with the game, and
# gcc 6.5.0b crashes on stb_sprintf.h with -O2 and -malign-int together.
# -fexceptions: its qsort calls the game's comparators, and Com_Error throws
# through it (without unwind tables that ends in std::terminate).
$(OBJDIR)/os/code/amigaos/amiga_libfix.o: EXTRA_DEFS = -fno-builtin -fexceptions

$(OBJDIR)/engine/%.o: $(SRC)/%.c
	@mkdir -p $(dir $@)
	$(CC) $(GAME_CFLAGS) $(CONLY) $(ENGINE_DEFS) $(EXTRA_DEFS) -c $< -o $@

$(OBJDIR)/engine/%.o: $(SRC)/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(GAME_CFLAGS) $(CXXONLY) $(ENGINE_DEFS) $(EXTRA_DEFS) -c $< -o $@

$(OBJDIR)/os/%.o: $(SRC)/%.c
	@mkdir -p $(dir $@)
	$(CC) $(OS_CFLAGS) $(ENGINE_DEFS) $(EXTRA_DEFS) -c $< -o $@

# The nativecall build's 68k side (see NC above): the SDK's headers only here.
$(OBJDIR)/os/code/amigaos/nc/%.o: EXTRA_DEFS = -I$(NCSDK)/include -Inc
$(OBJDIR)/os/ncsupport.o: $(NCSDK)/lib68k/ncsupport.c
	@mkdir -p $(dir $@)
	$(CC) $(OS_CFLAGS) -I$(NCSDK)/include -c $< -o $@

$(OBJDIR)/os/%.o: $(SRC)/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(OS_CFLAGS) $(CXXONLY) $(ENGINE_DEFS) $(EXTRA_DEFS) -c $< -o $@

# The libraries share structures (z_stream, jpeg_decompress_struct, the png
# ones) with the engine and the renderer: same alignment as those.
# -fexceptions: libpng and libjpeg call the renderer's error callbacks, which
# end in Com_Error's throw.
$(OBJDIR)/lib/%.o: $(SRC)/%.c
	@mkdir -p $(dir $@)
	$(CC) $(GAME_CFLAGS) -fexceptions -w $(LIB_INCLUDES) -I$(SRC)/lib/minizip/include/minizip -I$(dir $<) $(EXTRA_DEFS) -c $< -o $@

# Compile only, for "make -k engine game rd" while porting.
engine: $(ENGINE) $(OS) $(LIB)
game: $(addprefix $(OBJDIR)/game/raw/,$(game_OBJS))
rd: $(addprefix $(OBJDIR)/rd/raw/,$(rd_OBJS))

# A module M (game, rd): compiled into $(OBJDIR)/M/raw, then every global it
# defines is mapped to M_<name> in $(OBJDIR)/M/ren: functions, data, and the
# weak definitions C++ emits for inline functions, templates and vtables
# (W/V), so the module never shares one with the engine that was compiled
# with different settings. Undefined references (the C and C++ libraries,
# zlib/jpeg/png, MiniGL, and what the Amiga files export to the renderer by
# name) are left alone; everything else reaches the engine through the
# import tables, as with a real DLL.
define MODULE
$(1)_RAW = $$(addprefix $$(OBJDIR)/$(1)/raw/,$$($(1)_OBJS))
$(1)_REN = $$(addprefix $$(OBJDIR)/$(1)/ren/,$$($(1)_OBJS))

$$(OBJDIR)/$(1)/raw/%.o: $$(SRC)/%.c
	@mkdir -p $$(dir $$@)
	$$(CC) $$(MOD_CFLAGS) $$(CONLY) $$($(1)_DEFS) $$(EXTRA_DEFS) -c $$< -o $$@

$$(OBJDIR)/$(1)/raw/%.o: $$(SRC)/%.cpp
	@mkdir -p $$(dir $$@)
	$$(CXX) $$(MOD_CFLAGS) $$(MOD_CXXFLAGS) $$(CXXONLY) $$($(1)_DEFS) $$(EXTRA_DEFS) -c $$< -o $$@

$$(OBJDIR)/$(1)/syms.txt: $$($(1)_RAW)
	$$(NM) -g --defined-only $$^ | awk '$$$$2 ~ /^[TDBRWV]$$$$/ { print $$$$3 " _$(1)_" substr($$$$3, 2) }' | sort -u > $$@

$$(OBJDIR)/$(1)/ren/%.o: $$(OBJDIR)/$(1)/raw/%.o $$(OBJDIR)/$(1)/syms.txt
	@mkdir -p $$(dir $$@)
	$$(OBJCOPY) --redefine-syms=$$(OBJDIR)/$(1)/syms.txt $$< $$@
endef

$(eval $(call MODULE,game))
$(eval $(call MODULE,rd))

# Every link gets the next build number (build_number.txt), compiled into
# amiga_build.c's version strings: the log's first line and Version show it.
BUILDFILE = build_number.txt

$(OBJDIR)/$(EXE): $(ENGINE) $(OS) $(LIB) $(rd_REN) $(game_REN) amiga_build.c
	@# tr: a Windows checkout gives the file a CR, which breaks the arithmetic
	@n=$$(( $$(tr -d '\r' < $(BUILDFILE) 2>/dev/null || echo 0) + 1 )); \
	echo $$n > $(BUILDFILE); \
	echo "*** $(EXE) build 0.1.$$n ***"; \
	$(CC) $(OS_CFLAGS) -DAMIGA_BUILD=$$n -c amiga_build.c -o $(OBJDIR)/amiga_build.o
	$(CXX) $(CPU) -noixemul -o $@.db $(ENGINE) $(OS) $(OBJDIR)/amiga_build.o $(rd_REN) $(game_REN) $(LIB) $(SWAPSTACK) $(LIBS)
	$(STRIP) --strip-unneeded --remove-section=.comment $@.db -o $@
	@# keep each build's symbols: watchdog reports from testers are offsets into it
	@mkdir -p symbols && cp $@.db symbols/$(EXE)-0.1.$$(cat $(BUILDFILE)).db
	@# and the test package gets every successful build, so it is never stale
	@if [ -d ../../../JA_Pistorm ]; then cp $@ ../../../JA_Pistorm/$(EXE) && echo "*** copied to JA_Pistorm/$(EXE) ***"; fi

# Standalone checks of the toolchain, to run on the Amiga.
tests: $(OBJDIR)/mathtest $(OBJDIR)/cxxtest $(OBJDIR)/timetest $(OBJDIR)/gladdtest $(OBJDIR)/stdiotest $(OBJDIR)/dltest

$(OBJDIR)/mathtest: tests/mathtest.c $(OBJDIR)/os/code/amigaos/amiga_libfix.o
	@mkdir -p $(dir $@)
	$(CC) $(GAME_CFLAGS) -o $@ $^ -lm

$(OBJDIR)/cxxtest: tests/cxxtest.cpp $(OBJDIR)/os/code/amigaos/amiga_libfix.o
	@mkdir -p $(dir $@)
	$(CXX) $(GAME_CFLAGS) -o $@ $^ -lm

# Which clock amiga_time.cpp picks, and what a read costs.
$(OBJDIR)/timetest: tests/timetest.cpp amiga_time.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(OS_CFLAGS) -o $@ $^ -lm

# libnix stdio: default buffer against 64 KB, with seeking back as the
# savegame reader does. With this toolchain the bigger buffer gains nothing.
$(OBJDIR)/stdiotest: tests/stdiotest.c amiga_time.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(OS_CFLAGS) -x c++ -o $@ tests/stdiotest.c -x none amiga_time.cpp -lm

# What minigl.library does with GL_ADD and the vertex colour on two textures.
$(OBJDIR)/gladdtest: tests/gladdtest.c
	@mkdir -p $(dir $@)
	$(CC) $(OS_CFLAGS) -o $@ $^ $(LIBS)

# MiniGL display list against vertex arrays (time and image).
$(OBJDIR)/dltest: tests/dltest.c
	@mkdir -p $(dir $@)
	$(CC) $(OS_CFLAGS) -o $@ $< $(LIBS)

# What a linked executable must not contain (soft-float code, libnix's float
# functions) and must contain (the modules' entry points): "./build.sh check".
check: $(OBJDIR)/$(EXE)
	sh tools/checkexe.sh $(OBJDIR)/$(EXE).db $(OBJDIR)

clean:
	rm -rf $(OBJDIR)

.PHONY: all clean tests engine game rd check
.SECONDARY:

# Header dependencies written by -MMD next to each object.
-include $(shell find $(OBJDIR) -name "*.d" 2>/dev/null)
