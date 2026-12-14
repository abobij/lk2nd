/* SPDX-License-Identifier: BSD-3-Clause */
#ifndef _DOOM_COMPAT_STDIO_H_
#define _DOOM_COMPAT_STDIO_H_

#include <stdarg.h>
#include <stddef.h>
#include <debug.h>
#include <printf.h>

typedef struct doom_file DOOM_FILE;
#define FILE DOOM_FILE

extern DOOM_FILE *doom_stdin;
extern DOOM_FILE *doom_stdout;
extern DOOM_FILE *doom_stderr;

#define stdin  doom_stdin
#define stdout doom_stdout
#define stderr doom_stderr

#ifndef EOF
#define EOF (-1)
#endif

#ifndef SEEK_SET
#define SEEK_SET 0
#endif
#ifndef SEEK_CUR
#define SEEK_CUR 1
#endif
#ifndef SEEK_END
#define SEEK_END 2
#endif

DOOM_FILE *doom_fopen(const char *path, const char *mode);
int doom_fclose(DOOM_FILE *fp);
size_t doom_fread(void *ptr, size_t size, size_t nmemb, DOOM_FILE *fp);
size_t doom_fwrite(const void *ptr, size_t size, size_t nmemb, DOOM_FILE *fp);
int doom_fseek(DOOM_FILE *fp, long offset, int whence);
long doom_ftell(DOOM_FILE *fp);
int doom_fflush(DOOM_FILE *fp);
int doom_feof(DOOM_FILE *fp);
int doom_ferror(DOOM_FILE *fp);
int doom_fgetc(DOOM_FILE *fp);
char *doom_fgets(char *s, int size, DOOM_FILE *fp);
int doom_fputc(int c, DOOM_FILE *fp);
int doom_fputs(const char *s, DOOM_FILE *fp);
int doom_fprintf(DOOM_FILE *fp, const char *fmt, ...);
int doom_vfprintf(DOOM_FILE *fp, const char *fmt, va_list ap);
int doom_putchar(int c);
int doom_puts(const char *s);
int doom_remove(const char *pathname);
int doom_rename(const char *oldpath, const char *newpath);
int sscanf(const char *str, const char *format, ...);

#define fopen   doom_fopen
#define fclose  doom_fclose
#define fread   doom_fread
#define fwrite  doom_fwrite
#define fseek   doom_fseek
#define ftell   doom_ftell
#define fflush  doom_fflush
#define feof    doom_feof
#define ferror  doom_ferror
#define fgetc   doom_fgetc
#define getc    doom_fgetc
#define fgets   doom_fgets
#define fputc   doom_fputc
#define putc    doom_fputc
#define fputs   doom_fputs
#define fprintf doom_fprintf
#define vfprintf doom_vfprintf
#define putchar doom_putchar
#define puts    doom_puts
#define remove  doom_remove
#define rename  doom_rename

#endif /* _DOOM_COMPAT_STDIO_H_ */
