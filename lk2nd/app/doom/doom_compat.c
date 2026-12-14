/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * Minimal libc / stdio / memory pool compatibility layer for DoomGeneric on LK.
 */

#include <debug.h>
#include <errno.h>
#include <printf.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <target.h>
#include <platform.h>

/* Avoid macro collisions inside the compat implementation itself */
#define DOOM_POOL_OFFSET (64U * 1024U * 1024U)
#define DOOM_POOL_SIZE   (64U * 1024U * 1024U)
#define DOOM_ALIGN       64U
#define DOOM_BLK_MAGIC   0x444F4D42U /* "DOMB" */

struct doom_blk {
	uint32_t magic;
	uint32_t size; /* payload size */
	uint32_t used;
	uint32_t pad;
	struct doom_blk *next;
	struct doom_blk *prev;
	uint32_t pad2[10]; /* pad struct to 64 bytes for DMA alignment */
	uint8_t data[];
};

static struct doom_blk *pool_head;

static void doom_pool_init(void)
{
	uintptr_t base;

	if (pool_head)
		return;

	base = (uintptr_t)target_get_scratch_address() + DOOM_POOL_OFFSET;
	pool_head = (struct doom_blk *)base;
	pool_head->magic = DOOM_BLK_MAGIC;
	pool_head->size = DOOM_POOL_SIZE - sizeof(struct doom_blk);
	pool_head->used = 0;
	pool_head->pad = 0;
	pool_head->next = NULL;
	pool_head->prev = NULL;
}

void doom_pool_reset(void)
{
	pool_head = NULL;
	doom_pool_init();
}

static size_t align_up(size_t n)
{
	return (n + (DOOM_ALIGN - 1)) & ~(size_t)(DOOM_ALIGN - 1);
}

void *doom_malloc(size_t size)
{
	struct doom_blk *blk, *rem;
	size_t aligned;

	if (!size)
		size = DOOM_ALIGN;
	aligned = align_up(size);

	doom_pool_init();

	for (blk = pool_head; blk; blk = blk->next) {
		if (!blk->used && blk->size >= aligned) {
			if (blk->size >= aligned + sizeof(struct doom_blk) + DOOM_ALIGN) {
				rem = (struct doom_blk *)(blk->data + aligned);
				rem->magic = DOOM_BLK_MAGIC;
				rem->size = blk->size - aligned - sizeof(struct doom_blk);
				rem->used = 0;
				rem->pad = 0;
				rem->next = blk->next;
				rem->prev = blk;
				if (blk->next)
					blk->next->prev = rem;
				blk->next = rem;
				blk->size = aligned;
			}
			blk->used = 1;
			return blk->data;
		}
	}

	dprintf(CRITICAL, "doom_malloc(%u) failed!\n", (unsigned)size);
	return NULL;
}

void *doom_calloc(size_t count, size_t size)
{
	size_t total = count * size;
	void *p = doom_malloc(total);

	if (p)
		memset(p, 0, total);
	return p;
}

void doom_free(void *ptr)
{
	struct doom_blk *blk, *next, *prev;

	if (!ptr)
		return;

	blk = (struct doom_blk *)((uint8_t *)ptr - sizeof(struct doom_blk));
	if (blk->magic != DOOM_BLK_MAGIC) {
		dprintf(CRITICAL, "doom_free: bad magic on %p\n", ptr);
		return;
	}
	blk->used = 0;

	/* Coalesce with next */
	next = blk->next;
	if (next && !next->used) {
		blk->size += sizeof(struct doom_blk) + next->size;
		blk->next = next->next;
		if (next->next)
			next->next->prev = blk;
	}

	/* Coalesce with prev */
	prev = blk->prev;
	if (prev && !prev->used) {
		prev->size += sizeof(struct doom_blk) + blk->size;
		prev->next = blk->next;
		if (blk->next)
			blk->next->prev = prev;
	}
}

