/*
 * Init/fini array runners for programs linked by our toolchain.
 *
 * The QNX SH start-up code (openqnx lib/c/startup/sh/crt1.S) calls _preinit_array,
 * _init_array and _fini_array with [start, end) bounds from the linker. In a QNX SDK they come
 * from the static part of the C library, which the car's libc.so.2 does not export, so every
 * program gets these. Shared modules for HmiMain must not have constructors at all (HmiMain does
 * not run them); elfcheck.py refuses them there.
 */
#include <stdlib.h>

typedef void (*crt_fn)(void);

static crt_fn *g_fini_first, *g_fini_last;

void _preinit_array(crt_fn *first, crt_fn *last)
{
	for (; first < last; first++)
		(*first)();
}

void _init_array(crt_fn *first, crt_fn *last)
{
	for (; first < last; first++)
		(*first)();
}

static void run_fini(void)
{
	while (g_fini_last > g_fini_first)
		(*--g_fini_last)();
}

void _fini_array(crt_fn *first, crt_fn *last)
{
	g_fini_first = first;
	g_fini_last = last;
	if (first < last)
		atexit(run_fini);
}
