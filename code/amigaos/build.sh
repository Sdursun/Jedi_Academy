#!/bin/sh
# Builds the AmigaOS 3.x single player executable in the sacredbanana Docker
# image (bebbo's m68k-amigaos-gcc). Run from anywhere; extra arguments go
# to make, e.g. "./build.sh clean", "./build.sh -j8" or, for the Vulkan
# build (jasp_vk), "./build.sh VULKAN=1 -j8".
#
# The whole project is mounted, not just the OpenJK tree: the MiniGL SDK
# (PiStorm3D/SDK) and the test package (JA_Pistorm) are beside it.
#
# MSYS_NO_PATHCONV stops Git Bash on Windows from rewriting the paths.

IMAGE=${IMAGE:-sacredbanana/amiga-compiler:m68k-amigaos}
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)

# The Vulkan build ("./build.sh VULKAN=1") needs QuarkTex NG's vulkan-sdk,
# which is not part of this project: VULKAN_SDK, or the Quartex project
# beside this one.
VULKAN_SDK=${VULKAN_SDK:-$ROOT/../Quartex/build/vulkan-sdk}
SDKMOUNT=
if [ -d "$VULKAN_SDK" ]; then
	SDKMOUNT="$(cd "$VULKAN_SDK" && pwd):/vulkan-sdk:ro"
fi

# The nativecall build ("./build.sh NC=1"): the SDK of the NativeARM project
# beside this one (NC_SDK), mounted at /nc-sdk; its native modules are made
# first, in the SDK's own Docker image (nc/Makefile).
NC_SDK=${NC_SDK:-$ROOT/../NativeARM/emu68-native-call/sdk}
NCMOUNT=
case " $* " in
*" NC=1 "*)
	[ -d "$NC_SDK" ] || { echo "build.sh: no nativecall SDK at $NC_SDK" >&2; exit 1; }
	NCMOUNT="$(cd "$NC_SDK" && pwd):/nc-sdk:ro"
	(cd "$(dirname "$0")/nc" && bash "$NC_SDK/nc" make narm) || exit 1
	;;
esac

MSYS_NO_PATHCONV=1 exec docker run --rm -v "$ROOT:/src" ${SDKMOUNT:+-v "$SDKMOUNT"} ${NCMOUNT:+-v "$NCMOUNT"} -w /src/openjk/code/amigaos "$IMAGE" make "$@"