void *doom_realloc(void *ptr, size_t size)
{
	struct doom_blk *blk;
	void *new_ptr;
	size_t copy_sz;

	if (!ptr)
		return doom_malloc(size);
	if (!size) {
		doom_free(ptr);
		return NULL;
	}

	blk = (struct doom_blk *)((uint8_t *)ptr - sizeof(struct doom_blk));
	if (blk->magic != DOOM_BLK_MAGIC)
		return NULL;

	if (blk->size >= size)
		return ptr;

	new_ptr = doom_malloc(size);
	if (!new_ptr)
		return NULL;

	copy_sz = blk->size < size ? blk->size : size;
	memcpy(new_ptr, ptr, copy_sz);
	doom_free(ptr);
	return new_ptr;
}

/* --- Simple string/stdlib helpers --- */

int doom_abs(int x)
{
	return x < 0 ? -x : x;
}

char *doom_strdup(const char *s)
{
	size_t len;
	char *copy;

	if (!s)
		return NULL;
	len = strlen(s) + 1;
	copy = doom_malloc(len);
	if (copy)
		memcpy(copy, s, len);
	return copy;
}

static char ascii_tolower(char c)
{
	if (c >= 'A' && c <= 'Z')
		return c + ('a' - 'A');
	return c;
}

int doom_strcasecmp(const char *s1, const char *s2)
{
	unsigned char c1, c2;

	do {
		c1 = (unsigned char)ascii_tolower(*s1++);
		c2 = (unsigned char)ascii_tolower(*s2++);
		if (c1 != c2)
			return c1 - c2;
	} while (c1 != '\0');
	return 0;
}

void doom_exit(int status)
{
	extern void fbcon_putc(char c, int y_start);
	extern void fbcon_flush(void);
	extern bool lk2nd_keys_pressed(uint32_t keycode);
	extern void thread_sleep(unsigned msecs);
	char msg[64];
	const char *p = msg;

	snprintf(msg, sizeof(msg), "\nDOOM EXIT (%d). Press POWER to reboot...\n", status);
	dprintf(CRITICAL, "%s", msg);
	while (*p)
		fbcon_putc(*p++, 0);
	fbcon_flush();

	while (lk2nd_keys_pressed(116)) /* KEY_POWER */
		thread_sleep(10);
	while (!lk2nd_keys_pressed(116))
		thread_sleep(10);

	reboot_device(0x77665500); /* FASTBOOT_MODE */
	for (;;)
		;
}

int doom_system(const char *cmd)
{
	(void)cmd;
	return -1;
}

