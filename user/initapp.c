/* /bin/init is a separate, smaller program: it never exits, so its RAM matters most. */
#include "pico.h"
const struct applet applets[] = { { "init", init_main, NULL }, { NULL, NULL, NULL } };
