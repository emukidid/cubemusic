/* dvd.h -- low level disc drive access (original GameCube discs only)
 *
 * Used by discio.c only: everything else goes through discio.h, which
 * reads from this or from a mounted disc image.
 *
 * Copyright (C) 2016 emu_kidid
 *
 * This software may be modified and distributed under the terms
 * of the MIT license.  See the LICENSE file for details.
 */
#ifndef __DVD_H
#define __DVD_H

#include <gccore.h>

/* Must be called once before anything else here (sets up the lock), and
 * after fatInitDefault() (its probe finds a GC Loader). */
void dvd_init(void);

bool dvd_gcloader(void);

bool dvd_available(void);

/* Hard-resets the drive so it re-reads (and authenticates) the inserted disc.
 * Does nothing on a GC Loader. */
void dvd_reset(void);

/* Reads the 32-byte disc ID. Returns 0 on success. */
int dvd_read_id(dvddiskid *id);

/* Reads len bytes from any disc offset into any buffer (no alignment rules).
 * Thread safe: callers queue on a lock and sleep while the drive works.
 * Returns len on success, -1 on a drive error. */
s32 dvd_read(void *dst, u32 offset, u32 len);

/* Stops the disc spinning (not on a GC Loader). */
void dvd_motor_off(void);

/* dvd_reset() puts a FlippyDrive into pass-through to the real drive; this
 * puts it back (on exit, so the next program sees it as it was). Does
 * nothing if there's no FlippyDrive. */
void dvd_flippy_restore(void);

#endif
