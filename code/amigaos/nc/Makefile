# The native modules of the nativecall build (NC=1): ja.narm (the Pi), ja.nx64
# (the PC's x64 under WinUAE) and their C image build/native/ja_image.c, which
# carries both into the program. Made by the emu68-native-call SDK in its own
# Docker image (nativecall-sdk:1):
#
#     bash $(NC_SDK)/nc make narm          (from this directory)
#
# The 68k side (the kernels as fallback, the image, ncsupport.c) is compiled
# by ../Makefile with the game's own compiler.

MODULE  := ja
KERNELS := ja_kernels.c
NC_X64  := 1
NC_SDK  ?= ../../../../../NativeARM/emu68-native-call/sdk
include $(NC_SDK)/mk/nativecall.mk
