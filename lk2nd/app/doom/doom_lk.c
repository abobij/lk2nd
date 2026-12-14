/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * DoomGeneric platform backend for lk2nd / lk1st (HP Pro x3 RAPTOR).
 */

#include <debug.h>
#include <dev/fbcon.h>
#include <dev/keys.h>
#include <fastboot.h>
#include <kernel/thread.h>
#include <lib/bio.h>
#include <lib/fs.h>
#include <partition_parser.h>
#include <mmc.h>
#include <platform.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>
#include <target.h>

#include <lk2nd/hw/bdev.h>
#include <lk2nd/device/keys.h>

enum {
	LK_KEY_POWER = KEY_POWER,
	LK_KEY_VOLUMEUP = KEY_VOLUMEUP,
	LK_KEY_VOLUMEDOWN = KEY_VOLUMEDOWN,
};

#undef KEY_F1
#undef KEY_F2
#undef KEY_F3
#undef KEY_F4
#undef KEY_F5
#undef KEY_F6
#undef KEY_F7
#undef KEY_F8
#undef KEY_F9
#undef KEY_F10
#undef KEY_F11
#undef KEY_F12
#undef KEY_HOME

#include "doomgeneric.h"
#include "doomkeys.h"

void lk2nd_doom_run(const void *wad_data, unsigned int wad_size);
volatile bool lk2nd_doom_active;

/* From doomstat.h / m_menu.c (doomtype.h defines boolean as unsigned int) */
extern unsigned int menuactive;

/* From doom_compat.c */
void doom_pool_reset(void);
void *doom_malloc(size_t size);
void doom_vfs_reset(void);
void doom_vfs_register_ro(const char *name, const void *data, size_t size);
void doom_set_fbcon_log(bool en);
void doom_haptic_poll(void);

static struct fbcon_config *fb;
static uint16_t src_x_lut[1920];
static uint16_t src_y_lut[1080];
static bool lut_ready;

/* Key event queue */
#define KEYQUEUE_SIZE 32
static uint16_t key_queue[KEYQUEUE_SIZE];
static unsigned int kq_write;
static unsigned int kq_read;

static bool prev_up;
static bool prev_down;
static bool prev_left;
static bool prev_right;
static bool prev_fire;
static bool prev_use;
static bool prev_enter;
static bool prev_esc;
static bool prev_menuactive;
static bool wait_all_release;
static uint32_t menu_combo_start;

/* Remember WAD uploaded via fastboot */
static const void *staged_wad_ptr;
static unsigned int staged_wad_size;

static void kq_push(int pressed, unsigned char doom_key)
{
	unsigned int next = (kq_write + 1) % KEYQUEUE_SIZE;

	if (next == kq_read || !doom_key)
		return;
	key_queue[kq_write] = (uint16_t)((pressed ? 0x100 : 0) | doom_key);
	kq_write = next;
}

static void build_scale_luts(uint32_t fb_w, uint32_t fb_h)
{
	uint32_t i;

	if (lut_ready)
		return;

	/* Landscape 90 deg CW (180 deg rotated from previous):
	 * fb_y (0..fb_h-1) maps to doom_x (0..RESX-1),
	 * fb_x (0..fb_w-1) maps to doom_y (RESY-1..0).
	 */
	for (i = 0; i < fb_h && i < ARRAY_SIZE(src_x_lut); i++)
		src_x_lut[i] = (uint16_t)((i * DOOMGENERIC_RESX) / fb_h);

	for (i = 0; i < fb_w && i < ARRAY_SIZE(src_y_lut); i++)
		src_y_lut[i] = (uint16_t)(((fb_w - 1 - i) * DOOMGENERIC_RESY) / fb_w);

	lut_ready = true;
}

void DG_Init(void)
{
	fb = fbcon_display();
	if (fb) {
		fbcon_clear();
		fbcon_flush();
		build_scale_luts(fb->width, fb->height);
	}
	kq_write = 0;
	kq_read = 0;
	prev_up = false;
	prev_down = false;
	prev_left = false;
	prev_right = false;
	prev_fire = false;
	prev_use = false;
	prev_enter = false;
	prev_esc = false;
	prev_menuactive = false;
	wait_all_release = false;
	menu_combo_start = 0;
}

