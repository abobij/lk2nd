/* SPDX-License-Identifier: BSD-3-Clause */
#ifndef _DOOM_COMPAT_UNISTD_H_
#define _DOOM_COMPAT_UNISTD_H_

#include <sys/types.h>

static inline int access(const char *pathname, int mode) { (void)pathname; (void)mode; return -1; }
static inline int isatty(int fd) { (void)fd; return 0; }

#ifndef F_OK
#define F_OK 0
#define R_OK 4
#define W_OK 2
#define X_OK 1
#endif

#endif
