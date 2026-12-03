/* discio.c -- see discio.h
 *
 * This software may be modified and distributed under the terms
 * of the MIT license.  See the LICENSE file for details.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ogc/mutex.h>
#include "discio.h"
#include "dvd.h"

#define GC_MAGIC   0xC2339F3D   /* at 0x1C of a GameCube disc */
#define WII_MAGIC  0x5D1C9EA3   /* at 0x18 of a Wii disc */

/* CISO: a 0x8000-byte header ("CISO", the block size, then one byte per
 * block saying whether it's in the file), then the blocks that are, in order.
 * Blocks that aren't (unused parts of the disc) read as zeros. */
#define CISO_HEADER  0x8000
#define CISO_MAP     (CISO_HEADER - 8)
#define CISO_NONE    0xFFFFFFFF

volatile u32 disc_bytes_read;

static mutex_t img_lock = LWP_MUTEX_NULL;
static FILE *img;
static char img_path[1024];
static u32 img_size;            /* the disc's size as the image gives it */
static u32 ciso_block;          /* 0: a plain image */
static u32 *ciso_index;         /* per block: its index in the file, CISO_NONE if not there */

void disc_init(void) {
	dvd_init();
	if (img_lock == LWP_MUTEX_NULL)
		LWP_MutexInit(&img_lock, false);
}

bool disc_available(void) {
	return img || dvd_available();
}

bool disc_gcloader(void) {
	return dvd_gcloader();
}

void disc_reset(void) {
	if (!img)
		dvd_reset();
}

void disc_motor_off(void) {
	if (!img)
		dvd_motor_off();
}

void disc_flippy_restore(void) {
	dvd_flippy_restore();
}

const char *disc_image(void) {
	return img ? img_path : NULL;
}

/* len bytes at file offset off (zeros past the end of the file) */
static bool file_read(void *dst, u32 off, u32 len) {
	if (fseek(img, off, SEEK_SET) != 0)
		return false;
	size_t got = fread(dst, 1, len, img);
	if (got < len) {
		if (ferror(img))
			return false;
		memset((u8 *)dst + got, 0, len - got);
	}
	return true;
}

/* (with img_lock held) */
static bool image_read_locked(void *dst, u32 offset, u32 len) {
	u8 *out = dst;
	u32 left = len;
	bool ok = true;
	while (left && ok) {
		u32 take = left;
		if (offset >= img_size) {
			memset(out, 0, left);   /* (past the end: a trimmed image) */
			break;
		}
		if (take > img_size - offset)
			take = img_size - offset;
		if (!ciso_block) {
			ok = file_read(out, offset, take);
		} else {
			u32 blk = offset / ciso_block, within = offset % ciso_block;
			if (take > ciso_block - within)
				take = ciso_block - within;
			u32 idx = blk < CISO_MAP ? ciso_index[blk] : CISO_NONE;
			if (idx == CISO_NONE)
				memset(out, 0, take);
			else
				ok = file_read(out, CISO_HEADER + idx * ciso_block + within, take);
		}
		out += take;
		offset += take;
		left -= take;
	}
	return ok;
}

static s32 image_read(void *dst, u32 offset, u32 len) {
	LWP_MutexLock(img_lock);
	bool ok = img && image_read_locked(dst, offset, len);
	LWP_MutexUnlock(img_lock);
	return ok ? (s32)len : -1;
}

s32 disc_read(void *dst, u32 offset, u32 len) {
	s32 r = img ? image_read(dst, offset, len) : dvd_read(dst, offset, len);
	if (r > 0)
		disc_bytes_read += r;
	return r;
}

int disc_read_id(dvddiskid *id) {
	if (img)
		return disc_read(id, 0, sizeof(*id)) == sizeof(*id) ? 0 : -1;
	return dvd_read_id(id);
}

bool disc_is_image_name(const char *name) {
	const char *dot = strrchr(name, '.');
	return dot && (!strcasecmp(dot, ".iso") || !strcasecmp(dot, ".gcm") || !strcasecmp(dot, ".ciso"));
}

static void close_image(void) {
	if (img)
		fclose(img);
	img = NULL;
	free(ciso_index);
	ciso_index = NULL;
	ciso_block = 0;
	img_size = 0;
	img_path[0] = 0;
}

void disc_unmount_image(void) {
	LWP_MutexLock(img_lock);
	close_image();
	LWP_MutexUnlock(img_lock);
}

static u32 be32(const u8 *p) {
	return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | p[3];
}

static u32 le32(const u8 *p) {
	return ((u32)p[3] << 24) | ((u32)p[2] << 16) | ((u32)p[1] << 8) | p[0];
}

int disc_mount_image(const char *path) {
	LWP_MutexLock(img_lock);
	close_image();
	int ret = DISC_IMAGE_UNREADABLE;
	u8 *head = malloc(CISO_HEADER);
	FILE *f = fopen(path, "rb");
	if (!f || !head)
		goto out;
	setvbuf(f, NULL, _IONBF, 0);   /* (reads are mostly big; the file system caches the rest) */
	if (fseek(f, 0, SEEK_END) != 0)
		goto out;
	long size = ftell(f);
	if (size < 0x440 || fseek(f, 0, SEEK_SET) != 0)
		goto out;
	size_t got = fread(head, 1, CISO_HEADER, f);
	if (got < 0x440)
		goto out;
	img = f;
	img_size = (u32)size;
	if (!memcmp(head, "CISO", 4) && got == CISO_HEADER) {
		u32 bs = le32(head + 4);
		ciso_index = malloc(CISO_MAP * sizeof(u32));
		if (!bs || !ciso_index)
			goto fail;
		u32 n = 0, last = 0;
		for (u32 i = 0; i < CISO_MAP; i++) {
			ciso_index[i] = head[8 + i] ? n++ : CISO_NONE;
			if (head[8 + i])
				last = i + 1;
		}
		ciso_block = bs;
		img_size = last * bs;
	}
	/* the disc header, through the image */
	u8 hdr[0x20];
	if (!image_read_locked(hdr, 0, sizeof(hdr)))
		goto fail;
	if (be32(hdr + 0x18) == WII_MAGIC) {
		ret = DISC_IMAGE_WII;
		goto fail;
	}
	if (be32(hdr + 0x1C) != GC_MAGIC) {
		ret = DISC_IMAGE_NOT_GC;
		goto fail;
	}
	snprintf(img_path, sizeof(img_path), "%s", path);
	printf("discio: mounted %s (%s, %u bytes)\r\n", path, ciso_block ? "CISO" : "plain", img_size);
	free(head);
	LWP_MutexUnlock(img_lock);
	return DISC_IMAGE_OK;

fail:
	f = NULL;          /* (close_image closes it) */
	close_image();
out:
	if (f)
		fclose(f);
	free(head);
	LWP_MutexUnlock(img_lock);
	return ret;
}
