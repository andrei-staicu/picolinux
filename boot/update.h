/* SPDX-License-Identifier: GPL-2.0 */
/* The record that the driver writes for the boot stage: where in flash the pieces of the new version lie (update.c). */
#ifndef PICOLINUX_UPDATE_H
#define PICOLINUX_UPDATE_H
#define STAGE		0x7c000u	/* in the flash, between boot stage and device tree */
#define STAGE_MAGIC	0x31505550u	/* "PUP1" */
#define PIECES		2042
struct stage { unsigned int magic, crc, n, len, file, spare, piece[PIECES]; };	/* crc: over all that follows it, up to the last piece; piece: place in flash / 4 << 12 | length */
struct head { char magic[8], version[16]; unsigned int len, blocks, crc, zero; unsigned char sha[32]; };
void renew(void);
#endif
