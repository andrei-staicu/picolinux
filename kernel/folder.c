// SPDX-License-Identifier: GPL-2.0
/*
 * folder: a directory whose files are on another computer. This is only the half in the kernel: every question about a file goes, with its path,
 * to the program that has opened /dev/folder (user/folder.c), which asks the other computer over SSH. Much smaller than FUSE, for which there is no
 * room: one question at a time, nothing is kept but the size and the date of a file, for a second. Part of rp2350.c.
 *
 * mount -t folder -o fd=N: N is the program's open /dev/folder. When it ends, every question fails with "not connected" until umount.
 */
#include <linux/fs_context.h>
#include <linux/pagemap.h>
#include <linux/statfs.h>
#include <linux/uio.h>
#include <linux/namei.h>
#include <linux/file.h>
#include <linux/poll.h>
#include "folder.h"

struct folder {
	struct kref ref;
	struct mutex one;		/* question at a time */
	wait_queue_head_t asked, answered;
	struct folder_msg *m;		/* a page: head and paths */
	u8 *data;			/* a page */
	u32 seq;
	int state;			/* 0 nothing, 1 asked, 2 the program has it, 3 answered */
	bool dead;			/* no program, or no mount any more */
	bool mounted;
};
static const struct file_operations folder_dev;

static void folder_free(struct kref *k)
{
	struct folder *c = container_of(k, struct folder, ref);

	free_page((unsigned long)c->m);
	free_page((unsigned long)c->data);
	kfree(c);
}

static void folder_end(struct folder *c)
{
	c->dead = true;
	smp_mb();
	wake_up_all(&c->asked);
	wake_up_all(&c->answered);
	kref_put(&c->ref, folder_free);
}

/* ---- questions. The caller holds `one` until it has used what is in m and data. ---- */
static long folder_ask(struct folder *c, int op, struct dentry *d, struct dentry *d2, loff_t off, u32 len, u32 mode)
{
	struct folder_msg *m = c->m;
	char *p;
	long r;

	if (c->dead)
		return -ENOTCONN;
	p = dentry_path_raw(d, (char *)m + FOLDER_PATH, FOLDER_PATH2 - FOLDER_PATH);
	if (IS_ERR(p))
		return -ENAMETOOLONG;
	memmove((char *)m + FOLDER_PATH, p, strlen(p) + 1);
	((char *)m)[FOLDER_PATH2] = 0;
	if (d2) {
		p = dentry_path_raw(d2, (char *)m + FOLDER_PATH2, FOLDER_MSG - FOLDER_PATH2);
		if (IS_ERR(p))
			return -ENAMETOOLONG;
		memmove((char *)m + FOLDER_PATH2, p, strlen(p) + 1);
	}
	m->seq = ++c->seq;
	m->op = op;
	m->off = off;
	m->len = len;
	m->mode = mode;
	c->state = 1;
	wake_up(&c->asked);
	r = wait_event_killable_timeout(c->answered, c->state == 3 || c->dead, 120 * HZ);
	if (c->state != 3) {
		c->state = 0;		/* an answer to this one comes too late */
		return r < 0 ? -EINTR : c->dead ? -ENOTCONN : -ETIMEDOUT;
	}
	c->state = 0;
	return m->ret;
}

static long folder_do(struct inode *i, int op, struct dentry *d, struct dentry *d2, loff_t off, u32 len, u32 mode, struct folder_attr *a)
{
	struct folder *c = i->i_sb->s_fs_info;
	long r;

	if (mutex_lock_killable(&c->one))
		return -EINTR;
	r = folder_ask(c, op, d, d2, off, len, mode);
	if (a && r >= 0) {
		if (c->m->len < sizeof(*a))
			r = -EIO;
		else
			memcpy(a, c->data, sizeof(*a));
	}
	mutex_unlock(&c->one);
	return r;
}

/* ---- files ---- */
static const struct inode_operations folder_dir_iops, folder_file_iops;
static const struct file_operations folder_dir_fops, folder_file_fops;