int doom_vsnprintf(char *str, size_t size, const char *fmt, va_list ap)
{
	size_t pos = 0;

	#define OUT_CH(c) do { \
		if (size && pos + 1 < size) \
			str[pos] = (c); \
		pos++; \
	} while (0)

	while (*fmt) {
		if (*fmt != '%') {
			OUT_CH(*fmt++);
			continue;
		}
		fmt++;
		if (*fmt == '%') {
			OUT_CH('%');
			fmt++;
			continue;
		}

		bool left = false, plus = false, space = false, zero = false;
		while (*fmt == '-' || *fmt == '+' || *fmt == ' ' || *fmt == '0' || *fmt == '#') {
			if (*fmt == '-') left = true;
			else if (*fmt == '+') plus = true;
			else if (*fmt == ' ') space = true;
			else if (*fmt == '0') zero = true;
			fmt++;
		}

		int width = 0;
		if (*fmt == '*') {
			width = va_arg(ap, int);
			if (width < 0) { left = true; width = -width; }
			fmt++;
		} else {
			while (*fmt >= '0' && *fmt <= '9')
				width = width * 10 + (*fmt++ - '0');
		}

		int prec = -1;
		if (*fmt == '.') {
			fmt++;
			prec = 0;
			if (*fmt == '*') {
				prec = va_arg(ap, int);
				fmt++;
			} else {
				while (*fmt >= '0' && *fmt <= '9')
					prec = prec * 10 + (*fmt++ - '0');
			}
		}

		int lcount = 0;
		while (*fmt == 'l') { lcount++; fmt++; }
		if (*fmt == 'z' || *fmt == 't') { lcount = 1; fmt++; }

		char spec = *fmt ? *fmt++ : '\0';
		if (spec == 's') {
			const char *s = va_arg(ap, const char *);
			int slen, pad, i;
			if (!s) s = "(null)";
			slen = (int)strlen(s);
			if (prec >= 0 && prec < slen) slen = prec;
			pad = width > slen ? width - slen : 0;
			if (!left) for (i = 0; i < pad; i++) OUT_CH(' ');
			for (i = 0; i < slen; i++) OUT_CH(s[i]);
			if (left) for (i = 0; i < pad; i++) OUT_CH(' ');
		} else if (spec == 'c') {
			char c = (char)va_arg(ap, int);
			int pad = width > 1 ? width - 1 : 0, i;
			if (!left) for (i = 0; i < pad; i++) OUT_CH(' ');
			OUT_CH(c);
			if (left) for (i = 0; i < pad; i++) OUT_CH(' ');
		} else if (spec == 'd' || spec == 'i' || spec == 'u' ||
			   spec == 'x' || spec == 'X' || spec == 'p' || spec == 'o') {
			unsigned long long uval;
			bool neg = false;
			int base = (spec == 'x' || spec == 'X' || spec == 'p') ? 16 : (spec == 'o' ? 8 : 10);
			const char *digits = (spec == 'X') ? "0123456789ABCDEF" : "0123456789abcdef";
			char num[32];
			int nlen = 0, zpad, spad, i;
			char signch = 0;

			if (spec == 'p') {
				uval = (unsigned long long)(uintptr_t)va_arg(ap, void *);
				if (prec < 0) prec = (int)(sizeof(void *) * 2);
			} else if (spec == 'd' || spec == 'i') {
				long long sval = (lcount >= 2) ? va_arg(ap, long long) :
						 (lcount == 1) ? (long long)va_arg(ap, long) :
								 (long long)va_arg(ap, int);
				if (sval < 0) {
					neg = true;
					uval = (unsigned long long)(-sval);
				} else {
					uval = (unsigned long long)sval;
				}
			} else {
				uval = (lcount >= 2) ? va_arg(ap, unsigned long long) :
				       (lcount == 1) ? (unsigned long long)va_arg(ap, unsigned long) :
						       (unsigned long long)va_arg(ap, unsigned int);
			}

			if (uval == 0) {
				if (prec != 0) num[nlen++] = '0';
			} else {
				while (uval) {
					num[nlen++] = digits[uval % (unsigned)base];
					uval /= (unsigned)base;
				}
			}

			if (neg) signch = '-';
			else if (plus) signch = '+';
			else if (space) signch = ' ';

			zpad = (prec > nlen) ? (prec - nlen) : 0;
			if (prec < 0 && zero && !left && width > nlen + (signch ? 1 : 0))
				zpad = width - nlen - (signch ? 1 : 0);
			spad = width - nlen - zpad - (signch ? 1 : 0);
			if (spad < 0) spad = 0;

			if (!left) for (i = 0; i < spad; i++) OUT_CH(' ');
			if (signch) OUT_CH(signch);
			for (i = 0; i < zpad; i++) OUT_CH('0');
			for (i = nlen - 1; i >= 0; i--) OUT_CH(num[i]);
			if (left) for (i = 0; i < spad; i++) OUT_CH(' ');
		} else if (spec) {
			OUT_CH(spec);
		}
	}

	if (size)
		str[pos < size ? pos : size - 1] = '\0';
	#undef OUT_CH
	return (int)pos;
}

int doom_snprintf(char *str, size_t size, const char *fmt, ...)
{
	va_list ap;
	int ret;

	va_start(ap, fmt);
	ret = doom_vsnprintf(str, size, fmt, ap);
	va_end(ap);
	return ret;
}

int doom_vsprintf(char *str, const char *fmt, va_list ap)
{
	return doom_vsnprintf(str, 0x7fffffffU, fmt, ap);
}

int doom_sprintf(char *str, const char *fmt, ...)
{
	va_list ap;
	int ret;

	va_start(ap, fmt);
	ret = doom_vsnprintf(str, 0x7fffffffU, fmt, ap);
	va_end(ap);
	return ret;
}

