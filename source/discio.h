/* discio.h -- where the disc is read from: the drive, or a disc image
 *
 * Everything that reads "the disc" (the file table, banner, tracks, search,
 * backups) goes through here. Normally that's the drive (dvd.c); with an
 * image mounted from an SD card, USB drive or GC Loader it's that file,
 * read as if it were the disc in the drive.
 *
 * This software may be modified and distributed under the terms
 * of the MIT license.  See the LICENSE file for details.
 */
#ifndef __DISCIO_H
#define __DISCIO_H

#include <gccore.h>

/* Once, after fatInitDefault() (which finds a GC Loader). */
void disc_init(void);

/* The disc can be read: an image is mounted, or the drive is usable. */
bool disc_available(void);

/* A GC Loader is in place of the drive (see dvd.h). */
bool disc_gcloader(void);

/* Makes the drive re-read the inserted disc (nothing for an image, or on a
 * GC Loader). */
void disc_reset(void);

/* The disc's 32-byte ID. Returns 0 on success. */
int disc_read_id(dvddiskid *id);

/* Reads len bytes from any disc offset into any buffer (no alignment rules).
 * Thread safe. Returns len on success, -1 on an error. Parts of an image
 * that aren't in the file (a trimmed image) read as zeros. */
s32 disc_read(void *dst, u32 offset, u32 len);

/* bytes read from the disc so far (wraps; for the read-rate display) */
extern volatile u32 disc_bytes_read;

/* Stops the disc spinning (nothing for an image). */
void disc_motor_off(void);

/* Puts a FlippyDrive back as it was found (see dvd.h). */
void disc_flippy_restore(void);

/* Disc images: .iso / .gcm (a plain copy of the disc) and .ciso. */
enum {
	DISC_IMAGE_OK = 0,
	DISC_IMAGE_UNREADABLE = -1,   /* can't open or read the file */
	DISC_IMAGE_NOT_GC = -2,       /* not a GameCube disc */
	DISC_IMAGE_WII = -3,          /* a Wii disc */
};

bool disc_is_image_name(const char *name);

/* Reads from path instead of the drive until disc_unmount_image() (or
 * another mount). Returns DISC_IMAGE_OK or why not (nothing is mounted then). */
int disc_mount_image(const char *path);
void disc_unmount_image(void);

/* the mounted image's path, NULL if reading the drive */
const char *disc_image(void);

#endif