static void folder_fill(struct inode *i, const struct folder_attr *a)
{
	i_size_write(i, a->size);
	i->i_blocks = (a->size + 511) >> 9;
	i->i_mode = (i->i_mode & S_IFMT) | (a->mode & 0770);	/* it is the one who mounted it that the other computer knows */
	inode_set_mtime(i, a->mtime, 0);
	inode_set_atime(i, a->mtime, 0);
	inode_set_ctime(i, a->mtime, 0);
	i->i_private = (void *)(jiffies | 1);
}

static struct inode *folder_inode(struct super_block *sb, const struct folder_attr *a)
{
	struct inode *i = new_inode(sb);

	if (!i)
		return NULL;
	i->i_ino = get_next_ino();
	i->i_mode = S_ISDIR(a->mode) ? S_IFDIR : S_IFREG;
	set_nlink(i, S_ISDIR(a->mode) ? 2 : 1);
	if (S_ISDIR(a->mode)) {
		i->i_op = &folder_dir_iops;
		i->i_fop = &folder_dir_fops;
	} else {
		i->i_op = &folder_file_iops;
		i->i_fop = &folder_file_fops;
	}
	folder_fill(i, a);
	return i;
}

static bool folder_old(struct inode *i)
{
	return !i->i_private || time_after(jiffies, (unsigned long)i->i_private + HZ);
}

static int folder_renew(struct dentry *d)
{
	struct inode *i = d_inode(d);
	struct folder_attr a;
	long r;

	if (!folder_old(i))
		return 0;
	r = folder_do(i, FOLDER_ATTR, d, NULL, 0, 0, 0, &a);
	if (r < 0)
		return r;
	if (S_ISDIR(a.mode) != S_ISDIR(i->i_mode))
		return -ESTALE;
	folder_fill(i, &a);
	return 0;
}

static int folder_revalidate(struct dentry *d, unsigned int flags)
{
	int r;

	if (flags & LOOKUP_RCU)
		return -ECHILD;
	if (!d_inode(d))
		return 0;
	if (IS_ROOT(d))
		return 1;
	r = folder_renew(d);
	return r == -ENOENT || r == -ESTALE ? 0 : r ? r : 1;
}

static int folder_forget(const struct dentry *d)
{
	return 1;		/* nobody uses it: its memory is worth more than a question */
}
static const struct dentry_operations folder_dops = { .d_revalidate = folder_revalidate, .d_delete = folder_forget };

static struct dentry *folder_lookup(struct inode *dir, struct dentry *d, unsigned int flags)
{
	struct folder_attr a;
	struct inode *i = NULL;
	long r;

	if (d->d_name.len > FOLDER_NAME)
		return ERR_PTR(-ENAMETOOLONG);
	r = folder_do(dir, FOLDER_ATTR, d, NULL, 0, 0, 0, &a);
	if (r == -ENOENT) {
		d_add(d, NULL);
		return NULL;
	}
	if (r < 0)
		return ERR_PTR(r);
	i = folder_inode(dir->i_sb, &a);
	if (!i)
		return ERR_PTR(-ENOMEM);
	d_add(d, i);
	return NULL;
}

static int folder_make(struct inode *dir, struct dentry *d, int op, umode_t mode)
{
	struct folder_attr a;
	struct inode *i;
	long r = folder_do(dir, op, d, NULL, 0, 0, mode & 0777, &a);

	if (r < 0)
		return r;
	i = folder_inode(dir->i_sb, &a);
	if (!i)
		return -ENOMEM;
	d_instantiate(d, i);
	return 0;
}

static int folder_create(struct mnt_idmap *m, struct inode *dir, struct dentry *d, umode_t mode, bool excl)
{
	return folder_make(dir, d, FOLDER_CREATE, mode);
}

static int folder_mkdir(struct mnt_idmap *m, struct inode *dir, struct dentry *d, umode_t mode)
{
	return folder_make(dir, d, FOLDER_MKDIR, mode);
}