static long doom_parse_long(const char *s, char **endptr, int base)
{
	long val = 0;
	bool neg = false;

	while (*s == ' ' || *s == '\t' || *s == '\n')
		s++;
	if (*s == '-') {
		neg = true;
		s++;
	} else if (*s == '+') {
		s++;
	}
	if (base == 0) {
		if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
			base = 16;
			s += 2;
		} else if (s[0] == '0') {
			base = 8;
			s++;
		} else {
			base = 10;
		}
	} else if (base == 16 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
		s += 2;
	}

	const char *start = s;
	while (*s) {
		int d = -1;
		if (*s >= '0' && *s <= '9')
			d = *s - '0';
		else if (*s >= 'a' && *s <= 'f')
			d = *s - 'a' + 10;
		else if (*s >= 'A' && *s <= 'F')
			d = *s - 'A' + 10;
		if (d < 0 || d >= base)
			break;
		val = val * base + d;
		s++;
	}
	if (endptr)
		*endptr = (char *)(s == start ? start : s);
	return neg ? -val : val;
}

int sscanf(const char *str, const char *fmt, ...)
{
	va_list ap;
	int matched = 0;

	if (!str || !fmt)
		return 0;

	va_start(ap, fmt);
	while (*fmt) {
		if (*fmt == ' ' || *fmt == '\t' || *fmt == '\n') {
			while (*str == ' ' || *str == '\t' || *str == '\n')
				str++;
			fmt++;
			continue;
		}
		if (*fmt != '%') {
			if (*str != *fmt)
				break;
			str++;
			fmt++;
			continue;
		}
		fmt++;
		if (*fmt == 'd' || *fmt == 'i' || *fmt == 'u' || *fmt == 'x' || *fmt == 'X') {
			char *end = NULL;
			int base = (*fmt == 'x' || *fmt == 'X') ? 16 : (*fmt == 'i' ? 0 : 10);
			long val = doom_parse_long(str, &end, base);
			if (end == str)
				break;
			if (*fmt == 'u') {
				unsigned int *p = va_arg(ap, unsigned int *);
				*p = (unsigned int)val;
			} else {
				int *p = va_arg(ap, int *);
				*p = (int)val;
			}
			str = end;
			fmt++;
			matched++;
		} else if (*fmt == 's') {
			char *dst = va_arg(ap, char *);
			while (*str == ' ' || *str == '\t')
				str++;
			if (!*str)
				break;
			while (*str && *str != ' ' && *str != '\t' && *str != '\n')
				*dst++ = *str++;
			*dst = '\0';
			fmt++;
			matched++;
		} else {
			break;
		}
	}
	va_end(ap);
	return matched;
}

/* --- Minimal in-memory stdio VFS --- */

#define DOOM_MAX_VFILES 16

struct doom_vfile {
	char name[64];
	uint8_t *data;
	size_t size;
	size_t cap;
	bool writable;
	bool owned;
	bool active;
};

struct doom_file {
	struct doom_vfile *vf;
	size_t pos;
	bool is_std;
	bool eof;
};

static struct doom_file std_in_f  = { .is_std = true };
static struct doom_file std_out_f = { .is_std = true };
static struct doom_file std_err_f = { .is_std = true };

struct doom_file *doom_stdin  = &std_in_f;
struct doom_file *doom_stdout = &std_out_f;
struct doom_file *doom_stderr = &std_err_f;

static struct doom_vfile vfiles[DOOM_MAX_VFILES];

static const char *path_basename(const char *path)
{
	const char *p = strrchr(path, '/');
	return p ? p + 1 : path;
}

void doom_vfs_reset(void)
{
	unsigned int i;

	for (i = 0; i < DOOM_MAX_VFILES; i++) {
		vfiles[i].active = false;
		vfiles[i].data = NULL;
		vfiles[i].size = 0;
		vfiles[i].cap = 0;
		vfiles[i].owned = false;
	}
}

