/* SPDX-License-Identifier: BSD-3-Clause */
#ifndef _DOOM_COMPAT_MATH_H_
#define _DOOM_COMPAT_MATH_H_

/* Doom only needs integer/fixed math; stubs if anything includes <math.h> */
static inline double fabs(double x) { return x < 0 ? -x : x; }

#endif
