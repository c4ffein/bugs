// bun run intake [run] [--pending] [--strict]
// What the hunts found, and what became of each finding (hunts/INTAKE.md).
//
// A run is a directory under hunts/ with an intake.toml: where its findings
// are written (`format`) and one [[item]] per finding that was reviewed,
// pointing at a bug (bug = "<uuid>") or setting it aside (dismissed =
// "<reason>").  A finding with no item is pending.
//
//   bun run intake                 one line per run
//   bun run intake <run>           that run only (a path under hunts/)
//   bun run intake --pending       also print, per pending finding, the item
//                                  to add once it is reviewed
//   bun run intake --strict        pending findings fail the check
//
// Errors always fail: an item for a finding that does not exist, an item that
// names no bug, a `where` that no longer matches its finding (the run's files
// moved under the triage), a run marked closed with findings still pending,
// and a record and its hunt that don't name each other: a bug an item maps to
// has a [[discovery]] with ref = "hunts/<run>#<key>", and such a ref names an
// item that maps to that bug.  A handoff may carry, per finding, a directory
// named after it (hunts/SENDING.md): its reproducer, and drafts of what to
// send upstream (issue.md, pr.md, patches).  A draft of a finding that became
// a bug is taken in as a submission whose `from` is "hunts/<run>#<key>", or it
// is an error: nothing a sender wrote is left behind in the run's directory.
// Like every script here it only reads; this is the one that reads hunts/.
import { existsSync, readdirSync, statSync } from "node:fs";
import { join, relative } from "node:path";
import { DATA, ROOT, UUID, bugs, readToml, walk } from "./lib";

export const HUNTS = join(ROOT, "hunts");

export type Finding = { key: string; where: string; project?: string; tier?: string; text: string; from: string };
export type Item = { key: string; where?: string; bug?: string; dismissed?: string };
export type Run = { dir: string; name: string; format: string; project?: string; closed: boolean; items: Item[] };

// Directories with an intake.toml, at most four levels down, never inside
// what a hunt fetched or built.
export function runDirs(root = HUNTS, depth = 4): string[] {
  let out: string[] = [];
  let names: string[];
  try { names = readdirSync(root); } catch { return out; }
  if (names.includes("intake.toml")) out.push(root);
  if (depth === 0) return out;
  for (const n of names.sort()) {
    if (n.startsWith(".") || n === "build" || n === "tests" || n === "node_modules") continue;
    const p = join(root, n);
    if (statSync(p).isDirectory()) out = out.concat(runDirs(p, depth - 1));
  }
  return out;
}

export async function readRun(dir: string): Promise<Run> {
  const t = await readToml(join(dir, "intake.toml"));
  return { dir, name: relative(HUNTS, dir), format: t.format, project: t.project, closed: t.closed === true, items: t.item ?? [] };
}

// The findings of a run, in the format its intake.toml names.
//   wiki      wiki/modules/<slug>.toml, one finding per [[suspect]]; the key
//             is <slug>#<n>, n counting that file's suspects from 1
//   findings  findings.toml, one finding per [[finding]]; the key is its id
export async function findingsOf(run: Run): Promise<Finding[]> {
  const out: Finding[] = [];
  if (run.format === "wiki") {
    const dir = join(run.dir, "wiki/modules");
    for (const f of readdirSync(dir).filter((n) => n.endsWith(".toml")).sort()) {
      const t = await readToml(join(dir, f));
      const slug = f.slice(0, -5);
      (t.suspect ?? []).forEach((s: any, i: number) => out.push({
        key: `${slug}#${i + 1}`, where: s.where ?? "", project: run.project, tier: s.confidence ? `suspect, ${s.confidence}` : "suspect",
        text: s.why ?? "", from: `wiki/modules/${f}` + (s.test ? `, ${s.test}` : ""),
      }));
    }
  } else if (run.format === "findings") {
    const t = await readToml(join(run.dir, "findings.toml"));
    for (const f of t.finding ?? []) out.push({
      key: f.id, where: f.where ?? "", project: f.project ?? run.project, tier: f.tier, text: f.title ?? "", from: "findings.toml",
    });
  } else throw new Error(`format must be "wiki" or "findings", not ${JSON.stringify(run.format)}`);
  return out;
}

export type Tally = { findings: Finding[]; mapped: number; dismissed: number; pending: Finding[]; problems: string[] };