static int folder_unlink(struct inode *dir, struct dentry *d)
{
	long r = folder_do(dir, FOLDER_UNLINK, d, NULL, 0, 0, 0, NULL);

	return r < 0 ? r : 0;
}

static int folder_rmdir(struct inode *dir, struct dentry *d)
{
	long r = folder_do(dir, FOLDER_RMDIR, d, NULL, 0, 0, 0, NULL);

	return r < 0 ? r : 0;
}

static int folder_rename(struct mnt_idmap *m, struct inode *dir, struct dentry *d, struct inode *dir2, struct dentry *d2, unsigned int flags)
{
	long r;

	if (flags & ~RENAME_NOREPLACE)
		return -EINVAL;
	r = folder_do(dir, FOLDER_RENAME, d, d2, 0, 0, 0, NULL);
	return r < 0 ? r : 0;
}

static int folder_setattr(struct mnt_idmap *m, struct dentry *d, struct iattr *at)
{
	struct inode *i = d_inode(d);
	struct folder_attr a;
	long r = setattr_prepare(m, d, at);

	if (r)
		return r;
	if (at->ia_valid & ATTR_SIZE) {
		r = folder_do(i, FOLDER_SIZE, d, NULL, at->ia_size, 0, 0, &a);
		if (r < 0)
			return r;
		folder_fill(i, &a);
	}
	if (at->ia_valid & ATTR_MODE) {
		r = folder_do(i, FOLDER_MODE, d, NULL, 0, 0, at->ia_mode & 0777, &a);
		if (r < 0)
			return r;
		folder_fill(i, &a);
	}
	if (at->ia_valid & ATTR_MTIME) {
		r = folder_do(i, FOLDER_TIME, d, NULL, at->ia_mtime.tv_sec, 0, 0, &a);
		if (r < 0)
			return r;
		folder_fill(i, &a);
	}
	return 0;
}

static int folder_getattr(struct mnt_idmap *m, const struct path *p, struct kstat *s, u32 mask, unsigned int flags)
{
	int r = folder_renew(p->dentry);

	if (r)
		return r;
	generic_fillattr(m, mask, d_inode(p->dentry), s);
	return 0;
}

static ssize_t folder_read(struct kiocb *k, struct iov_iter *to)
{
	struct file *f = k->ki_filp;
	struct folder *c = file_inode(f)->i_sb->s_fs_info;
	ssize_t done = 0;

	while (iov_iter_count(to)) {
		u32 want = min_t(size_t, iov_iter_count(to), PAGE_SIZE);
		long r;

		if (mutex_lock_killable(&c->one))
			return done ? done : -EINTR;
		r = folder_ask(c, FOLDER_READ, f->f_path.dentry, NULL, k->ki_pos, want, 0);
		if (r > 0) {
			r = min_t(u32, r, want);
			if (copy_to_iter(c->data, r, to) != r)
				r = -EFAULT;
		}
		mutex_unlock(&c->one);
		if (r < 0)
			return done ? done : r;
		done += r;
		k->ki_pos += r;
		if (r < want)
			break;
	}
	return done;
}

static ssize_t folder_write(struct kiocb *k, struct iov_iter *from)
{
	struct file *f = k->ki_filp;
	struct inode *i = file_inode(f);
	struct folder *c = i->i_sb->s_fs_info;
	ssize_t done = 0;

	if (k->ki_flags & IOCB_APPEND) {
		i->i_private = NULL;
		done = folder_renew(f->f_path.dentry);
		if (done)
			return done;
		k->ki_pos = i_size_read(i);
	}
	while (iov_iter_count(from)) {
		u32 n = min_t(size_t, iov_iter_count(from), PAGE_SIZE);
		long r;

		if (mutex_lock_killable(&c->one))
			return done ? done : -EINTR;
		r = copy_from_iter(c->data, n, from) == n ? folder_ask(c, FOLDER_WRITE, f->f_path.dentry, NULL, k->ki_pos, n, 0) : -EFAULT;
		mutex_unlock(&c->one);
		if (r < 0)
			return done ? done : r;
		done += n;
		k->ki_pos += n;
		if (k->ki_pos > i_size_read(i))
			i_size_write(i, k->ki_pos);
	}
	return done;
}

