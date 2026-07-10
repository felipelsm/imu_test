/*
 * POSIX stubs for Lua integration in Zephyr
 * 
 * This file provides minimal POSIX function stubs to satisfy
 * linker requirements when building Lua for embedded systems.
 */

#include <zephyr/kernel.h>
#include <time.h>
#include <errno.h>
#include <setjmp.h>

/* Define struct tms if not available */
#ifndef _SYS_TIMES_H
struct tms {
    clock_t tms_utime;  /* user time */
    clock_t tms_stime;  /* system time */
    clock_t tms_cutime; /* user time of children */
    clock_t tms_cstime; /* system time of children */
};
#endif

/* Stub for times() function - returns processor time */
clock_t _times(struct tms *buf)
{
    clock_t ticks = (clock_t)(k_uptime_get() * CLOCKS_PER_SEC / 1000);
    
    if (buf) {
        /* Use Zephyr's uptime as a simple approximation */
        buf->tms_utime = ticks;
        buf->tms_stime = 0;
        buf->tms_cutime = 0;
        buf->tms_cstime = 0;
    }
    return ticks;
}

/* Alternative names that might be expected */
clock_t times(struct tms *buf) __attribute__((weak, alias("_times")));

/* 
 * Minimal setjmp/longjmp implementation for ARM Cortex-M33
 * NOTE: This is a simplified version that may not restore all state.
 * Since we configure Lua to avoid using these, they should never be called.
 */

int _setjmp(jmp_buf env)
{
    (void)env;
    /* Should not be called if Lua is properly configured */
    printk("WARNING: _setjmp called - Lua error handling not properly disabled\n");
    return 0;
}

void _longjmp(jmp_buf env, int val)
{
    (void)env;
    (void)val;
    /* This should never be called with our configuration */
    printk("FATAL: _longjmp called - Lua error handling failure\n");
    k_panic();
}

/* Alternative names */
int setjmp(jmp_buf env) __attribute__((weak, alias("_setjmp")));
void longjmp(jmp_buf env, int val) __attribute__((weak, alias("_longjmp")));