export function tally(run: Run, findings: Finding[], bugUuids: Set<string>): Tally {
  const problems: string[] = [];
  const byKey = new Map<string, Finding>();
  for (const f of findings) {
    if (typeof f.key !== "string" || !f.key) problems.push(`a finding of ${f.from} has no key`);
    else if (byKey.has(f.key)) problems.push(`two findings share the key "${f.key}"`);
    else byKey.set(f.key, f);
  }
  const seen = new Set<string>();
  let mapped = 0, dismissed = 0;
  for (const it of run.items) {
    const f = byKey.get(it.key);
    if (!f) { problems.push(`item "${it.key}": no such finding`); continue; }
    if (seen.has(it.key)) { problems.push(`item "${it.key}" appears twice`); continue; }
    seen.add(it.key);
    if (it.where !== undefined && it.where !== f.where) problems.push(`item "${it.key}": its where no longer matches the finding's (${JSON.stringify(f.where)})`);
    const kinds = (["bug", "dismissed"] as const).filter((k) => typeof it[k] === "string");
    if (kinds.length !== 1) { problems.push(`item "${it.key}" needs exactly one of bug = "<uuid>", dismissed = "<reason>"`); continue; }
    if (it.bug !== undefined) {
      if (!UUID.test(it.bug) || !bugUuids.has(it.bug)) { problems.push(`item "${it.key}" maps to ${it.bug}, which is no bug`); continue; }
      mapped++;
    } else {
      if (!it.dismissed!.trim()) { problems.push(`item "${it.key}" is dismissed without a reason`); continue; }
      dismissed++;
    }
  }
  const pending = findings.filter((f) => !seen.has(f.key));
  if (run.closed && pending.length) problems.push(`marked closed with ${pending.length} findings pending`);
  return { findings, mapped, dismissed, pending, problems };
}

// What a finding's own directory holds, and which of it is a draft for upstream.
export const isDraft = (f: string) => /^(issue|pr)\.md$|\.patch$/.test(f);
export function carried(run: Run, key: string): string[] {
  const dir = join(run.dir, key);
  if (!/^[a-z0-9][a-z0-9-]*$/.test(key) || !existsSync(dir) || !statSync(dir).isDirectory()) return [];
  return walk(dir, "").map((p) => relative(dir, p));
}