void DG_DrawFrame(void)
{
	uint32_t y, x;
	uint32_t w, h, stride_bytes;
	uint8_t *base;

	doom_set_fbcon_log(false);
	if (!fb || !DG_ScreenBuffer)
		return;

	w = fb->width;
	h = fb->height;
	base = (uint8_t *)fb->base;

	if (fb->bpp == 24) {
		stride_bytes = fb->stride * 3;
		for (y = 0; y < h; y++) {
			uint8_t *row = base + y * stride_bytes;
			uint32_t sx = src_x_lut[y];
			for (x = 0; x < w; x++) {
				uint32_t sy = src_y_lut[x];
				uint32_t pix = DG_ScreenBuffer[sy * DOOMGENERIC_RESX + sx];
				row[0] = (uint8_t)(pix);
				row[1] = (uint8_t)(pix >> 8);
				row[2] = (uint8_t)(pix >> 16);
				row += 3;
			}
		}
	} else if (fb->bpp == 32) {
		stride_bytes = fb->stride * 4;
		for (y = 0; y < h; y++) {
			uint32_t *row = (uint32_t *)(base + y * stride_bytes);
			uint32_t sx = src_x_lut[y];
			for (x = 0; x < w; x++) {
				uint32_t sy = src_y_lut[x];
				row[x] = DG_ScreenBuffer[sy * DOOMGENERIC_RESX + sx];
			}
		}
	} else if (fb->bpp == 16) {
		stride_bytes = fb->stride * 2;
		for (y = 0; y < h; y++) {
			uint16_t *row = (uint16_t *)(base + y * stride_bytes);
			uint32_t sx = src_x_lut[y];
			for (x = 0; x < w; x++) {
				uint32_t sy = src_y_lut[x];
				uint32_t pix = DG_ScreenBuffer[sy * DOOMGENERIC_RESX + sx];
				uint8_t r = (pix >> 16) & 0xff;
				uint8_t g = (pix >> 8) & 0xff;
				uint8_t b = pix & 0xff;
				row[x] = (uint16_t)(((r & 0xf8) << 8) | ((g & 0xfc) << 3) | (b >> 3));
			}
		}
	}

	fbcon_flush();
	doom_haptic_poll();
}

void DG_SleepMs(uint32_t ms)
{
	if (ms > 0)
		thread_sleep(ms);
}

uint32_t DG_GetTicksMs(void)
{
	return (uint32_t)current_time();
}

static void sync_key(bool want, bool *prev, unsigned char doom_key)
{
	if (want != *prev) {
		kq_push(want ? 1 : 0, doom_key);
		*prev = want;
	}
}

static void poll_hardware_keys(void)
{
	bool vol_up = lk2nd_keys_pressed(LK_KEY_VOLUMEUP);
	bool vol_dn = lk2nd_keys_pressed(LK_KEY_VOLUMEDOWN);
	bool power  = lk2nd_keys_pressed(LK_KEY_POWER);

	bool want_up = false, want_down = false, want_left = false, want_right = false;
	bool want_fire = false, want_use = false, want_enter = false, want_esc = false;
	bool cur_menu = (menuactive != 0);

	if (cur_menu != prev_menuactive) {
		prev_menuactive = cur_menu;
		wait_all_release = true;
		menu_combo_start = 0;
	}

	if (wait_all_release) {
		if (!vol_up && !vol_dn && !power)
			wait_all_release = false;
	} else if (cur_menu) {
		want_esc   = vol_up && vol_dn;
		want_up    = vol_up && !vol_dn;
		want_down  = vol_dn && !vol_up;
		want_enter = power;
	} else {
		if (vol_up && power && !vol_dn) {
			uint32_t now = DG_GetTicksMs();
			if (!menu_combo_start)
				menu_combo_start = now ? now : 1;
			if (now - menu_combo_start >= 350)
				want_esc = true;
		} else {
			menu_combo_start = 0;
		}
		want_use   = vol_dn && power;
		want_fire  = vol_up && vol_dn;
		want_up    = power && !vol_up && !vol_dn;
		want_left  = vol_up && !power && !vol_dn;
		want_right = vol_dn && !power && !vol_up;
	}

	sync_key(want_up,    &prev_up,    KEY_UPARROW);
	sync_key(want_down,  &prev_down,  KEY_DOWNARROW);
	sync_key(want_left,  &prev_left,  KEY_LEFTARROW);
	sync_key(want_right, &prev_right, KEY_RIGHTARROW);
	sync_key(want_fire,  &prev_fire,  KEY_FIRE);
	sync_key(want_use,   &prev_use,   KEY_USE);
	sync_key(want_enter, &prev_enter, KEY_ENTER);
	sync_key(want_esc,   &prev_esc,   KEY_ESCAPE);
}