static int folder_readdir(struct file *f, struct dir_context *x)
{
	struct folder *c = file_inode(f)->i_sb->s_fs_info;
	long r = 0;
	u32 at;

	if (!dir_emit_dots(f, x))
		return 0;
	for (;;) {		/* the answer: kind, length, name; kind, length, name .. */
		if (mutex_lock_killable(&c->one))
			return -EINTR;
		r = folder_ask(c, FOLDER_LIST, f->f_path.dentry, NULL, x->pos - 2, PAGE_SIZE, 0);
		for (at = 0; r > 0 && at + 2 <= r && at + 2 + c->data[at + 1] <= r; at += 2 + c->data[at + 1]) {
			if (!dir_emit(x, c->data + at + 2, c->data[at + 1], 1000 + x->pos, c->data[at] == 'd' ? DT_DIR : DT_REG)) {
				mutex_unlock(&c->one);
				return 0;
			}
			x->pos++;
		}
		mutex_unlock(&c->one);
		if (r <= 0 || !at)
			return r < 0 ? r : 0;
	}
}

static const struct inode_operations folder_dir_iops = {
	.lookup = folder_lookup, .create = folder_create, .mkdir = folder_mkdir, .unlink = folder_unlink, .rmdir = folder_rmdir,
	.rename = folder_rename, .setattr = folder_setattr, .getattr = folder_getattr,
};
static const struct inode_operations folder_file_iops = { .setattr = folder_setattr, .getattr = folder_getattr };
static const struct file_operations folder_dir_fops = { .iterate_shared = folder_readdir, .read = generic_read_dir, .llseek = generic_file_llseek, .fsync = noop_fsync };
static const struct file_operations folder_file_fops = { .read_iter = folder_read, .write_iter = folder_write, .llseek = generic_file_llseek, .fsync = noop_fsync };

/* ---- the mount ---- */
static int folder_statfs(struct dentry *d, struct kstatfs *s)
{
	s->f_type = 0x464f4c44;
	s->f_bsize = PAGE_SIZE;
	s->f_namelen = FOLDER_NAME;
	return 0;
}

static void folder_kill(struct super_block *sb)
{
	struct folder *c = sb->s_fs_info;

	kill_anon_super(sb);
	if (c)
		folder_end(c);
}
static const struct super_operations folder_sops = { .statfs = folder_statfs, .drop_inode = generic_delete_inode };

static int folder_super(struct super_block *sb, struct fs_context *fc)
{
	struct folder_attr a = { .mode = S_IFDIR | 0770 };
	struct folder *c = sb->s_fs_info;	/* with its reference: sget_fc() has moved it here */
	struct inode *i;

	sb->s_magic = 0x464f4c44;
	sb->s_op = &folder_sops;
	sb->s_d_op = &folder_dops;
	sb->s_maxbytes = MAX_LFS_FILESIZE;
	sb->s_blocksize = PAGE_SIZE;
	sb->s_blocksize_bits = PAGE_SHIFT;
	sb->s_flags |= SB_NODEV | SB_NOSUID | SB_NOATIME;
	i = folder_inode(sb, &a);
	if (!i)
		return -ENOMEM;
	i->i_private = NULL;
	sb->s_root = d_make_root(i);
	if (!sb->s_root)
		return -ENOMEM;
	c->mounted = true;
	return 0;
}

static int folder_option(struct fs_context *fc, void *data)
{
	struct file *f;
	int n;

	if (!data || sscanf(data, "fd=%d", &n) != 1)
		return -EINVAL;
	f = fget(n);
	if (!f)
		return -EBADF;
	if (f->f_op != &folder_dev || ((struct folder *)f->private_data)->mounted) {
		fput(f);
		return -EINVAL;
	}
	fc->s_fs_info = f->private_data;
	kref_get(&((struct folder *)fc->s_fs_info)->ref);
	fput(f);
	return 0;
}

