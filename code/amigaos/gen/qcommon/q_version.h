/* AmigaOS build: what CMake generates from shared/qcommon/q_version.h.in.
   No git tag; the build number is in amiga_build.c. */
#define GIT_TAG "amigaos"
#define BUILD_PORTABLE

#if !defined(SOURCE_DATE)
#  define SOURCE_DATE __DATE__
#endif
