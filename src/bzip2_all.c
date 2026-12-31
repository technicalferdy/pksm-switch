/* bzip2, for scripts that carry compressed data. See third_party/bzip2/COPYING. */
#define BZ_NO_STDIO
#pragma GCC diagnostic ignored "-Wall"
#include "bzip2/blocksort.c"
#include "bzip2/huffman.c"
#include "bzip2/crctable.c"
#include "bzip2/randtable.c"
#include "bzip2/compress.c"
#include "bzip2/decompress.c"
#undef SET_BINARY_MODE
#include "bzip2/bzlib.c"
