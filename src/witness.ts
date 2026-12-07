// bun run witness [id…] --trees <root> | --tree <flavour>=<path>…
//
// Builds and runs the test witnesses (witnesses/<project>/tests/<bug id>/test.toml)
// against a built upstream tree, and prints one verdict per bug: red while the
// bug is there, green once it is not.  The format is in
// witnesses/scotch/tests/README.md.  It reads data/ and writes nothing there.
import { closeSync, existsSync, mkdirSync, mkdtempSync, openSync, readFileSync, readdirSync, rmSync, statSync } from "node:fs";
import { tmpdir } from "node:os";
import { basename, join, resolve } from "node:path";
import { ROOT, bugs as loadBugs, readToml } from "./lib";

export const FLAVOURS = ["asan", "asan64", "plain", "tsan"];
export const SHOWS = ["exit", "sanitizer", "signal", "timeout"];
export const UPSTREAM = ["fits", "needs-sanitizer", "needs-shim", "no"];
const SANITIZER = /ERROR: AddressSanitizer|AddressSanitizer:DEADLYSIGNAL|ERROR: LeakSanitizer|WARNING: ThreadSanitizer|runtime error:/;
const SKIP = 77;
const RESERVED = ["dir", "tree", "tmp"];

type Case = { name: string; cmd: string[]; env?: Record<string, string>; mpi?: number; timeout?: number };
export type Test = {
  id: string; dir: string; project: string; bug: string; title: string; tree: string; shows: string;
  programs: Record<string, string[]>; mpi: number; internal: boolean; libs: string[]; preload: string[]; leaks: boolean;
  timeout: number; upstream: string; cases: Case[]; problems: string[];
  presence: Record<string, string>;                // of the bug, by version: what --at compares with
};
type CaseResult = { name: string; verdict: "green" | "red" | "skip"; how: string; line: string; seconds: number; command: string };
type Result = { id: string; tree: string; verdict: "green" | "red" | "skip" | "error" | "no-tree"; how: string; cases: CaseResult[]; note: string };

// ---- loading ----

export function testDirs(): string[] {
  const out: string[] = [];
  const base = join(ROOT, "witnesses");
  for (const project of readdirSync(base).sort()) {
    const tests = join(base, project, "tests");
    if (!existsSync(tests)) continue;
    for (const n of readdirSync(tests).sort()) if (existsSync(join(tests, n, "test.toml"))) out.push(join(tests, n));
  }
  return out;
}

export async function loadTest(dir: string, byUuid: Map<string, any>): Promise<Test> {
  const t = await readToml(join(dir, "test.toml"));
  const problems: string[] = [];
  const id = basename(dir);
  const bug = byUuid.get(t.bug);
  if (!bug) problems.push(`bug = "${t.bug}" names no bug`);
  else if (bug.id !== id) problems.push(`the directory is ${id} but ${t.bug} is ${bug.id}`);
  if (!t.title) problems.push("no title");
  if (!FLAVOURS.includes(t.tree)) problems.push(`tree = "${t.tree}": one of ${FLAVOURS.join(", ")}`);
  if (!SHOWS.includes(t.shows)) problems.push(`shows = "${t.shows}": one of ${SHOWS.join(", ")}`);
  if (!UPSTREAM.includes(t.upstream)) problems.push(`upstream = "${t.upstream}": one of ${UPSTREAM.join(", ")}`);
  // One program, {test}, from `sources`; or several, each {its name}, from the [program] table.
  const programs: Record<string, string[]> = { ...(t.program ?? {}) };
  if (t.sources) programs.test = t.sources;
  for (const [name, files] of Object.entries(programs)) {
    if (RESERVED.includes(name) || !/^[a-z][a-z0-9_]*$/.test(name)) problems.push(`program name "${name}"`);
    if (!Array.isArray(files) || !files.length) problems.push(`program ${name}: a list of source files`);
  }
  for (const f of [...Object.values(programs).flat(), ...(t.preload ?? [])]) if (!existsSync(join(dir, f))) problems.push(`${f}: no such file`);
  const cases: Case[] = t.case ?? [];
  if (!cases.length) problems.push("no [[case]]");
  const names = new Set<string>();
  for (const c of cases) {
    if (!c.name || names.has(c.name)) problems.push(`case name missing or repeated: ${c.name}`);
    names.add(c.name);
    if (!Array.isArray(c.cmd) || !c.cmd.length) problems.push(`case ${c.name}: cmd must be a list`);
    else if (!programs.test && c.cmd.some(a => a.includes("{test}"))) problems.push(`case ${c.name}: {test} without sources`);
  }
  return {
    id, dir, project: basename(resolve(dir, "../..")), bug: t.bug, title: t.title ?? "", tree: t.tree, shows: t.shows,
    programs, mpi: t.mpi ?? 0, internal: t.internal ?? false, libs: t.libs ?? [], preload: t.preload ?? [],
    leaks: t.leaks ?? false, timeout: t.timeout ?? 20, upstream: t.upstream, cases, problems,
    presence: bug?.presence ?? {},
  };
}

