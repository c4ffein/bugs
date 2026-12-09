// bun run trees <dest> [<tree>…] [--list]      e.g.  bun run trees hunts/.cache
//
// Builds, under <dest>, the Scotch trees the test witnesses
// (witnesses/scotch/tests/) were written on, from an upstream checkout and from
// what this repository holds: what `bun run witness --trees` and `--tree` are
// given. Nothing else under hunts/.cache/ is needed by the tests, and this is
// how to get the trees back.
//
//   infra18/asan  infra18/asan64  infra18/plain  infra18/tsan      v7.0.18
//   infra18/patched     v7.0.18 with data/reports/scotch/7.0.18/series, built as asan
//   infra17/asan        v7.0.17
//   infra16/asan  infra16/plain                                    v7.0.16
//   old/v7.0.10-plain  old/v7.0.11-plain  old/v7.0.12-asan  old/v7.0.13-plain
//                       for the tests of bugs that no later release has: the
//                       sequential library only, and for 7.0.13 the parallel
//                       one as well
//
// Without <tree>, all of them. A tree that is built is left alone; one that is
// there and not built (a build that failed or was interrupted) is an error. A
// built tree is made read-only, because a test must never write in one
// (chmod -R u+w undoes it). --list builds nothing: it says what is there.
//
// The upstream checkout is $SCOTCH_GIT, by default hunts/.cache/scotch:
//   git clone https://gitlab.inria.fr/scotch/scotch.git hunts/.cache/scotch
// It is only read (git archive), and each tag must be the commit named below.
// Needs git, tar, gcc, an MPI (mpicc), make, flex, bison, zlib and patch. A
// tree takes a minute or two; they are built one after the other, and each
// without make -j, which Scotch's Makefiles do not stand.
import { closeSync, existsSync, mkdirSync, openSync, readFileSync, readdirSync, writeFileSync } from "node:fs";
import { join, resolve } from "node:path";
import { ROOT } from "./lib";
import { FLAVOURS } from "./witness";

// The commit each tree of the 2026-12-07 run was built from.
export const COMMITS: Record<string, string> = {
  "v7.0.10": "7fd71f5eee1911b3b1c000dad1f880c0a0a41c2c",
  "v7.0.11": "626b88ce70edabb993bbee463f6c28ae2899af69",
  "v7.0.12": "b3ed1fa4920e0b9136bd8f348714cc769874a879",
  "v7.0.13": "92599392424321a6c5875c4f643987afa8c3c005",
  "v7.0.16": "ea5d15690c54aa8644b4cb7bab76099a70db693c",
  "v7.0.17": "b4801dbf5fbe52ba57db8ae26bcd00973fb2df68",
  "v7.0.18": "275a92121f8a5afb8b94089717fd97e6f55d53cb",
};

export type Tree = { tag: string; flavour: string; targets: string[]; patches?: string };
const FULL = ["scotch", "ptscotch", "esmumps", "ptesmumps"];
const SERIES = join(ROOT, "data/reports/scotch/7.0.18/series");
export const TREES: Record<string, Tree> = {
  "infra18/asan": { tag: "v7.0.18", flavour: "asan", targets: FULL },
  "infra18/asan64": { tag: "v7.0.18", flavour: "asan64", targets: FULL },
  "infra18/plain": { tag: "v7.0.18", flavour: "plain", targets: FULL },
  "infra18/tsan": { tag: "v7.0.18", flavour: "tsan", targets: FULL },
  "infra18/patched": { tag: "v7.0.18", flavour: "asan", targets: FULL, patches: SERIES },
  "infra17/asan": { tag: "v7.0.17", flavour: "asan", targets: FULL },
  "infra16/asan": { tag: "v7.0.16", flavour: "asan", targets: FULL },
  "infra16/plain": { tag: "v7.0.16", flavour: "plain", targets: FULL },
  "old/v7.0.10-plain": { tag: "v7.0.10", flavour: "plain", targets: ["scotch"] },
  "old/v7.0.11-plain": { tag: "v7.0.11", flavour: "plain", targets: ["scotch"] },
  "old/v7.0.12-asan": { tag: "v7.0.12", flavour: "asan", targets: ["scotch"] },
  "old/v7.0.13-plain": { tag: "v7.0.13", flavour: "plain", targets: ["scotch", "ptscotch"] },
};

