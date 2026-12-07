#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <scotch.h>
#define NX 8
#define N (NX*NX)
static SCOTCH_Num verttab[N+1], edgetab[4*N];
static SCOTCH_Graph g;
static void mkgraph (void) {
  SCOTCH_Num e = 0;
  for (int i = 0; i < N; i ++) {
    int x = i % NX, y = i / NX;
    verttab[i] = e;
    if (x > 0) edgetab[e ++] = i - 1;
    if (x < NX-1) edgetab[e ++] = i + 1;
    if (y > 0) edgetab[e ++] = i - NX;
    if (y < NX-1) edgetab[e ++] = i + NX;
  }
  verttab[N] = e;
  SCOTCH_graphInit (&g);
  SCOTCH_graphBuild (&g, 0, N, verttab, NULL, NULL, NULL, e, edgetab, NULL);
  printf ("graphCheck=%d\n", SCOTCH_graphCheck (&g));
}
static void hist (const char *s, SCOTCH_Num *p) {
  int h[8] = {0}, neg = 0, oth = 0;
  for (int i = 0; i < N; i ++) { if (p[i] < 0) neg ++; else if (p[i] < 8) h[p[i]] ++; else oth ++; }
  printf ("%s: neg=%d other=%d parts=[%d %d %d %d %d %d %d %d]\n", s, neg, oth, h[0],h[1],h[2],h[3],h[4],h[5],h[6],h[7]);
}
static void map1 (const char *str) {
  SCOTCH_Strat s; SCOTCH_Num part[N]; int r1, r2;
  for (int i = 0; i < N; i ++) part[i] = -7;
  SCOTCH_stratInit (&s);
  r1 = SCOTCH_stratGraphMap (&s, str);
  r2 = SCOTCH_graphPart (&g, 4, &s, part);
  printf ("map strat \"%s\": set=%d part=%d ", str, r1, r2); hist ("", part);
  SCOTCH_stratExit (&s);
}
static void ord1 (const char *str) {
  SCOTCH_Strat s; SCOTCH_Num perm[N], peri[N], cblk; int r1, r2, id = 1;
  SCOTCH_stratInit (&s);
  r1 = SCOTCH_stratGraphOrder (&s, str);
  r2 = SCOTCH_graphOrder (&g, &s, perm, peri, &cblk, NULL, NULL);
  for (int i = 0; i < N; i ++) if (perm[i] != i) id = 0;
  printf ("order strat \"%s\": set=%d order=%d identity=%d cblknbr=%d\n", str, r1, r2, id, (int) cblk);
  SCOTCH_stratExit (&s);
}
int main (int argc, char **argv) {
  const char *t = argv[1];
  mkgraph ();
  if (!strcmp (t, "save")) {
    SCOTCH_Strat s; SCOTCH_stratInit (&s);
    printf ("calling stratSave on fresh strat\n"); fflush (stdout);
    printf ("ret=%d\n", SCOTCH_stratSave (&s, stdout));
  }
  else if (!strcmp (t, "empty")) { map1 (""); ord1 (""); }
  else if (!strcmp (t, "implicit")) { map1 ("r"); map1 ("m"); ord1 ("n"); ord1 ("c"); 
    SCOTCH_Strat s; SCOTCH_Num part[N]; SCOTCH_stratInit (&s); SCOTCH_graphPart (&g, 4, &s, part); hist ("default strat", part); }
  else if (!strcmp (t, "failparse")) {
    SCOTCH_Strat s; SCOTCH_Num part[N]; int r;
    SCOTCH_stratInit (&s);
    r = SCOTCH_stratGraphMap (&s, "r{sep=h{pass=1}}"); printf ("set valid=%d\n", r);
    SCOTCH_stratSave (&s, stdout); printf ("\n");
    r = SCOTCH_stratGraphMap (&s, "zzz{{"); printf ("set invalid=%d inner ptr=%p\n", r, *(void **) &s);
    r = SCOTCH_graphPart (&g, 4, &s, part); printf ("part=%d\n", r); hist ("after failed parse", part);
    printf ("strategy now: "); SCOTCH_stratSave (&s, stdout); printf ("\n");
  }
  else if (!strcmp (t, "build")) {
    SCOTCH_Num fl[] = { 0, SCOTCH_STRATSPEED, SCOTCH_STRATQUALITY };
    const char *nm[] = { "0", "SPEED", "QUALITY" };
    for (int k = 0; k < 2; k ++) for (int i = 0; i < 3; i ++) {
      SCOTCH_Strat s; char *buf = NULL; size_t sz = 0; FILE *f = open_memstream (&buf, &sz);
      SCOTCH_stratInit (&s);
      if (k == 0) SCOTCH_stratGraphMapBuild (&s, fl[i], 4, 0.05); else SCOTCH_stratGraphOrderBuild (&s, fl[i], 0, 0.2);
      SCOTCH_stratSave (&s, f); fclose (f);
      unsigned h = 5381; for (size_t j = 0; j < sz; j ++) h = h * 33 + (unsigned char) buf[j];
      printf ("%s flag=%s len=%zu hash=%08x\n", k ? "OrderBuild" : "MapBuild", nm[i], sz, h);
      free (buf); SCOTCH_stratExit (&s);
    }
  }
  else if (!strcmp (t, "bipart")) {
    SCOTCH_Strat s; SCOTCH_stratInit (&s);
    printf ("ret=%d\n", SCOTCH_stratGraphBipart (&s, "zzz{{"));
  }
  else if (!strcmp (t, "fixed")) {
    SCOTCH_Num v = atoi (argv[2]); int remap = atoi (argv[3]);
    SCOTCH_Strat s; SCOTCH_Num part[N], paro[N]; SCOTCH_Arch a; int r;
    SCOTCH_stratInit (&s); SCOTCH_archInit (&a); SCOTCH_archCmplt (&a, 4);
    for (int i = 0; i < N; i ++) { part[i] = -1; paro[i] = (i % NX) / 2; }
    part[0] = 0; part[N-1] = 3; part[5] = v; part[20] = v;
    if (remap) r = SCOTCH_graphRemapFixed (&g, &a, paro, 0.5, NULL, &s, part);
    else       r = SCOTCH_graphMapFixed (&g, &a, &s, part);
    printf ("%s with part[5]=part[20]=%d: ret=%d part[0]=%d part[63]=%d part[5]=%d part[20]=%d ", remap ? "RemapFixed" : "MapFixed", (int) v, r, (int) part[0], (int) part[N-1], (int) part[5], (int) part[20]);
    hist ("", part);
  }
  return 0;
}
