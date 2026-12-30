#!/usr/bin/env python3
# Write guard in the kernel. Usage: kernel-ro.py <4.19 tree>. Idempotent.
#  1. a partition that is set read-only really refuses writes (4.19 only warns), also through the whole-disk node
#  2. partitions NAMED "EFS" and "CPEFS" are read-only always. No option, no ioctl and no "blockdev --setrw" turns that off.
import sys
T = sys.argv[1].rstrip("/") + "/"
def edit(path, mark, subs):
    s = open(T + path).read()
    if mark in s: print(path, "already patched"); return
    for a, b in subs:
        assert s.count(a) == 1, (path, s.count(a), a); s = s.replace(a, b)
    open(T + path, "w").write(s); print(path, "patched")
edit("include/linux/genhd.h", "j3_part_ro", [("static inline struct partition_meta_info *alloc_part_info(struct gendisk *disk)\n", """/*
 * J3 read-only guard: the partitions with the phone's identity and radio calibration can't be recreated, so nothing
 * running on this kernel may write them, whatever user space sets.
 */
#define J3_PART_GUARD 1
static inline bool j3_part_ro(const struct hd_struct *p)
{
	return p->policy || (p->info && (!strcmp((const char *)p->info->volname, "EFS") ||
					 !strcmp((const char *)p->info->volname, "CPEFS")));
}

static inline struct partition_meta_info *alloc_part_info(struct gendisk *disk)
""")])
edit("block/genhd.c", "j3_part_ro", [("""		return 0;
	return bdev->bd_part->policy;
}
""", """		return 0;
	return j3_part_ro(bdev->bd_part);
}
""")])
edit("block/partition-generic.c", "j3_part_ro", [('	return sprintf(buf, "%d\\n", p->policy ? 1 : 0);\n', '	return sprintf(buf, "%d\\n", j3_part_ro(p) ? 1 : 0);\n')])
edit("block/blk-core.c", "J3 read-only guard", [
("	if (part->policy && op_is_write(op)) {\n", "	if (op_is_write(op) && j3_part_ro(part)) {\n"),
("""		/* Older lvm-tools actually trigger this */
		return false;
	}

	return false;
}
""", """		/* J3 read-only guard: mainline 4.19 lets the write through here ("older lvm-tools") */
		return true;
	}

	return false;
}

/*
 * J3 read-only guard, second half: a write through the whole-disk node (mmcblk0) must not reach a read-only partition.
 * The read-only flag of the disk itself must NOT count here: when a big write to a writable partition is split, the rest
 * comes back already remapped to the whole disk, and oneui9-roguard.sh sets mmcblk0 read-only while USERDATA is not.
 */
static bool j3_whole_disk_check_ro(struct bio *bio)
{
	struct disk_part_tbl *ptbl;
	sector_t a = bio->bi_iter.bi_sector, z = a + bio_sectors(bio);
	bool ro = false;
	int i;

	if (!op_is_write(bio_op(bio)) || !bio_sectors(bio))
		return false;
	rcu_read_lock();
	ptbl = rcu_dereference(bio->bi_disk->part_tbl);
	for (i = 1; ptbl && i < ptbl->len; i++) {
		struct hd_struct *p = rcu_dereference(ptbl->part[i]);

		if (p && a < p->start_sect + part_nr_sects_read(p) && z > p->start_sect && j3_part_ro(p)) {
			pr_warn_ratelimited("J3: whole-disk write refused, sector %llu is in read-only partition %d\\n",
					    (unsigned long long)a, i);
			ro = true;
			break;
		}
	}
	rcu_read_unlock();
	return ro;
}
"""),
('		pr_warn("Trying to write to read-only block-device %s (partno %d)\\n",', '		pr_warn_ratelimited("Write to read-only block-device %s (partno %d) refused\\n",'),
("""		if (unlikely(bio_check_ro(bio, &bio->bi_disk->part0)))
			goto end_io;
""", """		if (unlikely(j3_whole_disk_check_ro(bio)))
			goto end_io;
""")])