// src/Makefile.inc of a flavour: all that tells the flavours apart. Byte for
// byte what the trees of the run were built with (test/trees.test.ts compares).
export function makefileInc(flavour: string): string {
  if (!FLAVOURS.includes(flavour)) throw new Error(`no flavour ${flavour}`);
  const san = flavour === "tsan" ? "-fsanitize=thread" : flavour === "plain" ? "" : "-fsanitize=address,undefined";
  const int = flavour === "asan64" ? 64 : 32;
  return [
    "EXE\t\t=", "LIB\t\t= .so", "OBJ\t\t= .o", "", "MAKE\t\t= make", "AR\t\t= gcc",
    `ARFLAGS\t\t= -shared ${san} -o`,
    "CAT\t\t= cat", "CCS\t\t= gcc", "CCP\t\t= mpicc", "CCD\t\t= mpicc", "FCS\t\t= gfortran",
    `CFLAGS\t\t= -O0 -g ${san} -fno-omit-frame-pointer -fPIC -U_FORTIFY_SOURCE` +
      " -DCOMMON_FILE_COMPRESS_GZ -DCOMMON_PTHREAD -DCOMMON_PTHREAD_AFFINITY_LINUX -DCOMMON_RANDOM_FIXED_SEED" +
      ` -DSCOTCH_MPI_ASYNC_COLL -DSCOTCH_PTHREAD -DSCOTCH_PTHREAD_MPI -DSCOTCH_RENAME -DIDXSIZE64 -DINTSIZE${int}`,
    "CLIBFLAGS\t= -shared -fPIC",
    `LDFLAGS\t\t= ${san} -lz -lm -lrt -pthread`,
    "CP\t\t= cp", "FLEX\t\t= flex", "LN\t\t= ln", "MKDIR\t\t= mkdir -p", "MV\t\t= mv", "RANLIB\t\t= echo", "BISON\t\t= bison", "",
  ].join("\n");
}

// What is at a tree's place. build.status is written as "<name> building"
// before anything else and as "<name> rc=<n> …" once make has returned, so a
// build that was interrupted is never taken for a built tree. A tree without
// the file was made by hand before it existed: its library is the evidence.
export function stateOf(tree: string): "missing" | "built" | "not built" {
  if (!existsSync(tree)) return "missing";
  const status = join(tree, "build.status");
  if (existsSync(status)) return /\brc=0\b/.test(readFileSync(status, "utf8")) ? "built" : "not built";
  return existsSync(join(tree, "lib/libscotch.so")) ? "built" : "not built";
}

class Failure extends Error {}
const run = (argv: string[], opts: { cwd?: string } = {}) => Bun.spawnSync(argv, { ...opts, stdin: "ignore", stdout: "pipe", stderr: "pipe" });

