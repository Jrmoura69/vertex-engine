/* Compila a implementacao do miniaudio uma unica vez.

   OGG: se External/stb/stb_vorbis.c existir, o CMake liga
   VERTEX_HAS_STB_VORBIS e o miniaudio passa a tocar .ogg. */
#ifdef VERTEX_HAS_STB_VORBIS
#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"
#endif

#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"

#ifdef VERTEX_HAS_STB_VORBIS
#undef STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"
#endif