// Drafts and submissions name each other.  `froms` is every submission's
// `from`, by submission id; `files` says what a finding's directory holds.
export function draftsTaken(runs: Run[], keys: Map<string, Set<string>>, froms: Map<string, string>, files = carried): Map<string, string[]> {
  const out = new Map<string, string[]>(runs.map((r) => [r.name, []]));
  const say = (run: string, m: string) => out.set(run, [...(out.get(run) ?? []), m]);
  const taken = new Set(froms.values());
  for (const run of runs) for (const it of run.items) {
    const drafts = it.bug ? files(run, it.key).filter(isDraft) : [];
    if (drafts.length && !taken.has(`hunts/${run.name}#${it.key}`)) say(run.name, `item "${it.key}": the handoff carries ${drafts.join(", ")}, and no submission has from = "hunts/${run.name}#${it.key}"`);
  }
  for (const [id, from] of froms) {
    const m = String(from).match(/^hunts\/([^#]+)#(.+)$/);
    if (!m || !keys.has(m[1])) say(m?.[1] ?? String(from), `submission ${id} is from ${from}: no such run`);
    else if (!keys.get(m[1])!.has(m[2])) say(m[1], `submission ${id} is from ${from}: no such finding`);
  }
  return out;
}

// The record and the hunt name each other.  `runs` is every run, so a ref to
// a run that is not there is caught too.
type Found = { uuid: string; id: string; discovery?: { ref?: string }[] };
export function provenance(runs: Run[], all: Found[]): Map<string, string[]> {
  const out = new Map<string, string[]>(runs.map((r) => [r.name, []]));
  const say = (run: string, m: string) => out.set(run, [...(out.get(run) ?? []), m]);
  const refs = new Map<string, string[]>();   // uuid -> its hunts/ refs
  for (const b of all) {
    for (const d of b.discovery ?? []) {
      const m = String(d.ref ?? "").match(/^hunts\/([^#]+)#(.+)$/);
      if (!m) continue;
      refs.set(b.uuid, [...(refs.get(b.uuid) ?? []), d.ref!]);
      const run = runs.find((r) => r.name === m[1]);
      if (!run) say(m[1], `${b.id} was discovered by ${d.ref}: no such run`);
      else if (!run.items.some((it) => it.key === m[2] && it.bug === b.uuid)) say(run.name, `${b.id} was discovered by ${d.ref}, but no item "${m[2]}" maps to it`);
    }
  }
  for (const run of runs) {
    for (const uuid of new Set(run.items.map((it) => it.bug).filter((u): u is string => typeof u === "string"))) {
      const b = all.find((x) => x.uuid === uuid);
      if (b && !(refs.get(uuid) ?? []).some((r) => r.startsWith(`hunts/${run.name}#`))) say(run.name, `${b.id} has no [[discovery]] with ref = "hunts/${run.name}#<key>"`);
    }
  }
  return out;
}

const q = (s: string) => JSON.stringify(s);

if (import.meta.main) {
  const args = process.argv.slice(2);
  const showPending = args.includes("--pending"), strict = args.includes("--strict");
  const only = args.find((a) => !a.startsWith("--"));
  const all = await bugs();
  const uuids = new Set(all.map((b) => b.uuid));
  const wanted = only?.replace(/^hunts\//, "").replace(/\/$/, "");
  const everyDir = runDirs();
  const dirs = everyDir.filter((d) => !wanted || relative(HUNTS, d) === wanted);
  if (only && !dirs.length) { console.error(`no run ${only} (a directory under hunts/ with an intake.toml)`); process.exit(2); }
  const runs = new Map<string, Run>();
  const unread = new Map<string, string>();
  for (const dir of everyDir) {
    try { runs.set(dir, await readRun(dir)); } catch (e: any) { unread.set(dir, e.message); }
  }
  const links = provenance([...runs.values()], all);
  const keys = new Map<string, Set<string>>(), froms = new Map<string, string>();
  for (const run of runs.values()) {
    try { keys.set(run.name, new Set((await findingsOf(run)).map((f) => f.key))); } catch { /* reported below, with its run */ }
  }
  for (const f of walk(join(DATA, "submissions"), ".toml").filter((f) => !f.includes("/v"))) {
    const s = await readToml(f);
    if (s.from !== undefined) froms.set(s.id, s.from);
  }
  for (const [name, ps] of draftsTaken([...runs.values()].filter((r) => keys.has(r.name)), keys, froms)) links.set(name, [...(links.get(name) ?? []), ...ps]);
  let errors = 0, totalPending = 0, total = 0;
  for (const [name, ps] of links) {
    if ([...runs.values()].some((r) => r.name === name)) continue;   // printed under its run
    for (const p of ps) { console.log(`ERROR ${p}`); errors++; }
  }
  for (const dir of dirs) {
    const run = runs.get(dir);
    let t: Tally;
    try { if (!run) throw new Error(unread.get(dir)); t = tally(run, await findingsOf(run), uuids); }
    catch (e: any) { console.log(`${relative(HUNTS, dir)}: cannot read: ${e.message}`); errors++; continue; }
    total += t.findings.length; totalPending += t.pending.length;
    console.log(`${run.name}: ${t.findings.length} findings: ${t.mapped} to a bug, ${t.dismissed} dismissed, ${t.pending.length} pending${run.closed ? " (closed)" : ""}`);
    for (const p of [...t.problems, ...(links.get(run.name) ?? [])]) { console.log(`  ERROR ${p}`); errors++; }
    if (showPending && t.pending.length) {
      console.log(`  # add to hunts/${run.name}/intake.toml, one per finding reviewed:`);
      for (const f of t.pending) {
        const why = f.text.length > 200 ? f.text.slice(0, 200) + "…" : f.text;
        const has = carried(run, f.key);
        console.log(`\n  # ${f.from}${f.tier ? ` (${f.tier})` : ""}${f.project ? `, project ${f.project}` : ""}\n  # ${why.replace(/\n/g, " ")}\n` +
          `  # ${has.length ? `carries ${f.key}/: ${has.join(", ")}` : "carries no directory of its own"}\n  [[item]]\n  key = ${q(f.key)}\n  where = ${q(f.where)}\n  # bug = "<uuid>"  or  dismissed = "<reason>"`);
      }
    }
  }
  console.log(`intake: ${dirs.length} runs, ${total} findings, ${totalPending} pending, ${errors} errors`);
  process.exit(errors || (strict && totalPending) ? 1 : 0);
}