void doom_vfs_register_ro(const char *name, const void *data, size_t size)
{
	unsigned int i;

	for (i = 0; i < DOOM_MAX_VFILES; i++) {
		if (!vfiles[i].active) {
			strlcpy(vfiles[i].name, path_basename(name), sizeof(vfiles[i].name));
			vfiles[i].data = (uint8_t *)data;
			vfiles[i].size = size;
			vfiles[i].cap = size;
			vfiles[i].writable = false;
			vfiles[i].owned = false;
			vfiles[i].active = true;
			return;
		}
	}
}

static struct doom_vfile *vfs_find(const char *path)
{
	const char *base = path_basename(path);
	unsigned int i;

	for (i = 0; i < DOOM_MAX_VFILES; i++) {
		if (vfiles[i].active && !doom_strcasecmp(vfiles[i].name, base))
			return &vfiles[i];
	}
	return NULL;
}

struct doom_file *doom_fopen(const char *path, const char *mode)
{
	struct doom_vfile *vf;
	struct doom_file *fp;
	bool write_mode;
	unsigned int i;

	if (!path || !mode)
		return NULL;

	write_mode = (strchr(mode, 'w') != NULL || strchr(mode, 'a') != NULL);
	vf = vfs_find(path);

	if (write_mode) {
		if (!vf) {
			for (i = 0; i < DOOM_MAX_VFILES; i++) {
				if (!vfiles[i].active) {
					vf = &vfiles[i];
					strlcpy(vf->name, path_basename(path), sizeof(vf->name));
					vf->cap = 64 * 1024;
					vf->data = doom_malloc(vf->cap);
					if (!vf->data)
						return NULL;
					vf->size = 0;
					vf->writable = true;
					vf->owned = true;
					vf->active = true;
					break;
				}
			}
		} else if (!vf->writable) {
			return NULL;
		} else if (strchr(mode, 'w')) {
			vf->size = 0;
		}
	}

	if (!vf)
		return NULL;

	fp = doom_malloc(sizeof(*fp));
	if (!fp)
		return NULL;

	fp->vf = vf;
	fp->pos = (write_mode && strchr(mode, 'a')) ? vf->size : 0;
	fp->is_std = false;
	fp->eof = false;
	return fp;
}

int doom_fclose(struct doom_file *fp)
{
	if (!fp || fp->is_std)
		return 0;
	doom_free(fp);
	return 0;
}

size_t doom_fread(void *ptr, size_t size, size_t nmemb, struct doom_file *fp)
{
	size_t total, avail, items;

	if (!fp || fp->is_std || !fp->vf || size == 0 || nmemb == 0)
		return 0;

	if (fp->pos >= fp->vf->size) {
		fp->eof = true;
		return 0;
	}

	avail = fp->vf->size - fp->pos;
	total = size * nmemb;
	if (total > avail) {
		items = avail / size;
		total = items * size;
		fp->eof = true;
	} else {
		items = nmemb;
	}

	if (total > 0) {
		memcpy(ptr, fp->vf->data + fp->pos, total);
		fp->pos += total;
	}
	return items;
}

static bool doom_fbcon_log = true;

void doom_set_fbcon_log(bool en)
{
	doom_fbcon_log = en;
}

static void doom_log_str(const char *s, size_t len)
{
	extern void fbcon_putc(char c, int y_start);
	extern void fbcon_flush(void);
	size_t i;

	dprintf(INFO, "%.*s", (int)len, s);
	if (doom_fbcon_log) {
		for (i = 0; i < len; i++)
			fbcon_putc(s[i], 0);
		fbcon_flush();
	}
}

size_t doom_fwrite(const void *ptr, size_t size, size_t nmemb, struct doom_file *fp)
{
	size_t total, needed;
	uint8_t *new_buf;

	if (!fp || size == 0 || nmemb == 0)
		return 0;

	if (fp->is_std) {
		doom_log_str((const char *)ptr, size * nmemb);
		return nmemb;
	}

	if (!fp->vf || !fp->vf->writable)
		return 0;

	total = size * nmemb;
	needed = fp->pos + total;
	if (needed > fp->vf->cap) {
		size_t new_cap = fp->vf->cap * 2;
		if (new_cap < needed)
			new_cap = needed + 4096;
		new_buf = doom_realloc(fp->vf->data, new_cap);
		if (!new_buf)
			return 0;
		fp->vf->data = new_buf;
		fp->vf->cap = new_cap;
	}

	memcpy(fp->vf->data + fp->pos, ptr, total);
	fp->pos += total;
	if (fp->pos > fp->vf->size)
		fp->vf->size = fp->pos;

	return nmemb;
}