// ---- a built Scotch tree: its compiler and flags, as src/check/Makefile uses them ----

function makeInc(tree: string): Record<string, string> {
  const vars: Record<string, string> = {};
  const text = readFileSync(join(tree, "src/Makefile.inc"), "utf8").replace(/\\\n/g, " ");
  for (const line of text.split("\n")) {
    const m = line.match(/^([A-Za-z_][A-Za-z0-9_]*)\s*(\+=|:=|\?=|=)\s*(.*)$/);
    if (m) vars[m[1]] = m[2] === "+=" ? `${vars[m[1]] ?? ""} ${m[3]}`.trim() : m[3].trim();
  }
  const expand = (s: string, depth = 0): string => depth > 8 ? s : s.replace(/\$\((\w+)\)/g, (_, k) => expand(vars[k] ?? "", depth + 1));
  for (const k of Object.keys(vars)) vars[k] = expand(vars[k]);
  return vars;
}
const words = (s: string | undefined) => (s ?? "").split(/\s+/).filter(Boolean);

// stdout and stderr go to one file: lines stay in the order they were written, and a process that
// outlives the timeout cannot keep the runner waiting on a pipe.
let logs = 0;
async function run(argv: string[], cwd: string, env: Record<string, string>, logDir: string) {
  const start = Date.now();
  const log = join(logDir, `.log-${process.pid}-${logs++}`);
  const fd = openSync(log, "a");
  const p = Bun.spawn(argv, { cwd, env, stdout: fd, stderr: fd, stdin: "ignore" });
  const code = await p.exited;
  closeSync(fd);
  const out = readFileSync(log, "utf8");
  rmSync(log, { force: true });
  return { code, out, seconds: (Date.now() - start) / 1000 };
}
// Removes a build or working directory, also when a test copied read-only files of a tree into it.
function remove(dir: string) {
  if (!existsSync(dir)) return;
  Bun.spawnSync(["chmod", "-R", "u+w", dir]);
  try { rmSync(dir, { recursive: true, force: true }); } catch { /* what stays is in the build directory, not in the repository */ }
}
const quote = (argv: string[]) => argv.map(a => /^[\w@%+=:,./-]+$/.test(a) ? a : `'${a.replace(/'/g, `'\\''`)}'`).join(" ");

async function build(t: Test, tree: string, out: string, verbose: boolean): Promise<string> {
  const env = process.env as Record<string, string>;
  for (const f of t.preload) {
    const argv = ["gcc", "-O0", "-g", "-fPIC", "-shared", "-o", join(out, basename(f).replace(/\.c$/, ".so")), join(t.dir, f), "-ldl"];
    if (verbose) console.log(`  $ ${quote(argv)}`);
    const r = await run(argv, t.dir, env, out);
    if (r.code !== 0) return `${f} does not build:\n${r.out}`;
  }
  if (!Object.keys(t.programs).length) return "";
  const inc = makeInc(tree);
  const cc = t.mpi ? inc.CCP : inc.CCS;
  if (!cc) return `${tree}/src/Makefile.inc names no ${t.mpi ? "CCP" : "CCS"}`;
  const libs = [...t.libs.map(l => `-l${l}`), ...(t.mpi ? ["-lptscotch", "-lscotch", "-lptscotcherr"] : ["-lscotch", "-lscotcherr"])];
  for (const [name, sources] of Object.entries(t.programs)) {
    const argv = [
      ...words(cc), ...words(inc.CFLAGS), ...(t.mpi ? ["-DSCOTCH_PTSCOTCH"] : []), `-I${tree}/include`, ...(t.internal ? [`-I${tree}/src/check`] : []), `-I${t.dir}`,
      `-L${tree}/lib`, `-Wl,-rpath,${tree}/lib`, ...sources.map(s => join(t.dir, s)), "-o", join(out, name), ...libs, ...words(inc.LDFLAGS),
    ];
    if (verbose) console.log(`  $ ${quote(argv)}`);
    const r = await run(argv, t.dir, env, out);
    if (r.code !== 0) return `${name} does not build:\n${r.out}`;
  }
  return "";
}

async function runCase(t: Test, c: Case, tree: string, out: string, verbose: boolean, extra: string[]): Promise<CaseResult> {
  const tmp = mkdtempSync(join(out, `${c.name.replace(/[^\w.-]/g, "_")}-`));
  const fill = (s: string) => Object.keys(t.programs).reduce((x, name) => x.replaceAll(`{${name}}`, join(out, name)), s)
    .replaceAll("{dir}", t.dir).replaceAll("{tree}", tree).replaceAll("{tmp}", tmp);
  const seconds = c.timeout ?? t.timeout, mpi = c.mpi ?? t.mpi;
  // What only the program must see goes through env(1), after timeout and mpirun.
  // A script is not preloaded into (its shell, a compiler it runs): it gets the list in WITNESS_PRELOAD.
  const own: Record<string, string> = { ...(c.env ?? {}) };
  const preload = [...extra, ...t.preload.map(f => join(out, basename(f).replace(/\.c$/, ".so")))].join(":");
  if (preload) own[["sh", "bash"].includes(c.cmd[0]) ? "WITNESS_PRELOAD" : "LD_PRELOAD"] = preload;
  const argv = [
    "timeout", "-k", "5", String(seconds), ...(mpi ? ["mpirun", "--oversubscribe", "-np", String(mpi)] : []),
    "env", ...Object.entries(own).map(([k, v]) => `${k}=${fill(String(v))}`), ...c.cmd.map(fill),
  ];
  const env = {
    ...(process.env as Record<string, string>),
    LD_LIBRARY_PATH: [join(tree, "lib"), process.env.LD_LIBRARY_PATH].filter(Boolean).join(":"),
    // A preloaded library comes before the ASan runtime in the library list, which ASan refuses unless told.
    ASAN_OPTIONS: `detect_leaks=${t.leaks ? 1 : 0}${preload ? ":verify_asan_link_order=0" : ""}`,
    UBSAN_OPTIONS: "halt_on_error=1:print_stacktrace=1",
    TSAN_OPTIONS: "halt_on_error=1",
  };
  if (verbose) console.log(`  $ ${quote(argv)}`);
  // No core file: a crash is told by its signal, and the working directory is removed anyway.
  const r = await run(["sh", "-c", 'ulimit -c 0; exec "$@"', "sh", ...argv], tmp, env, out);
  remove(tmp);
  r.out = r.out.replace(/\0/g, "");               // Open MPI ends what it prints after MPI_Abort with a NUL byte
  // mpirun frames what it has to say about a failed process between two rows of dashes: not the telling line.
  const lines = r.out.replace(/^-{20,}\n[^]*?\n-{20,}$/gm, "").split("\n").map(l => l.trim()).filter(l => l && !/PMIX ERROR|^\[[^\]]*\] PRTE |Abort is in progress|hit ctrl-c again/.test(l));
  // SCOTCH_errorPrint starts its lines with the path of the program: keep its name only.
  const raw = r.out.split("\n").map(l => l.trim()).filter(l => l && !/^[-=]{20,}$/.test(l));
  const telling = (lines.find(l => SANITIZER.test(l)) ?? lines.find(l => /^fishim: .*signal \d+/.test(l)) ?? lines.at(-1) ?? raw.find(l => /MPI_ERR|MPI_ABORT|exited on signal/.test(l)) ?? raw.at(-1) ?? "").replace(/^(?:\.\.\.)?[^\s:]*\/([^\s:\/]+(?:\(\d+\))?: (?:ERROR|WARNING): )/, "$1");
  let verdict: CaseResult["verdict"] = "red", how = `exit ${r.code}`;
  if (r.code === 0) { verdict = "green"; how = ""; }
  else if (r.code === SKIP) { verdict = "skip"; how = "skipped"; }
  else if (r.code === 124 || (r.code === 137 && r.seconds >= seconds)) how = "timeout";
  else if (SANITIZER.test(r.out)) how = "sanitizer";
  else if (r.code > 128) how = `signal ${r.code - 128}`;
  if (verbose) {                                   // a sanitizer report from its first line (its end is a legend), else the end of the output
    const all = r.out.trimEnd().split("\n"), first = all.findIndex(l => SANITIZER.test(l));
    const shown = verdict === "green" ? all.slice(-6) : first >= 0 ? all.slice(Math.max(0, first - 3), first + 30) : all.slice(-25);
    console.log(shown.map(l => `    ${l}`).join("\n"));
  }
  return { name: c.name, verdict, how, line: telling.slice(0, 200), seconds: r.seconds, command: quote(argv) };
}

const kind = (how: string) => how.startsWith("exit") ? "exit" : how.startsWith("signal") ? "signal" : how;

async function runTest(t: Test, trees: Map<string, string>, buildRoot: string, verbose: boolean, extra: string[]): Promise<Result> {
  const res: Result = { id: t.id, tree: t.tree, verdict: "error", how: "", cases: [], note: "" };
  if (t.problems.length) return { ...res, note: t.problems.join("; ") };
  const tree = trees.get(t.tree);
  if (!tree) return { ...res, verdict: "no-tree", note: `no ${t.tree} tree given` };
  if (Object.keys(t.programs).length && !existsSync(join(tree, "src/Makefile.inc"))) return { ...res, note: `${tree}: no src/Makefile.inc (a Makefile-built tree is needed)` };
  const out = join(buildRoot, new Bun.CryptoHasher("sha256").update(tree).digest("hex").slice(0, 10), t.id);
  remove(out);
  mkdirSync(out, { recursive: true });
  if (verbose) console.log(`${t.id}: ${tree}`);
  const failed = await build(t, tree, out, verbose);
  if (failed) return { ...res, note: failed };
  for (const c of t.cases) res.cases.push(await runCase(t, c, tree, out, verbose, extra));
  const red = res.cases.filter(c => c.verdict === "red");
  res.verdict = red.length ? "red" : res.cases.every(c => c.verdict === "skip") ? "skip" : "green";
  res.how = [...new Set(red.map(c => kind(c.how)))].join("+");
  if (red.length && !red.some(c => kind(c.how) === t.shows)) res.note = `red by ${res.how}, test.toml says shows = "${t.shows}"`;
  return res;
}

// ---- command line ----

if (import.meta.main) {
  const args = process.argv.slice(2);
  const opt = (name: string) => { const i = args.indexOf(name); return i < 0 ? undefined : args.splice(i, 2)[1]; };
  const flag = (name: string) => { const i = args.indexOf(name); if (i >= 0) args.splice(i, 1); return i >= 0; };
  const trees = new Map<string, string>();
  const root = opt("--trees");
  if (root) for (const f of FLAVOURS) if (existsSync(join(root, f))) trees.set(f, resolve(root, f));
  for (let t; (t = opt("--tree")) !== undefined;) {
    if (!t.includes("=")) { for (const f of FLAVOURS) trees.set(f, resolve(t)); continue; }   // one tree for every flavour
    const [f, ...p] = t.split("=");
    if (!FLAVOURS.includes(f) || !p.length) { console.error(`--tree ${t}: write <path> or <flavour>=<path>, flavour one of ${FLAVOURS.join(", ")}`); process.exit(2); }
    trees.set(f, resolve(p.join("=")));
  }
  const expect = opt("--expect"), buildRoot = resolve(opt("--build") ?? join(tmpdir(), "bugs-witness")), jobs = Number(opt("-j") ?? 4);
  const list = flag("--list"), verbose = flag("-v"), json = flag("--json");
  const at = opt("--at");
  // --preload <lib.so>: a library loaded over the tree's, into every test program: a fix to try.
  const extra: string[] = [];
  for (let l; (l = opt("--preload")) !== undefined;) {
    if (!existsSync(l)) { console.error(`--preload ${l}: no such file`); process.exit(2); }
    extra.push(resolve(l));
  }
  if (expect && expect !== "red" && expect !== "green") { console.error("--expect red|green"); process.exit(2); }
  if (expect && at) { console.error("--expect or --at, not both"); process.exit(2); }
  // What a test should say: --expect for all of them, or with --at <version> what the bug's record
  // says of that version (present and partially-fixed: red; fixed and absent: green; nothing: no expectation).
  const want = (t: Test): string | undefined => expect ?? (at === undefined ? undefined
    : ["present", "partially-fixed"].includes(t.presence[at]) ? "red" : ["fixed", "absent"].includes(t.presence[at]) ? "green" : undefined);

  const byUuid = new Map((await loadBugs()).map(b => [b.uuid, b]));
  const all = await Promise.all(testDirs().map(d => loadTest(d, byUuid)));
  const wanted = args.map(a => existsSync(join(a, "test.toml")) ? basename(resolve(a)) : a);
  const unknown = wanted.filter(w => !all.some(t => t.id === w));
  if (unknown.length) { console.error(`no test for: ${unknown.join(", ")}`); process.exit(2); }
  const tests = wanted.length ? all.filter(t => wanted.includes(t.id)) : all;

  if (list) {
    for (const t of tests) console.log(`${t.id.padEnd(46)} ${t.tree.padEnd(7)} ${(t.mpi ? `mpi ${t.mpi}` : "").padEnd(6)} ${t.shows.padEnd(10)} ${t.upstream.padEnd(16)} ${t.cases.length} case${t.cases.length > 1 ? "s" : " "}${t.problems.length ? `  PROBLEM: ${t.problems.join("; ")}` : ""}`);
    console.log(`${tests.length} tests`);
    process.exit(tests.some(t => t.problems.length) ? 1 : 0);
  }
  if (!trees.size) { console.error("usage: bun run witness [id…] --trees <root with asan/ plain/ …> | --tree <flavour>=<built tree>…  [--expect red|green | --at <version>] [--preload fix.so] [--build dir] [-j n] [-v] [--json] [--list]"); process.exit(2); }

  const results: Result[] = new Array(tests.length);
  let next = 0;
  await Promise.all(Array.from({ length: Math.max(1, verbose ? 1 : jobs) }, async () => {
    for (let i; (i = next++) < tests.length;) results[i] = await runTest(tests[i], trees, buildRoot, verbose, extra);
  }));

  if (json) console.log(JSON.stringify(results, null, 1));
  else for (const r of results) {
    const red = r.cases.filter(c => c.verdict === "red").length, skipped = r.cases.filter(c => c.verdict === "skip").length;
    const counts = r.cases.length > 1 ? `${red}/${r.cases.length} cases red${skipped ? `, ${skipped} skipped` : ""}` : "";
    console.log(`${r.id.padEnd(46)} ${r.verdict.padEnd(7)} ${r.how.padEnd(10)} ${counts}${r.note ? `  ${r.note.split("\n")[0]}` : ""}`);
    if (r.verdict === "error" && r.note.includes("\n")) console.log(r.note.split("\n").slice(1, 12).map(l => `    ${l}`).join("\n"));
    if (r.cases.length > 1 || r.verdict === "red") for (const c of r.cases) console.log(`  ${c.name.padEnd(28)} ${c.verdict.padEnd(6)} ${c.how.padEnd(10)} ${c.verdict === "green" ? "" : c.line}`);
  }
  const count = (v: string) => results.filter(r => r.verdict === v).length;
  const summary = ["red", "green", "skip", "no-tree", "error"].map(v => `${count(v)} ${v}`).join(", ");
  const wants = tests.map(want);
  const bad = results.filter((r, i) => r.verdict === "error" || (wants[i] && r.verdict !== wants[i] && r.verdict !== "no-tree" && r.verdict !== "skip"));
  const told = expect ? `expected ${expect}` : at ? `expected what the records say of ${at} (${wants.filter(w => w === "red").length} red, ${wants.filter(w => w === "green").length} green, ${wants.filter(w => !w).length} not said)` : "";
  if (!json) for (const r of bad) if (r.verdict !== "error") console.log(`  not as expected: ${r.id} is ${r.verdict}, expected ${wants[results.indexOf(r)]}`);
  (json ? console.error : console.log)(`witness: ${results.length} tests: ${summary}${told ? `; ${told}: ${bad.length ? `${bad.length} not as expected` : "ok"}` : ""}`);
  process.exit(bad.length ? 1 : 0);
}