static int folder_tree(struct fs_context *fc)
{
	return fc->s_fs_info ? get_tree_nodev(fc, folder_super) : -EINVAL;
}

static void folder_fc_free(struct fs_context *fc)
{
	if (fc->s_fs_info)
		kref_put(&((struct folder *)fc->s_fs_info)->ref, folder_free);
}
static const struct fs_context_operations folder_fc = { .parse_monolithic = folder_option, .get_tree = folder_tree, .free = folder_fc_free };

static int folder_fc_init(struct fs_context *fc)
{
	fc->ops = &folder_fc;
	return 0;
}
static struct file_system_type folder_type = { .name = "folder", .init_fs_context = folder_fc_init, .kill_sb = folder_kill };

/* ---- the program's side: read gives the next question, write takes the answer ---- */
static int folder_open(struct inode *i, struct file *f)
{
	struct folder *c;

	if (!capable(CAP_SYS_ADMIN))
		return -EPERM;
	c = kzalloc(sizeof(*c), GFP_KERNEL);
	if (!c)
		return -ENOMEM;
	kref_init(&c->ref);
	mutex_init(&c->one);
	init_waitqueue_head(&c->asked);
	init_waitqueue_head(&c->answered);
	c->m = (void *)__get_free_page(GFP_KERNEL);
	c->data = (void *)__get_free_page(GFP_KERNEL);
	if (!c->m || !c->data) {
		folder_free(&c->ref);
		return -ENOMEM;
	}
	f->private_data = c;
	return 0;
}

static ssize_t folder_next(struct file *f, char __user *b, size_t n, loff_t *pos)
{
	struct folder *c = f->private_data;
	u32 extra;

	if (n < FOLDER_MSG + PAGE_SIZE)
		return -EINVAL;
	if (wait_event_interruptible(c->asked, c->state == 1 || c->state == 2 || c->dead))	/* 2: it has lost the connection and comes again */
		return -ERESTARTSYS;
	if (c->dead)
		return 0;
	c->state = 2;
	extra = c->m->op == FOLDER_WRITE ? c->m->len : 0;
	if (copy_to_user(b, c->m, FOLDER_MSG) || copy_to_user(b + FOLDER_MSG, c->data, extra))
		return -EFAULT;
	return FOLDER_MSG + extra;
}

static ssize_t folder_answer(struct file *f, const char __user *b, size_t n, loff_t *pos)
{
	struct folder *c = f->private_data;
	struct folder_msg h;

	if (n < FOLDER_PATH || n > FOLDER_PATH + PAGE_SIZE)
		return -EINVAL;
	if (copy_from_user(&h, b, FOLDER_PATH))
		return -EFAULT;
	if (c->state != 2 || h.seq != c->seq)
		return n;		/* who asked is not there any more */
	if (copy_from_user(c->data, b + FOLDER_PATH, n - FOLDER_PATH))
		return -EFAULT;
	c->m->ret = h.ret;
	c->m->len = n - FOLDER_PATH;
	if (h.ret > (int)(n - FOLDER_PATH))
		c->m->ret = -EIO;
	c->state = 3;
	wake_up(&c->answered);
	return n;
}

static __poll_t folder_poll(struct file *f, poll_table *t)
{
	struct folder *c = f->private_data;

	poll_wait(f, &c->asked, t);
	return c->state == 1 || c->state == 2 ? EPOLLIN | EPOLLRDNORM : c->dead ? EPOLLHUP | EPOLLIN : 0;
}

static int folder_release(struct inode *i, struct file *f)
{
	folder_end(f->private_data);
	return 0;
}
static const struct file_operations folder_dev = { .open = folder_open, .read = folder_next, .write = folder_answer, .poll = folder_poll, .release = folder_release };
static struct miscdevice folder_misc = { .minor = 241, .name = "folder", .fops = &folder_dev };

static int __init folder_init(void)
{
	return misc_register(&folder_misc) ?: register_filesystem(&folder_type);
}
device_initcall(folder_init);
