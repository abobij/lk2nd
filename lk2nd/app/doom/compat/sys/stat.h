/* SPDX-License-Identifier: BSD-3-Clause */
#ifndef _DOOM_COMPAT_SYS_STAT_H_
#define _DOOM_COMPAT_SYS_STAT_H_

#include <sys/types.h>

struct stat {
	unsigned long st_size;
	unsigned int st_mode;
};

static inline int mkdir(const char *path, ...) { (void)path; return 0; }
static inline int stat(const char *path, struct stat *buf) { (void)path; (void)buf; return -1; }

#endif
