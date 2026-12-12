// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/version.h>
#include <linux/blkdev.h>
#include <linux/blk-mq.h>
#include <linux/bio.h>

#define ZEROB_NAME "zerob"

static int zerob_major;
static struct gendisk *zerob_disk;

static unsigned long size_mb = 1024;
module_param(size_mb, ulong, 0444);
MODULE_PARM_DESC(size_mb, "Размер устройства в МБ (по умолчанию 1024)");

static void zerob_submit_bio(struct bio *bio)
{
	switch (bio_op(bio)) {
	case REQ_OP_READ:
		zero_fill_bio(bio);
		bio_endio(bio);
		break;
	default:
		bio_io_error(bio);
		break;
	}
}

static const struct block_device_operations zerob_fops = {
	.owner      = THIS_MODULE,
	.submit_bio = zerob_submit_bio,
};

static int __init zerob_init(void)
{
	int ret;
#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 9, 0)
	struct queue_limits lim = {
		.logical_block_size  = 512,
		.physical_block_size = 512,
	};
#endif

	zerob_major = register_blkdev(0, ZEROB_NAME);
	if (zerob_major < 0)
		return zerob_major;

#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 9, 0)
	zerob_disk = blk_alloc_disk(&lim, NUMA_NO_NODE);
#else
	zerob_disk = blk_alloc_disk(NUMA_NO_NODE);
#endif
	if (IS_ERR_OR_NULL(zerob_disk)) {
		ret = zerob_disk ? PTR_ERR(zerob_disk) : -ENOMEM;
		goto err_unreg;
	}

	zerob_disk->major       = zerob_major;
	zerob_disk->first_minor = 0;
	zerob_disk->minors      = 1;
	zerob_disk->flags      |= GENHD_FL_NO_PART;
	zerob_disk->fops        = &zerob_fops;
	snprintf(zerob_disk->disk_name, DISK_NAME_LEN, ZEROB_NAME);

	set_capacity(zerob_disk, (sector_t)size_mb * 2048);
	set_disk_ro(zerob_disk, true);

	ret = add_disk(zerob_disk);
	if (ret)
		goto err_put;

	pr_info("%s: зарегистрировано, major=%d, размер=%lu МБ\n",
		ZEROB_NAME, zerob_major, size_mb);
	return 0;

err_put:
	put_disk(zerob_disk);
err_unreg:
	unregister_blkdev(zerob_major, ZEROB_NAME);
	return ret;
}

static void __exit zerob_exit(void)
{
	del_gendisk(zerob_disk);
	put_disk(zerob_disk);
	unregister_blkdev(zerob_major, ZEROB_NAME);
	pr_info("%s: выгружен\n", ZEROB_NAME);
}

module_init(zerob_init);
module_exit(zerob_exit);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Блочное устройство-имитатор /dev/zero");