int DG_GetKey(int *pressed, unsigned char *key)
{
	uint16_t ev;

	poll_hardware_keys();

	if (kq_read == kq_write)
		return 0;

	ev = key_queue[kq_read];
	kq_read = (kq_read + 1) % KEYQUEUE_SIZE;

	*pressed = (ev >> 8) & 1;
	*key = (unsigned char)(ev & 0xff);
	return 1;
}

void DG_SetWindowTitle(const char *title)
{
	(void)title;
}

/* --- WAD discovery --- */

static bool is_wad_magic(const void *buf, size_t size)
{
	const uint8_t *p = buf;

	if (!buf || size < 12)
		return false;
	return (memcmp(p, "IWAD", 4) == 0 || memcmp(p, "PWAD", 4) == 0);
}

static size_t wad_header_total_size(const uint8_t *hdr)
{
	uint32_t numlumps;
	uint32_t infotableofs;

	memcpy(&numlumps, hdr + 4, 4);
	memcpy(&infotableofs, hdr + 8, 4);
	if (numlumps == 0 || numlumps > 65536 || infotableofs < 12)
		return 0;
	return (size_t)infotableofs + (size_t)numlumps * 16U;
}

static bool try_load_wad_from_ext2(const void **out_data, size_t *out_size)
{
	static const char *const wad_paths[] = {
		"/doom1.wad",
		"/DOOM1.WAD",
		"/doom.wad",
		"/DOOM.WAD",
		"/doom2.wad",
		"/freedoom1.wad",
		"/media/0/doom1.wad",
		"/media/0/Download/doom1.wad",
		"/doom/doom1.wad",
		"/boot/doom1.wad",
	};
	static bool bdev_inited;
	struct bdev_struct *bdevs;
	bdev_t *bdev;
	char mountpoint[32];
	char fullpath[96];
	unsigned int i;

	if (!bdev_inited) {
		lk2nd_bdev_init();
		bdev_inited = true;
	}

	bdevs = bio_get_bdevs();
	list_for_every_entry(&bdevs->list, bdev, bdev_t, node) {
		if (!bdev->is_leaf)
			continue;

		snprintf(mountpoint, sizeof(mountpoint), "/%s", bdev->name);
		if (fs_mount(mountpoint, "ext2", bdev->name) < 0)
			continue;

		for (i = 0; i < ARRAY_SIZE(wad_paths); i++) {
			filehandle *fh;
			struct file_stat st;
			void *buf;
			ssize_t r;

			snprintf(fullpath, sizeof(fullpath), "%s%s", mountpoint, wad_paths[i]);
			if (fs_open_file(fullpath, &fh) < 0)
				continue;

			if (fs_stat_file(fh, &st) < 0 || st.size < 12 || st.size > 32U * 1024U * 1024U) {
				fs_close_file(fh);
				continue;
			}

			buf = doom_malloc(st.size);
			if (!buf) {
				fs_close_file(fh);
				fs_unmount(mountpoint);
				return false;
			}

			r = fs_read_file(fh, buf, 0, st.size);
			fs_close_file(fh);
			if (r == (ssize_t)st.size && is_wad_magic(buf, st.size)) {
				dprintf(INFO, "DOOM: loaded WAD from %s (%u bytes)\n",
					fullpath, (unsigned)st.size);
				*out_data = buf;
				*out_size = st.size;
				fs_unmount(mountpoint);
				return true;
			}
		}
		fs_unmount(mountpoint);
	}

	return false;
}

static bool try_load_wad_from_raw_partitions(const void **out_data, size_t *out_size)
{
	static const char *const raw_parts[] = { "wad", "oem", "misc" };
	STACKBUF_DMA_ALIGN(hdr, 512);
	unsigned int i;

	for (i = 0; i < ARRAY_SIZE(raw_parts); i++) {
		int idx = partition_get_index(raw_parts[i]);
		unsigned long long ptn, psize;
		size_t wad_sz, read_sz;
		void *buf;

		if (idx == INVALID_PTN)
			continue;

		ptn = partition_get_offset(idx);
		psize = partition_get_size(idx);
		if (!ptn || psize < 512)
			continue;

		mmc_set_lun(partition_get_lun(idx));
		if (mmc_read(ptn, (uint32_t *)hdr, 512)) {
			dprintf(INFO, "DOOM: raw '%s' mmc_read hdr failed\n", raw_parts[i]);
			continue;
		}

		if (!is_wad_magic(hdr, 512))
			continue;

		wad_sz = wad_header_total_size(hdr);
		if (wad_sz < 12 || wad_sz > psize || wad_sz > 32U * 1024U * 1024U) {
			dprintf(INFO, "DOOM: raw '%s' bad wad_sz=%u\n", raw_parts[i], (unsigned)wad_sz);
			continue;
		}

		read_sz = ROUNDUP(wad_sz, 512);
		buf = doom_malloc(read_sz);
		if (!buf)
			return false;

		if (mmc_read(ptn, (uint32_t *)buf, read_sz)) {
			dprintf(INFO, "DOOM: raw '%s' mmc_read data failed\n", raw_parts[i]);
			continue;
		}

		dprintf(INFO, "DOOM: loaded WAD from raw partition '%s' (%u bytes)\n",
			raw_parts[i], (unsigned)wad_sz);
		*out_data = buf;
		*out_size = wad_sz;
		return true;
	}

	return false;
}

