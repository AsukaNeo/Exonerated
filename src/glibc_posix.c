/*
 * Release builds only: keeps the download running on Linux systems older than
 * the one it was built on. glibc 2.38 renamed these functions for new builds;
 * here they go back to the names every 64-bit system has.
 */
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <sys/random.h>

#define HIDDEN __attribute__((visibility("hidden")))

#define STRTO(type, name)                                             \
    extern type old_##name(const char *, char **, int) __asm__(#name); \
    HIDDEN type __isoc23_##name(const char *s, char **end, int base)   \
    { return old_##name(s, end, base); }

STRTO(long, strtol)
STRTO(unsigned long, strtoul)
STRTO(long long, strtoll)
STRTO(unsigned long long, strtoull)

extern int old_vsscanf(const char *, const char *, va_list) __asm__("vsscanf");
extern int old_vfscanf(FILE *, const char *, va_list) __asm__("vfscanf");
HIDDEN int __isoc23_vsscanf(const char *s, const char *f, va_list a) { return old_vsscanf(s, f, a); }
HIDDEN int __isoc23_sscanf(const char *s, const char *f, ...)
{
    va_list a;
    int n;
    va_start(a, f);
    n = old_vsscanf(s, f, a);
    va_end(a);
    return n;
}
HIDDEN int __isoc23_fscanf(FILE *s, const char *f, ...)
{
    va_list a;
    int n;
    va_start(a, f);
    n = old_vfscanf(s, f, a);
    va_end(a);
    return n;
}

/* glibc 2.36; the C++ library's random_device asks for it. */
HIDDEN unsigned int arc4random(void)
{
    unsigned int v = 0;
    while (getrandom(&v, sizeof v, 0) != sizeof v) { }
    return v;
}

__asm__(".symver old_fmod,fmod@GLIBC_2.2.5");
extern double old_fmod(double, double);
HIDDEN double fmod(double x, double y) { return old_fmod(x, y); }

__asm__(".symver old_fmodf,fmodf@GLIBC_2.2.5");
extern float old_fmodf(float, float);
HIDDEN float fmodf(float x, float y) { return old_fmodf(x, y); }