int doom_fseek(struct doom_file *fp, long offset, int whence)
{
	long new_pos;

	if (!fp || fp->is_std || !fp->vf)
		return -1;

	switch (whence) {
	case 0: /* SEEK_SET */
		new_pos = offset;
		break;
	case 1: /* SEEK_CUR */
		new_pos = (long)fp->pos + offset;
		break;
	case 2: /* SEEK_END */
		new_pos = (long)fp->vf->size + offset;
		break;
	default:
		return -1;
	}

	if (new_pos < 0)
		return -1;

	fp->pos = (size_t)new_pos;
	fp->eof = false;
	return 0;
}

long doom_ftell(struct doom_file *fp)
{
	if (!fp || fp->is_std || !fp->vf)
		return -1;
	return (long)fp->pos;
}

int doom_fflush(struct doom_file *fp)
{
	(void)fp;
	return 0;
}

int doom_feof(struct doom_file *fp)
{
	return fp ? fp->eof : 1;
}

int doom_ferror(struct doom_file *fp)
{
	(void)fp;
	return 0;
}

int doom_fgetc(struct doom_file *fp)
{
	unsigned char c;

	if (doom_fread(&c, 1, 1, fp) != 1)
		return -1;
	return c;
}

char *doom_fgets(char *s, int size, struct doom_file *fp)
{
	int i = 0;
	int c;

	if (!s || size <= 0 || !fp)
		return NULL;

	while (i < size - 1) {
		c = doom_fgetc(fp);
		if (c < 0) {
			if (i == 0)
				return NULL;
			break;
		}
		s[i++] = (char)c;
		if (c == '\n')
			break;
	}
	s[i] = '\0';
	return s;
}

int doom_fputc(int c, struct doom_file *fp)
{
	unsigned char ch = (unsigned char)c;

	if (fp && fp->is_std) {
		doom_log_str((const char *)&ch, 1);
		return ch;
	}
	return (doom_fwrite(&ch, 1, 1, fp) == 1) ? ch : -1;
}

int doom_fputs(const char *s, struct doom_file *fp)
{
	size_t len = strlen(s);

	if (fp && fp->is_std) {
		doom_log_str(s, len);
		return 0;
	}
	return (doom_fwrite(s, 1, len, fp) == len) ? 0 : -1;
}

int doom_vfprintf(struct doom_file *fp, const char *fmt, va_list ap)
{
	char buf[512];
	int len;

	len = doom_vsnprintf(buf, sizeof(buf), fmt, ap);
	if (len <= 0)
		return len;
	if ((size_t)len >= sizeof(buf))
		len = sizeof(buf) - 1;

	if (!fp || fp->is_std) {
		doom_log_str(buf, (size_t)len);
		return len;
	}
	return (int)doom_fwrite(buf, 1, (size_t)len, fp);
}

int doom_fprintf(struct doom_file *fp, const char *fmt, ...)
{
	va_list ap;
	int ret;

	va_start(ap, fmt);
	ret = doom_vfprintf(fp, fmt, ap);
	va_end(ap);
	return ret;
}

int doom_putchar(int c)
{
	return doom_fputc(c, doom_stdout);
}

int doom_puts(const char *s)
{
	doom_log_str(s, strlen(s));
	doom_log_str("\n", 1);
	return 0;
}

int doom_remove(const char *pathname)
{
	struct doom_vfile *vf = vfs_find(pathname);
	if (!vf || !vf->writable)
		return -1;
	vf->active = false;
	return 0;
}

int doom_rename(const char *oldpath, const char *newpath)
{
	struct doom_vfile *vf = vfs_find(oldpath);
	if (!vf || !vf->writable)
		return -1;
	strlcpy(vf->name, path_basename(newpath), sizeof(vf->name));
	return 0;
}