static void show_no_wad_message(void)
{
	struct fbcon_config *f = fbcon_display();
	static const char *const lines[] = {
		"DOOM: IWAD not found!",
		"",
		"Upload via fastboot:",
		"  fastboot stage doom1.wad",
		"  fastboot oem doom",
		"",
		"Or place /doom1.wad on an ext4",
		"partition (userdata/cache/oem).",
		"",
		"Press any key to return...",
	};
	unsigned int i;

	if (!f)
		return;

	fbcon_clear();
	for (i = 0; i < ARRAY_SIZE(lines); i++) {
		const char *s = lines[i];
		while (*s)
			fbcon_putc(*s++, 0);
		fbcon_putc('\n', 0);
	}
	fbcon_flush();

	while (lk2nd_keys_pressed(LK_KEY_POWER) ||
	       lk2nd_keys_pressed(LK_KEY_VOLUMEUP) ||
	       lk2nd_keys_pressed(LK_KEY_VOLUMEDOWN))
		thread_sleep(10);

	while (!lk2nd_keys_pressed(LK_KEY_POWER) &&
	       !lk2nd_keys_pressed(LK_KEY_VOLUMEUP) &&
	       !lk2nd_keys_pressed(LK_KEY_VOLUMEDOWN))
		thread_sleep(10);

	while (lk2nd_keys_pressed(LK_KEY_POWER) ||
	       lk2nd_keys_pressed(LK_KEY_VOLUMEUP) ||
	       lk2nd_keys_pressed(LK_KEY_VOLUMEDOWN))
		thread_sleep(10);
}

void lk2nd_doom_run(const void *wad_data, unsigned int wad_size)
{
	const void *wad_ptr = NULL;
	size_t wad_len = 0;
	char *argv[] = { "doom", "-iwad", "/doom1.wad", NULL };

#if WITH_DEBUG_FBCON && WITH_DEV_FBCON
	{
		extern void fbcon_debug_set_enabled(bool enable);
		fbcon_debug_set_enabled(false);
	}
#endif

	doom_pool_reset();
	doom_vfs_reset();
	doom_set_fbcon_log(true);
	lk2nd_doom_active = true;
	if (fbcon_display()) {
		fbcon_clear();
		fbcon_flush();
	}

	if (wad_data && is_wad_magic(wad_data, wad_size)) {
		wad_ptr = wad_data;
		wad_len = wad_size;
		staged_wad_ptr = wad_data;
		staged_wad_size = wad_size;
	} else if (staged_wad_ptr && is_wad_magic(staged_wad_ptr, staged_wad_size)) {
		wad_ptr = staged_wad_ptr;
		wad_len = staged_wad_size;
	} else if (!try_load_wad_from_ext2(&wad_ptr, &wad_len) &&
		   !try_load_wad_from_raw_partitions(&wad_ptr, &wad_len)) {
		dprintf(CRITICAL, "DOOM: no IWAD found\n");
		show_no_wad_message();
		lk2nd_doom_active = false;
		return;
	}

	doom_vfs_register_ro("/doom1.wad", wad_ptr, wad_len);
	dprintf(INFO, "DOOM: starting DoomGeneric (%u bytes IWAD)\n", (unsigned)wad_len);

	doomgeneric_Create(3, argv);

	for (;;)
		doomgeneric_Tick();
}

static void cmd_oem_doom(const char *arg, void *data, unsigned sz)
{
	(void)arg;

	if (data && sz > 12 && is_wad_magic(data, sz)) {
		staged_wad_ptr = data;
		staged_wad_size = sz;
	}

	fastboot_okay("");
	lk2nd_doom_run(staged_wad_ptr, staged_wad_size);
}

static void lk2nd_doom_fastboot_init(void)
{
	fastboot_register("oem doom", cmd_oem_doom);
}
FASTBOOT_INIT(lk2nd_doom_fastboot_init);
