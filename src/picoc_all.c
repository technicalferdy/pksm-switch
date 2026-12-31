/* PKSM's version of the picoc C interpreter, which runs its scripts. See third_party/picoc/LICENSE. */
#define UNIX_HOST
#define _GNU_SOURCE
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wformat-security"
#include <stdio.h>
extern FILE* PicocOutput; /* where a script's own messages go, in place of a console */
extern volatile int PicocStop;
#include "picoc/clibrary.c"
#include "picoc/expression.c"
#include "picoc/heap.c"
#include "picoc/include.c"
#include "picoc/lex.c"
#include "picoc/parse.c"
#define gEnableDebugger gEnableDebugger1
#include "picoc/platform.c"
#undef gEnableDebugger
#include "picoc/table.c"
#include "picoc/type.c"
#include "picoc/variable.c"
#include "picoc/lib_ctype.c"
#include "picoc/lib_errno.c"
#include "picoc/lib_math.c"
#include "picoc/lib_stdbool.c"
#include "picoc/lib_stdio.c"
#include "picoc/lib_stdlib.c"
#include "picoc/lib_string.c"
#include "picoc/lib_time.c"
#include "picoc/lib_unistd.c"
#include "picoc/library_pksm.c"
#define gEnableDebugger gEnableDebugger2
#include "picoc/platform_pksm.c"
