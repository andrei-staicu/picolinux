/* SPDX-License-Identifier: GPL-2.0 */
/* The record that the driver writes for the boot stage: where in flash the pieces of the new version lie (update.c). */
#ifndef PICOLINUX_UPDATE_H
#define PICOLINUX_UPDATE_H
#define STAGE		0x7c000u	/* in the flash, between boot stage and device tree */
#define STAGE_MAGIC	0x31505550u	/* "PUP1" */
#define JOURNAL		0x7e000u	/* one sector, for a small update: the new content of the sector that is being written */
#define PIECES		2042
struct stage { unsigned int magic, crc, n, len, file, spare, piece[PIECES]; };	/* crc: over all that follows it, up to the last piece; piece: place in flash / 4 << 12 | length */
/* A small update ("PICODL01", tools/mkdelta.py) has the same head, and in `zero` what the image it is for says of itself: the CRC-32 in its seal. */
#define SEAL		0x7fff0u
struct head { char magic[8], version[16]; unsigned int len, blocks, crc, zero; unsigned char sha[32]; };
void renew(void);
#endif
