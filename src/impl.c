/* the one translation unit that holds miniaudio's implementation, with stb_vorbis for Ogg Vorbis */
#define STB_VORBIS_HEADER_ONLY
#include "../third_party/stb_vorbis.c"
#define MINIAUDIO_IMPLEMENTATION
#include "../third_party/miniaudio.h"
#undef STB_VORBIS_HEADER_ONLY
#include "../third_party/stb_vorbis.c"
