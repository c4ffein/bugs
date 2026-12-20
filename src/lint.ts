// bun run lint [--dups]: field, state and link rules (PLAN.md §4).
// Errors fail the run; warnings are listed. --dups also lists candidate
// duplicates: bugs whose `where` names the same file and function.
import { existsSync } from "node:fs";
import { basename, join, relative } from "node:path";
import { DATA, ROOT, UUID, bugs, readToml, walk } from "./lib";

const STATES = ["lead", "suspected", "confirmed", "patch-ready", "reported", "fixed-upstream",
  "not-a-bug", "withdrawn", "duplicate", "split", "unclear"];
const PRESENCE = ["present", "partially-fixed", "fixed"];
const RELS = ["incomplete-fix-of", "introduced-by", "same-root-cause", "masked-by", "covered-by",
  "duplicate-of", "split-into", "related", "distinct-from"];
const DATE = /^\d{4}(-\d{2}(-\d{2})?)?$/;

const errors: string[] = [], warnings: string[] = [];
const all = await bugs();
const projectList: any[] = (await readToml(join(DATA, "projects.toml"))).project;
const projects = new Set(projectList.map((p: any) => p.id));
const LLM = ["refused", "disclose", "accepted", "unstated"];
const SUBMISSION_STATES = ["planned", "draft", "sent", "changes-requested", "merged"];
const FULL_DATE = /^\d{4}-\d{2}-\d{2}$/;
const URL = /^https?:\/\/\S+$/;
const STALE_DAYS = 90;                            // an upstream's word on LLM work is re-read after this long
const byId = new Map(all.map((b) => [b.id, b]));
const byUuid = new Map(all.map((b) => [b.uuid, b]));
const resolve = (x: string) => byId.get(x) ?? byUuid.get(x);

