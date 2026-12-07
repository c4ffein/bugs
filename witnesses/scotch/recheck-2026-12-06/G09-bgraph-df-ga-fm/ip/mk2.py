import sys
mode, src, dst = sys.argv[1:4]
s = open(src).read()
def rep(a, b):
    global s
    assert s.count(a) >= 1, a
    s = s.replace(a, b, 1)
rep('#include "bgraph_bipart_df.h"\n', '#include "bgraph_bipart_df.h"\n#include <stdlib.h>\n#include <unistd.h>\n')
if mode == 'late':   # PS2-G09-5: thread LATE_THRD is slow to test the flag after the first barrier; thread NAN_THRD overflows in first pass
    D = '  if (getenv ("LATE_THRD") && (atoi (getenv ("LATE_THRD")) == thrdnum) && (grafptr->veextax != NULL)) usleep (300000);\n'
    for a in ('  if (loopptr->abrtval == 1) {                    /* If any process decided to quit */', '  if ((loopptr->abrtval != 0) ||                  /* If any process decided to quit */'):
        if a in s:
            rep(a, D + a); break
    else: raise SystemExit('no site')
    rep('        if (isnan (diffval)) {', '        if (getenv ("NAN_THRD") && (atoi (getenv ("NAN_THRD")) == thrdnum) && (passnum == loopptr->passnbr) && (grafptr->veextax != NULL)) { if (vertnum == vertbas) fprintf (stderr, "INJECT NaN thrd=%d first pass\\n", thrdnum); diffval = NAN; }\n        if (isnan (diffval)) {')
else:                # PS3-G09-1: thread 1 always reports the inconsistency, thread 0 sleeps after its allocation
    rep('      if (((veexval >= 0) && (veexval1 != 0)) ||', '      if ((thrdnum == 1) || ((veexval >= 0) && (veexval1 != 0)) ||')
    rep('  ielstax -= vertbas;', '  if (thrdnum == 0) usleep (300000);\n  ielstax -= vertbas;')
open(dst, 'w').write(s)
