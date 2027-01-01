/* SPDX-License-Identifier: GPL-2.0 */
/* What goes through /dev/folder: questions of the kernel (folder.c), answers of the program (../user/folder.c). */
#ifndef PICOLINUX_FOLDER_H
#define PICOLINUX_FOLDER_H
#define FOLDER_PATH	32		/* the path begins here */
#define FOLDER_PATH2	544		/* and the second one, for a new name, here */
#define FOLDER_MSG	1056
#define FOLDER_NAME	120
enum { FOLDER_ATTR = 1, FOLDER_LIST, FOLDER_READ, FOLDER_WRITE, FOLDER_CREATE, FOLDER_MKDIR, FOLDER_UNLINK, FOLDER_RMDIR, FOLDER_RENAME, FOLDER_SIZE, FOLDER_MODE, FOLDER_TIME };
struct folder_msg { unsigned int seq, op; long long off; unsigned int len, mode; int ret; unsigned int spare; };	/* ret: in the answer, an error below 0 */
struct folder_attr { long long size; unsigned int mode, mtime; };
#endif
