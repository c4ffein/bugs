# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# pool.py — build the target pool and the queue of the 2026-11-30 fresh hunt.
# Run by the lead only, once, before any agent starts.
#
#   python3 fresh-hunt-2026-11-30/pool.py [QUEUE_LEN]
#
# A target is one kernel .c file.  Unlike the 2026-11-09 hunt (uniform over
# every directory, which drew 47 of 74 modules from drivers/), the pool keeps
# only files that look testable in userspace and the draw is stratified
# (mm/ and sound/ were tried and dropped: what passed the floors was glue):
#
#   1. candidates: .c files under the roots in QUOTA, minus tests, samples,
#      generated tables and files hegel-c already has tests for
#      (tests/irl/linux and the 2026-11-09 hunt);
#   2. each file is scored: logic density (loops, shifts, arithmetic on
#      buffers) against entanglement density (MMIO, locking, scheduling,
#      device model, VFS / socket objects) — a file must pass both floors,
#      have loops, and (drivers/) not be a device driver's probe glue;
#   3. each root gets a fixed share of the queue (QUOTA), drawn without
#      replacement with weight = score, at most PER_DIR files per directory;
#   4. the queue is shuffled, so any prefix of it has about the same mix.
#
# Writes pool.tsv (every candidate that passed, with its score) and queue.txt
# (the draw, in the order agents take it).  random.SystemRandom: the draw is
# not reproducible; queue.txt is the record.
import os
import random
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
KERNEL = os.path.join(REPO, "inspiration/targets/linux-fresh@v7.4-rc2")
QUEUE_LEN = int(sys.argv[1]) if len(sys.argv) > 1 else 150

# root -> share of the queue
QUOTA = {
    "lib": 0.36, "fs": 0.17, "net": 0.16, "drivers": 0.12, "kernel": 0.07,
    "crypto": 0.05, "block": 0.03, "security": 0.04,
}
PER_DIR = 2
PER_DIR_FLAT = {"lib": 10 ** 6, "kernel": 6, "mm": 6, "block": 6, "crypto": 6}

SKIP_PATH = re.compile(
    r"(^|/)(tests?|kunit|selftests?|samples?)/|(^|/)test[_-]|[_-]test\.c$|kunit|"
    r"_tables?\.c$|/fonts/|^lib/crypto/(arm|arm64|x86|mips|powerpc|riscv|s390|sparc|loongarch)/|"
    r"^lib/raid6/|^lib/zstd/|^lib/raid/.*/(x86|arm|arm64|riscv|loongarch|s390|sparc|powerpc|mips|alpha|um)/|"
    r"mktables\.c$|/sysctl\.c$|^kernel/gcov/|^kernel/debug/|^kernel/irq/|_reg-v[0-9.]+\.c$|"
    r"\.mod\.c$|^drivers/staging/|^drivers/gpu/drm/amd/display/|"
    r"^drivers/accel/|^fs/xfs/|^fs/bcachefs/")

ENTANGLE = re.compile(
    r"\b(readl|writel|readb|writeb|readw|writew|ioread\d+|iowrite\d+|regmap_\w+|"
    r"platform_\w+|pci_\w+|i2c_\w+|spi_\w+|devm_\w+|request_irq|free_irq|"
    r"spin_lock\w*|spin_unlock\w*|mutex_lock\w*|mutex_unlock|rcu_read_lock|rcu_read_unlock|"
    r"rcu_dereference\w*|schedule\w*|wait_event\w*|wake_up\w*|kthread_\w+|queue_work|"
    r"queue_delayed_work|copy_from_user|copy_to_user|get_user|put_user|"
    r"debugfs_\w+|sysfs_\w+|proc_create\w*|seq_printf|seq_puts|"
    r"dev_err|dev_warn|dev_info|dev_dbg|netdev_\w+|skb_\w+|nla_\w+|sock_\w+|"
    r"clk_\w+|gpiod_\w+|of_property_\w+|pm_runtime_\w+|usb_\w+|"
    r"folio_\w+|page_\w+|bio_\w+|d_inode|iput|igrab|dput|sb_bread|brelse|"
    r"current|jiffies|ktime_get\w*|timer_\w+|atomic_\w+|refcount_\w+|kref_\w+)\b")
ENTANGLE_TYPES = re.compile(
    r"struct\s+(sk_buff|net_device|inode|file|dentry|super_block|page|folio|bio|"
    r"device|platform_device|pci_dev|i2c_client|task_struct|sock|socket|net|"
    r"request_queue|gendisk|work_struct|timer_list|seq_file|kobject)\b")
LOOPS = re.compile(r"\bfor\s*\(|\bwhile\s*\(")
DRIVER_GLUE = re.compile(r"_probe\s*\(|module_\w+_driver\s*\(|module_init\s*\(|"
                         r"MODULE_DEVICE_TABLE|snd_kcontrol|SOC_SINGLE|struct\s+clk_")
LOGIC = re.compile(
    r"\bfor\s*\(|\bwhile\s*\(|<<|>>|%[^a-zA-Z\"]|\bswitch\s*\(|\bmemcpy\b|\bmemcmp\b|\bmemmove\b|"
    r"[\w\)]\s*[-+]{2}|\bget_unaligned\w*|\bput_unaligned\w*|"
    r"\b(le|be)(16|32|64)_to_cpu\w*|\bcpu_to_(le|be)(16|32|64)\w*")


