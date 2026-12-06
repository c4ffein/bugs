# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# pick.py [K] — draw K candidates (default 5) from candidates.txt with the
# OS's entropy (random.SystemRandom: not seedable, not reproducible), and
# mark which are already claimed.  The only program a hunting agent runs.
#
#   python3 fresh-hunt-2026-11-09/pick.py 5
import os
import random
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
k = int(sys.argv[1]) if len(sys.argv) > 1 else 5
with open(os.path.join(HERE, "candidates.txt")) as f:
    pool = [line.strip() for line in f if line.strip() and not line.startswith("#")]
claims = os.path.join(HERE, "claims")
rng = random.SystemRandom()
for rank, path in enumerate(rng.sample(pool, min(k, len(pool))), 1):
    slug = path.replace("/", "__")
    taken = os.path.exists(os.path.join(claims, slug + ".claim"))
    print(f"{rank} {path} {'CLAIMED' if taken else 'free'} slug={slug}")
