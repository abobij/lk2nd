/* SPDX-License-Identifier: BSD-3-Clause */
#ifndef _DOOM_COMPAT_DIRENT_H_
#define _DOOM_COMPAT_DIRENT_H_

typedef struct { int dummy; } DIR;
struct dirent { char d_name[256]; };

static inline DIR *opendir(const char *name) { (void)name; return 0; }
static inline struct dirent *readdir(DIR *dirp) { (void)dirp; return 0; }
static inline int closedir(DIR *dirp) { (void)dirp; return 0; }

#endif