const aliasOwner = new Map<string, string>();
for (const b of all) {
  const at = (m: string) => `${b.id}: ${m}`;
  for (const k of ["uuid", "id", "project", "title", "state", "disclosure"]) if (!b[k]) errors.push(at(`no ${k}`));
  if (b.uuid && !UUID.test(b.uuid)) errors.push(at("uuid is not a v4 uuid"));
  if (basename(b.file) !== `${b.id}.toml`) errors.push(at(`file name ${basename(b.file)} differs from the id`));
  if (!projects.has(b.project)) errors.push(at(`unknown project ${b.project}`));
  else if (!b.id.startsWith(`${b.project}-`)) errors.push(at(`id doesn't start with ${b.project}-`));
  if (!STATES.includes(b.state)) errors.push(at(`unknown state ${b.state}`));
  if (!["public", "private"].includes(b.disclosure)) errors.push(at(`disclosure must be public or private`));
  for (const [v, p] of Object.entries(b.presence ?? {})) {
    if (!PRESENCE.includes(p as string)) errors.push(at(`presence ${v} = ${p}: unknown`));
    if (p === "partially-fixed" && !b.residue?.[v]) warnings.push(at(`partially-fixed in ${v} with no residue.${v}`));
  }
  for (const d of b.discovery ?? []) {
    if (!d.by) errors.push(at("discovery without by"));
    if (d.date && !DATE.test(d.date)) errors.push(at(`discovery date ${d.date} is not YYYY[-MM[-DD]]`));
  }
  for (const a of b.aliases ?? []) {
    if (aliasOwner.has(a)) errors.push(at(`alias ${a} also on ${aliasOwner.get(a)}`));
    aliasOwner.set(a, b.id);
  }
  for (const v of Object.keys(b.residue ?? {})) if (b.presence?.[v] !== "partially-fixed") errors.push(at(`residue.${v} but ${v} is not partially-fixed`));
  for (const w of b.witness ?? []) {
    if (w.path && !existsSync(join(ROOT, w.path))) errors.push(at(`witness ${w.path}: no such file or directory`));
    // In another repository a witness is a test or a pin of that repository. A reproducer, a draft or a
    // write-up kept in its docs is the bug's own material, and that lives here (hunts/INTAKE.md).
    for (const k of ["test", "pin"]) if (w.repo && /^docs\//.test(w[k] ?? "")) errors.push(at(`witness ${w[k]} is a document of ${w.repo}: bring it here (witnesses/, data/submissions/)`));
    if (w.kind === "test") {                        // a test witness: witnesses/<project>/tests/<id>/test.toml, of this bug
      const toml = join(ROOT, w.path ?? "", "test.toml");
      if (!w.path || !existsSync(toml)) errors.push(at(`test witness ${w.path ?? ""}: no test.toml`));
      else if ((await readToml(toml)).bug !== b.uuid) errors.push(at(`test witness ${w.path}: its test.toml names another bug`));
    }
  }
  if ((b.state === "unclear") !== !!b.unclear) errors.push(at("state unclear needs an unclear line saying what's open, and only then"));
  // What upstream's tracker already holds, and what each program shows for one input.
  for (const u of b.upstream_issue ?? []) {
    if (!URL.test(u.url ?? "")) errors.push(at(`upstream_issue without a url (${u.url ?? ""})`));
    if (!["open", "closed"].includes(u.state)) errors.push(at(`upstream_issue ${u.url}: state is open or closed`));
    if (!["same", "related", "unsure"].includes(u.rel)) errors.push(at(`upstream_issue ${u.url}: rel is same, related or unsure`));
    if (!FULL_DATE.test(u.read ?? "")) errors.push(at(`upstream_issue ${u.url}: read is the day its state was read, YYYY-MM-DD`));
  }
  for (const c of b.comparison ?? []) {
    if (!c.input) errors.push(at("comparison without an input"));
    if ((c.shows ?? []).length < 2) errors.push(at(`comparison ${c.input ?? ""}: fewer than two programs`));
    for (const s of c.shows ?? []) {
      if (!s.program) errors.push(at(`comparison ${c.input ?? ""}: a result without its program`));
      if (!Array.isArray(s.screen) && typeof s.output !== "string") errors.push(at(`comparison ${c.input ?? ""}: ${s.program ?? "?"} has neither screen nor output`));
    }
  }
  const links = b.link ?? [];
  for (const l of links) {
    const to = resolve(l.to);
    if (!RELS.includes(l.rel)) errors.push(at(`link rel ${l.rel}: unknown`));
    if (!to) { errors.push(at(`link to ${l.to}: no such bug`)); continue; }
    if (to.id === b.id) errors.push(at("links to itself"));
    if (l.rel === "duplicate-of" && ["duplicate", "split"].includes(to.state)) errors.push(at(`duplicate of ${to.id}, which is itself a ${to.state}`));
  }
  const dupOf = links.filter((l: any) => l.rel === "duplicate-of").length;
  if ((b.state === "duplicate") !== (dupOf === 1)) errors.push(at("state duplicate needs exactly one duplicate-of link, and only then"));
  const parts = links.filter((l: any) => l.rel === "split-into").length;
  if ((b.state === "split") !== (parts >= 2)) errors.push(at("state split needs two or more split-into links, and only then"));
}

// Projects: what upstream says of work made with an LLM. Any status but
// `unstated` rests on what upstream wrote, quoted with where it is.
for (const p of projectList) {
  const l = p.llm;
  if (!l) { warnings.push(`project ${p.id}: no [project.llm] (what upstream says of LLM work was never looked up)`); continue; }
  if (!LLM.includes(l.status)) errors.push(`project ${p.id}: llm.status is one of ${LLM.join(", ")}`);
  if (!FULL_DATE.test(l.read ?? "")) errors.push(`project ${p.id}: llm.read is the day it was read, YYYY-MM-DD`);
  else if ((Date.now() - Date.parse(l.read)) / 86400e3 > STALE_DAYS) warnings.push(`project ${p.id}: llm status read on ${l.read}, more than ${STALE_DAYS} days ago`);
  if (l.status !== "unstated" && !(l.quote ?? []).length) errors.push(`project ${p.id}: llm.status ${l.status} without a quote`);
  for (const q of l.quote ?? []) if (!q.text || !URL.test(q.url ?? "")) errors.push(`project ${p.id}: an llm quote needs its text and its url`);
}

// Submissions: `fixes` names real bugs; a merged one's bugs are fixed upstream;
// a draft holds what would be sent, under data/submissions/<id>/v<N>/; `from`
// names the finding it arrived with (`bun run intake` checks that it exists),
// and one finding's drafts are one submission: its issue, its pull request
// text and its patch together.
const fromOf = new Map<string, string>();
for (const f of walk(join(DATA, "submissions"), ".toml").filter((f) => !f.includes("/v"))) {
  const s = await readToml(f);
  if (basename(f) !== `${s.id}.toml`) errors.push(`submission ${s.id}: file name ${basename(f)} differs from the id`);
  if (!projects.has(s.project)) errors.push(`submission ${s.id}: unknown project ${s.project}`);
  if (!SUBMISSION_STATES.includes(s.state)) errors.push(`submission ${s.id}: state is one of ${SUBMISSION_STATES.join(", ")}`);
  if (!(s.fixes ?? []).length && s.kind !== "request") warnings.push(`submission ${s.id}: names no bug in fixes`);
  if (s.from !== undefined && !/^hunts\/[^#]+#.+$/.test(s.from)) errors.push(`submission ${s.id}: from is hunts/<run>#<finding>`);
  if (s.from !== undefined && fromOf.has(s.from)) errors.push(`submission ${s.id}: from ${s.from}, as ${fromOf.get(s.from)} is: what one finding brought is one submission`);
  else if (s.from !== undefined) fromOf.set(s.from, s.id);
  if (s.state === "draft") {
    const v = (s.versions ?? []).at(-1)?.v;
    const dir = join(DATA, "submissions", String(s.id), `v${v}`);
    if (v === undefined) errors.push(`submission ${s.id}: a draft with no [[versions]]`);
    else if (!walk(dir, "").length) errors.push(`submission ${s.id}: a draft, and ${relative(ROOT, dir)}/ holds nothing to send`);
  }
  for (const id of s.fixes ?? []) {
    const b = resolve(id);
    if (!b) errors.push(`submission ${s.id}: fixes ${id}, no such bug`);
    else if (s.state === "merged" && b.state !== "fixed-upstream") warnings.push(`submission ${s.id} is merged but ${b.id} is ${b.state}`);
  }
}

if (process.argv.includes("--dups")) {
  // file:function from `where` ("src/x.c: f()" or "src/x.c:12-30 (f)"), case-folded
  const keyOf = (w = "") => {
    const file = w.match(/[\w/.-]+\.(c|h|y|l|f90|in|txt|cmake|sh)\b/)?.[0];
    const fn = w.match(/\b([A-Za-z_]\w*)\s*\(\)/)?.[1] ?? w.match(/\(([A-Za-z_]\w*)[ )]/)?.[1];
    return file && fn ? `${basename(file)}:${fn}`.toLowerCase() : undefined;
  };
  const linked = (a: any, b: any) => [...(a.link ?? []), ...(b.link ?? [])].some((l: any) => [a.id, b.id, a.uuid, b.uuid].includes(l.to));
  const groups = new Map<string, any[]>();
  for (const b of all) {
    if (["duplicate", "split"].includes(b.state)) continue;
    const k = keyOf(b.where);
    if (k) groups.set(k, [...(groups.get(k) ?? []), b]);
  }
  let n = 0;
  for (const [k, g] of [...groups].sort()) {
    if (g.length < 2 || g.every((a) => g.every((b) => a === b || linked(a, b)))) continue;
    n++;
    console.log(`candidates ${k}:`);
    for (const b of g) console.log(`  ${b.id} [${b.state}] ${b.title}`);
  }
  console.log(`${n} candidate groups (same file and function, not linked to each other)\n`);

  // Same file, overlapping line ranges, both located on 7.0.18 (the review
  // and PyScotch records): `file.c:12-30` or `file.c:12, 40-41`.
  const ranges = (b: any): [string, number, number][] => {
    const rec = b.imported?.["pyscotch-7.0.18-review"] ?? b.imported?.["pyscotch-7.0.18-new"];
    if (!rec) return [];
    const w = rec.location_7_0_18 || rec.location || "";
    const out: [string, number, number][] = [];
    for (const m of w.matchAll(/([\w.-]+\.(?:c|h|y))((?::|, ?)(?:\d+(?:-\d+)?))+/g)) {
      for (const r of m[0].slice(m[1].length).matchAll(/(\d+)(?:-(\d+))?/g)) out.push([m[1], +r[1], +(r[2] ?? r[1])]);
    }
    return out;
  };
  const live = all.filter((b) => !["duplicate", "split", "not-a-bug", "withdrawn"].includes(b.state));
  const rs = live.map((b) => [b, ranges(b)] as const).filter(([, r]) => r.length);
  const pairs: string[] = [];
  for (let i = 0; i < rs.length; i++) for (let j = i + 1; j < rs.length; j++) {
    const [a, ra] = rs[i], [b, rb] = rs[j];
    if (linked(a, b)) continue;
    const hit = ra.find(([f, x, y]) => rb.some(([g, u, v]) => f === g && x <= v && u <= y));
    if (hit) pairs.push(`  ${hit[0]}:${hit[1]}-${hit[2]}  ${a.id} | ${b.id}\n      ${a.title}\n      ${b.title}`);
  }
  console.log(pairs.join("\n"));
  console.log(`${pairs.length} candidate pairs (same file, overlapping lines on 7.0.18, not linked)\n`);
}

for (const w of warnings) console.log(`  warning: ${w}`);
for (const e of errors) console.log(`  error: ${e}`);
console.log(`lint: ${all.length} bugs, ${errors.length} errors, ${warnings.length} warnings`);
process.exit(errors.length ? 1 : 0);