async function build(name: string, dest: string, upstream: string): Promise<string> {
  const { tag, flavour, targets, patches } = TREES[name];
  const tree = join(dest, name);
  const state = stateOf(tree);
  if (state === "built") return "there, left alone";
  if (state === "not built") throw new Failure(`${tree} is there but not built: remove it (chmod -R u+w first)`);

  const have = run(["git", "-C", upstream, "rev-parse", "--verify", "-q", `${tag}^{commit}`]).stdout.toString().trim();
  if (have !== COMMITS[tag]) throw new Failure(`${tag} is ${have || "missing"} in ${upstream}, not ${COMMITS[tag]}`);
  mkdirSync(tree, { recursive: true });
  const status = join(tree, "build.status");
  writeFileSync(status, `${name} building\n`);

  const git = Bun.spawn(["git", "-C", upstream, "archive", tag], { stdin: "ignore", stdout: "pipe", stderr: "inherit" });
  const tar = Bun.spawn(["tar", "-x", "-C", tree], { stdin: git.stdout, stdout: "inherit", stderr: "inherit" });
  const [gitRc, tarRc] = await Promise.all([git.exited, tar.exited]);
  if (gitRc !== 0 || tarRc !== 0) throw new Failure(`${name}: git archive ${tag} | tar failed (${gitRc}, ${tarRc})`);

  if (patches) {
    for (const p of readdirSync(patches).filter((f) => f.endsWith(".patch")).sort()) {
      const r = run(["patch", "-p1", "-s", "-F0", "--no-backup-if-mismatch", "-d", tree, "-i", join(patches, p)]);
      if (r.exitCode !== 0) throw new Failure(`${join(patches, p)} does not apply\n${r.stdout}${r.stderr}`.trimEnd());
    }
  }
  writeFileSync(join(tree, "src/Makefile.inc"), makefileInc(flavour));

  const log = join(tree, "build.log"), fd = openSync(log, "w"), start = Date.now();
  const make = Bun.spawn(["make", ...targets], { cwd: join(tree, "src"), stdin: "ignore", stdout: fd, stderr: fd });
  const rc = await make.exited;
  closeSync(fd);
  const seconds = Math.round((Date.now() - start) / 1000);
  writeFileSync(status, `${name} rc=${rc} ${seconds} s\n`);
  if (rc !== 0) throw new Failure(`${name} did not build, see ${log}`);
  run(["chmod", "-R", "a-w", tree]);
  return `built (${seconds} s)`;
}

if (import.meta.main) {
  const args = process.argv.slice(2);
  const list = args.includes("--list");
  const [destArg, ...names] = args.filter((a) => a !== "--list");
  const usage = "usage: bun run trees <dest> [<tree>…] [--list]      e.g.  bun run trees hunts/.cache\n" +
    `trees: ${Object.keys(TREES).join(" ")}\n` +
    "the upstream checkout is $SCOTCH_GIT, by default hunts/.cache/scotch (see the top of src/trees.ts)";
  if (!destArg || destArg.startsWith("-") || names.some((n) => n.startsWith("-"))) { console.error(usage); process.exit(2); }
  const unknown = names.filter((n) => !(n in TREES));
  if (unknown.length) { console.error(`trees: no tree ${unknown.join(", ")}\n${usage}`); process.exit(2); }
  const dest = resolve(destArg), wanted = names.length ? names : Object.keys(TREES);

  if (list) {
    for (const n of wanted) console.log(`${n.padEnd(20)} ${TREES[n].tag.padEnd(8)} ${TREES[n].flavour.padEnd(7)} ${stateOf(join(dest, n))}`);
    process.exit(0);
  }
  const upstream = resolve(process.env.SCOTCH_GIT ?? join(ROOT, "hunts/.cache/scotch"));
  if (wanted.some((n) => stateOf(join(dest, n)) === "missing")) {
    if (!existsSync(upstream)) { console.error(`trees: no upstream checkout at ${upstream} (see the top of src/trees.ts)`); process.exit(1); }
    const lacking = ["git", "tar", "patch", "make", "gcc", "mpicc", "flex", "bison"].filter((t) => !Bun.which(t));
    if (lacking.length) { console.error(`trees: not found: ${lacking.join(", ")}`); process.exit(1); }
  }
  for (const n of wanted) {
    try {
      console.log(`${n}: ${await build(n, dest, upstream)}`);
    } catch (e) {
      if (!(e instanceof Failure)) throw e;
      console.error(`trees: ${e.message}`);
      process.exit(1);
    }
  }
}
