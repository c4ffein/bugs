/* PS2-G10-3 probe: N x N quad mesh, every node duplicated (compressible), NODES FIRST (vnodbas = baseval, velmbas = baseval + nn),
** element loads placed right AFTER a large PROT_NONE region so that any under-read faults.
** usage: g103 N kind(1=elem loads) baseval [nodesfirst=1] */
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <scotch.h>
typedef SCOTCH_Num Num;
int main (int argc, char ** argv)
{
  int N = atoi (argv[1]), kind = atoi (argv[2]); Num b = atoi (argv[3]); int nf = (argc > 4) ? atoi (argv[4]) : 1;
  int ne = N * N, ng = (N + 1) * (N + 1), nn = 2 * ng, i, j, k, r;
  Num eb = nf ? b + nn : b, nb = nf ? b : b + ne;
  Num * vt = malloc ((ne + nn + 1) * sizeof (Num)), * cnt = calloc (ng, sizeof (Num)), * fill = calloc (nn, sizeof (Num)), * eg, * vlo = NULL, pos, tot;
  Num * perm, * peri; SCOTCH_Mesh m; SCOTCH_Strat s;
#define NS(i) { (i / N) * (N + 1) + i % N, (i / N) * (N + 1) + i % N + 1, (i / N + 1) * (N + 1) + i % N, (i / N + 1) * (N + 1) + i % N + 1 }
  for (i = 0; i < ne; i ++) { int ns[4] = NS (i); for (j = 0; j < 4; j ++) cnt[ns[j]] ++; }
  /* vertex index v (0-based): element e -> (eb - b) + e ; node n -> (nb - b) + n */
  pos = b;
  if (nf) { for (i = 0; i < nn; i ++) { vt[i] = pos; pos += cnt[i / 2]; } for (i = 0; i < ne; i ++) { vt[nn + i] = pos; pos += 8; } }
  else    { for (i = 0; i < ne; i ++) { vt[i] = pos; pos += 8; } for (i = 0; i < nn; i ++) { vt[ne + i] = pos; pos += cnt[i / 2]; } }
  vt[ne + nn] = pos; tot = pos - b; eg = malloc (tot * sizeof (Num));
  for (i = 0; i < ne; i ++) { int ns[4] = NS (i);
    for (j = 0; j < 4; j ++) for (k = 0; k < 2; k ++) { int n = 2 * ns[j] + k;
      eg[vt[(eb - b) + i] - b + 2 * j + k] = nb + n;
      eg[vt[(nb - b) + n] - b + fill[n] ++] = eb + i; } }
  if (kind & 1) { size_t pg = 4096, g = ((size_t) nn * sizeof (Num) / pg + 2) * pg, sz = ((size_t) ne * sizeof (Num) / pg + 1) * pg;
    char * p = mmap (0, g + sz, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); mprotect (p, g, PROT_NONE);
    vlo = (Num *) (p + g); for (i = 0; i < ne; i ++) vlo[i] = 1 + i % 3; }
  SCOTCH_meshInit (&m);
  if (SCOTCH_meshBuild (&m, eb, nb, ne, nn, vt, vt + 1, vlo, NULL, NULL, tot, eg) != 0) { puts ("build fail"); return (1); }
  if (SCOTCH_meshCheck (&m) != 0) { puts ("check fail"); return (1); }
  SCOTCH_stratInit (&s); if (getenv ("STRAT") != NULL) SCOTCH_stratMeshOrder (&s, getenv ("STRAT"));
  perm = malloc (nn * sizeof (Num)); peri = malloc (nn * sizeof (Num));
  r = SCOTCH_meshOrder (&m, &s, perm, peri, NULL, NULL, NULL);
  printf ("N=%d kind=%d base=%ld nodesfirst=%d order=%d\n", N, kind, (long) b, nf, r);
  return (r);
}
