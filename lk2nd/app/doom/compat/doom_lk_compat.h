/* SPDX-License-Identifier: BSD-3-Clause */
#ifndef _DOOM_LK_COMPAT_H_
#define _DOOM_LK_COMPAT_H_

#include <stddef.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdbool.h>
#include <sys/types.h>

/* Avoid conflict with LK's `typedef bool boolean` in include/sys/types.h */
#define boolean doom_boolean

/* Redirect Doom dynamic memory allocations to dedicated scratch-RAM pool */
void *doom_malloc(size_t size);
void *doom_calloc(size_t count, size_t size);
void *doom_realloc(void *ptr, size_t size);
void doom_free(void *ptr);

#define malloc(sz)        doom_malloc(sz)
#define calloc(cnt, sz)   doom_calloc(cnt, sz)
#define realloc(ptr, sz)  doom_realloc(ptr, sz)
#define free(ptr)         doom_free(ptr)

/* LK doesn't define these or defines incompatible FILE stubs */
void doom_exit(int status) __attribute__((noreturn));
#define exit(st) doom_exit(st)

int doom_abs(int x);
#define abs(x) doom_abs(x)

char *doom_strdup(const char *s);
#define strdup(s) doom_strdup(s)

int doom_strcasecmp(const char *s1, const char *s2);
#define strcasecmp(a, b) doom_strcasecmp(a, b)

int doom_system(const char *cmd);
#define system(cmd) doom_system(cmd)

int doom_vsnprintf(char *str, size_t size, const char *fmt, va_list ap);
int doom_snprintf(char *str, size_t size, const char *fmt, ...);
int doom_vsprintf(char *str, const char *fmt, va_list ap);
int doom_sprintf(char *str, const char *fmt, ...);

#define vsnprintf doom_vsnprintf
#define snprintf  doom_snprintf
#define vsprintf  doom_vsprintf
#define sprintf   doom_sprintf

#endif /* _DOOM_LK_COMPAT_H_ */