def covered():
    """Kernel .c files hegel-c already has tests for."""
    done = set()
    tok = re.compile(r"\b((?:lib|kernel|fs|net|block|crypto|security|drivers|sound|mm)"
                     r"/[A-Za-z0-9_/.+-]+\.c)\b")
    irl = os.path.join(REPO, "tests/irl/linux")
    for root, _dirs, files in os.walk(irl):
        for name in files:
            if name == "Makefile" or name.endswith((".conf", ".mk", ".patch")):
                with open(os.path.join(root, name), errors="replace") as f:
                    done.update(tok.findall(f.read()))
    # headers the harnesses pin stand for their lib/<name>.c
    hdr = re.compile(r"\binclude/linux/([a-z0-9_]+)\.h\b")
    for root, _dirs, files in os.walk(irl):
        for name in files:
            if name == "Makefile":
                with open(os.path.join(root, name), errors="replace") as f:
                    for h in hdr.findall(f.read()):
                        done.add(f"lib/{h}.c")
    old = os.path.join(REPO, "fresh-hunt-2026-11-09/wiki/modules")
    if os.path.isdir(old):
        path = re.compile(r'^path\s*=\s*"([^"]+\.c)"', re.M)
        for name in os.listdir(old):
            with open(os.path.join(old, name), errors="replace") as f:
                done.update(path.findall(f.read()))
    # harness directory names stand for lib/<name>.c too (bitmap, radix tree...)
    for name in os.listdir(irl):
        done.add(f"lib/{name}.c")
    done.update({"lib/radix-tree.c", "lib/bitmap.c", "lib/find_bit.c", "lib/rbtree.c",
                 "lib/ts_bm.c", "lib/ts_fsm.c", "lib/textsearch.c"})
    return done


def score(path):
    with open(os.path.join(KERNEL, path), errors="replace") as f:
        text = f.read()
    root = path.split("/", 1)[0]
    if root in ("drivers", "sound") and DRIVER_GLUE.search(text):
        return None
    text_nc = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    lines = [ln for ln in text_nc.splitlines() if ln.strip()]
    loc = len(lines)
    if loc < (60 if root == "lib" else 120) or loc > 5000:
        return None
    ent = len(ENTANGLE.findall(text_nc)) + 2 * len(ENTANGLE_TYPES.findall(text_nc))
    logic = len(LOGIC.findall(text_nc))
    ent_d = 100.0 * ent / loc
    logic_d = 100.0 * logic / loc
    includes = len(re.findall(r"^\s*#\s*include\s*<(?:linux|asm|net|uapi)/", text, re.M))
    loop_d = 100.0 * len(LOOPS.findall(text_nc)) / loc
    if ent_d > (6.0 if root == "lib" else 4.0) or logic_d < 6.0 or loop_d < 1.0 or includes > 22:
        return None
    s = logic_d / (1.0 + ent_d) / (1.0 + includes / 10.0)
    return loc, ent_d, logic_d, includes, s


def main():
    done = covered()
    pool = {}
    for root in QUOTA:
        for d, _dirs, files in os.walk(os.path.join(KERNEL, root)):
            for name in files:
                if not name.endswith(".c"):
                    continue
                rel = os.path.relpath(os.path.join(d, name), KERNEL)
                if SKIP_PATH.search(rel) or rel in done:
                    continue
                sc = score(rel)
                if sc:
                    pool.setdefault(root, []).append((rel, sc))
    with open(os.path.join(HERE, "pool.tsv"), "w") as f:
        f.write("# path\tloc\tentangle/100\tlogic/100\tkernel-includes\tscore\n")
        for root in QUOTA:
            for rel, (loc, e, l, inc, s) in sorted(pool.get(root, []), key=lambda x: -x[1][4]):
                f.write(f"{rel}\t{loc}\t{e:.2f}\t{l:.2f}\t{inc}\t{s:.2f}\n")
    rng = random.SystemRandom()
    queue = []
    for root, share in QUOTA.items():
        want = round(QUEUE_LEN * share)
        items = list(pool.get(root, []))
        per_dir = {}
        cap = PER_DIR_FLAT.get(root)
        while items and want > 0:
            weights = [it[1][4] for it in items]
            i = rng.choices(range(len(items)), weights=weights)[0]
            rel, _sc = items.pop(i)
            d = os.path.dirname(rel)
            limit = cap if (cap and d == root) else PER_DIR
            if per_dir.get(d, 0) >= limit:
                continue
            per_dir[d] = per_dir.get(d, 0) + 1
            queue.append(rel)
            want -= 1
    rng.shuffle(queue)
    with open(os.path.join(HERE, "queue.txt"), "w") as f:
        f.write("# The draw of the 2026-11-30 fresh hunt, in the order agents take it.\n")
        for rel in queue:
            f.write(rel + "\n")
    print("covered already:", len(done))
    for root in QUOTA:
        n = len(pool.get(root, []))
        q = sum(1 for r in queue if r.startswith(root + "/"))
        print(f"{root:9s} pool {n:5d}  queue {q:3d}")
    print("queue:", len(queue))


main()
