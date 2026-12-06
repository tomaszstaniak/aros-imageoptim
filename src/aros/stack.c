/* Minimum stack for every ImageOptim tool. A Shell gives a program 40,960 bytes unless
 * Stack raised it; pngquant's quantizer overran that ("Stack extends out of range",
 * mainline x86_64, pool v1-1, 2026-12-04). Mainline start-up code honours __stack since
 * AROS PR #2150 (merged 2026-11-08): when the caller's stack is smaller it runs the
 * program on a new stack of this size on the same task. */
#include <exec/types.h>

ULONG __stack = 4 * 1024 * 1024;
