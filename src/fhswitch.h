#pragma once
#include <string.h>
/* switches in commands: 1 / 0 (what the help shows); on / off is understood too */
static int fh_is_on(const char *w) { return !strcmp(w, "1") || !_stricmp(w, "on"); }
static int fh_is_off(const char *w) { return !strcmp(w, "0") || !_stricmp(w, "off"); }
