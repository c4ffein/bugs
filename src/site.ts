// bun run site [--public] [--no-field] [--out dir]: one self-contained HTML page listing
// every bug (default site/index.html). Each bug is anchored by its uuid
// (#<uuid>, the name other repos cite); #<id> and #<alias> redirect to it.
// --public renders only disclosure = "public" bugs, drops every link to the
// others, and refuses to write a page that still names one.
import { cpSync, existsSync, mkdirSync, readFileSync, readdirSync, rmSync, statSync } from "node:fs";
import { basename, dirname, join, relative, resolve } from "node:path";
import { type Bug, DATA, type Project, ROOT, readToml } from "./lib";
import {
  CLOSED, ISSUE_RELS, LLM_STATUS, type Submission, Tracker, byStateOrder, comparisonText, comparisonsOf, discoveriesOf, discoveryDate,
  fields, flat, isOpen, issueText, lastRecheck, llmLine, load, presenceOf, recheckText, rechecksOf, residueOf, sortBugs,
  upstreamIssuesOf, versionsOf, witnessText,
} from "./views";

const esc = (s: any) => String(s ?? "").replace(/[&<>"']/g, (c) => `&#${c.charCodeAt(0)};`);
// Free text with its URLs as links. A GitHub issue or pull request reads
// GH/org/repo/#12; any other URL is shown as it is. Closing punctuation after a
// URL stays outside the link.
export function rich(v: any): string {
  const text = String(v ?? "");
  let out = "", last = 0;
  for (const m of text.matchAll(/https?:\/\/[^\s<>"'`]+/g)) {
    const url = m[0].replace(/[.,;:!?)\]}]+$/, "");
    const gh = url.match(/^https?:\/\/github\.com\/([^/]+)\/([^/]+)\/(?:issues|pull)\/(\d+)(?:[/?#].*)?$/);
    out += esc(text.slice(last, m.index)) +
      `<a class="ext" href="${esc(url)}" rel="noopener noreferrer" target="_blank"${gh ? ` title="${esc(url)}"` : ""}>${esc(gh ? `GH/${gh[1]}/${gh[2]}/#${gh[3]}` : url)}</a>`;
    last = m.index! + url.length;
  }
  return out + esc(text.slice(last));
}

const PRESENCE: Record<string, string> = { present: "●", "partially-fixed": "◐", fixed: "○" };
const PRESENCE_RANK: Record<string, number> = { present: 0, "partially-fixed": 1, fixed: 2 };

// "7.0.11" … "7.0.18" → headers "11" … "18" under a "7.0." label.
function shortVersions(vs: string[]) {
  let prefix = "";
  if (vs.length > 1) {
    const parts = vs.map((v) => v.split("."));
    let n = 0;
    while (parts.every((p) => p.length > n + 1 && p[n] === parts[0][n])) n++;
    prefix = n ? `${parts[0].slice(0, n).join(".")}.` : "";
  }
  return { prefix, short: vs.map((v) => v.slice(prefix.length)) };
}

// The source files a bug's detail offers to open: the patches that fix it and
// what reproduces it (kits, tests and the programs the tests build). Paths are
// relative to the repository; the site carries a copy of each under src/.
export type SourceGroup = { what: string; where: string; files: { label: string; path: string }[]; more: number };
const SOURCE_MAX = 200_000, SOURCE_PER_GROUP = 30;
const isSource = (p: string) => { const st = statSync(p); return st.isFile() && st.size <= SOURCE_MAX && !readFileSync(p).subarray(0, 4096).includes(0); };
function filesUnder(dir: string): string[] {
  const out: string[] = [];
  for (const f of readdirSync(dir).sort()) {
    const p = join(dir, f);
    if (statSync(p).isDirectory()) out.push(...filesUnder(p)); else out.push(p);
  }
  return out;
}
export function sourcesOf(b: Bug): SourceGroup[] {
  const groups: SourceGroup[] = [];
  const add = (what: string, where: string, base: string, paths: string[]) => {
    const ok = [...new Set(paths)].filter((p) => existsSync(p) && isSource(p));
    if (!ok.length) return;
    groups.push({ what, where, more: Math.max(0, ok.length - SOURCE_PER_GROUP),
      files: ok.slice(0, SOURCE_PER_GROUP).map((p) => ({ label: relative(base, p).startsWith("..") ? basename(p) : relative(base, p), path: relative(ROOT, p) })) });
  };
  // Fixes: the patch files of the latest review that names some.
  const reviews = Object.entries((b as any).imported ?? {})
    .map(([src, rec]: [string, any]) => ({ version: src.match(/\d+\.\d+\.\d+/)?.[0] ?? "", files: (rec?.patch_files ?? []) as string[] }))
    .filter((r) => r.version && r.files.length)
    .sort((x, y) => y.version.localeCompare(x.version, undefined, { numeric: true }));
  if (reviews[0]) {
    const base = join(ROOT, "data", "reports", b.project, reviews[0].version);
    add("fix", `patches against ${b.project} ${reviews[0].version}`, join(base, "patches"), reviews[0].files.map((f) => join(base, f)));
  }
  // Reproducers: each witness that is a file or a directory here, and for a
  // test the programs its test.toml builds ("../_common/….c").
  for (const w of (b.witness ?? []) as any[]) {
    if (!w.path) continue;
    const p = join(ROOT, w.path);
    if (!existsSync(p)) continue;
    const dir = statSync(p).isDirectory();
    const files = dir ? filesUnder(p) : [p];
    for (const f of files.filter((x) => basename(x) === "test.toml"))
      for (const m of readFileSync(f, "utf8").matchAll(/"(\.\.\/[^"]+)"/g)) files.push(resolve(dirname(f), m[1]));
    add(String(w.kind ?? "witness"), w.path, dir ? p : dirname(p), files.filter((x) => x.startsWith(ROOT + "/")));
  }
  return groups;
}

// What a submission holds on disk, data/submissions/<id>/<version>/: its files, newest version
// first, each opening like a bug's sources; and, while it is not sent, the texts to post of the
// newest version. In issue.md and pr.md the text to post is what follows the first line of
// `---`: above it the writer speaks to the reviewer (hunts/SENDING.md).
export type Sent = { groups: SourceGroup[]; texts: { label: string; path: string; text: string }[] };
const TO_POST: Record<string, string> = { "issue.md": "issue", "pr.md": "pull request" };
export function textToPost(file: string): string {
  const lines = file.split("\n"), cut = lines.indexOf("---");
  return `${(cut < 0 ? file : lines.slice(cut + 1).join("\n")).trim()}\n`;
}
export function sentOf(s: Submission): Sent {
  const base = join(DATA, "submissions", s.id);
  const versions = existsSync(base) && statSync(base).isDirectory()
    ? readdirSync(base).filter((n) => statSync(join(base, n)).isDirectory()).sort((a, b) => b.localeCompare(a, undefined, { numeric: true }))
    : [];
  const groups: SourceGroup[] = [], texts: Sent["texts"] = [];
  for (const v of versions) {
    const dir = join(base, v), ok = filesUnder(dir).filter(isSource);
    if (ok.length) groups.push({ what: v, where: relative(ROOT, dir), more: Math.max(0, ok.length - SOURCE_PER_GROUP),
      files: ok.slice(0, SOURCE_PER_GROUP).map((f) => ({ label: relative(dir, f), path: relative(ROOT, f) })) });
  }
  if (versions.length && ["planned", "draft"].includes(s.state ?? "")) for (const [name, what] of Object.entries(TO_POST)) {
    const f = join(base, versions[0], name);
    if (existsSync(f) && isSource(f)) texts.push({ label: `draft ${what}: the text to post`, path: relative(ROOT, f), text: textToPost(readFileSync(f, "utf8")) });
  }
  return { groups, texts };
}
const srcLinks = (g: SourceGroup) => g.files.map((f) => `<a class="src" href="src/${esc(f.path)}">${esc(f.label)}</a>`).join(" · ") +
  (g.more ? ` <span class="muted">and ${g.more} more there</span>` : "");

const li = (items: string[]) => (items.length ? `<ul>${items.map((x) => `<li>${x}</li>`).join("")}</ul>` : "");
const sec = (name: string, items: string[]) => (items.length ? `<h4>${name}</h4>${li(items)}` : "");
const bugRef = (x: Bug) => `<a href="#${esc(x.uuid)}">${esc(x.id)}</a> <span class="st">${esc(x.state)}</span> ${esc(x.title)}`;

// ---- upstream: the sheets of a project and of a submission, and what a bug's own sheet says of them ----
// They open like a bug's, by their anchor: #project-<id>, #submission-<id>, #upstream.

// What a project's upstream says of work made with an LLM, on one line that opens the project's sheet.
const llmNote = (p?: Project) => (p ? `<p class="llm"><a href="#project-${esc(p.id)}">${esc(p.name ?? p.id)} upstream</a> · ${esc(llmLine(p))}</p>` : "");

// A text to take away: "copy" copies what the <pre> holds.
const FROM_RECORDS = "What the records hold, and nothing else: your own words go above it. What the project says of work made with an LLM is on its sheet.";
const pasteBox = (label: string, text: string, open = false, note = FROM_RECORDS) =>
  `<details class="paste"${open ? " open" : ""}><summary>${esc(label)}</summary>` +
  `<p class="muted">${esc(note)}</p>` +
  `<button type="button" class="copy">copy</button><pre>${esc(text)}</pre></details>`;

const subRef = (s: Submission, link: boolean) =>
  `${link ? `<a href="#submission-${esc(s.id)}">${esc(s.id)}</a>` : esc(s.id)} <span class="st">${esc(s.state)}</span>${s.kind ? ` <span class="muted">${esc(s.kind)}</span>` : ""} ${esc(s.title)}`;

function projectSheet(t: Tracker, p: Project, subs: Submission[]): string {
  const mine = t.bugs.filter((b) => b.project === p.id);
  const quotes = (p.llm?.quote ?? []).map((q) =>
    `<blockquote>${esc(q.text)}</blockquote><p class="muted qby">${[q.by, q.date, q.context].filter(Boolean).map(esc).join(", ")}${q.url ? ` · ${rich(q.url)}` : ""}</p>`).join("");
  return `<p class="did">project</p><p class="dtitle">${esc(p.name ?? p.id)}</p><dl>` +
    `<dt>upstream</dt><dd>${rich(p.upstream ?? "")}</dd>` +
    `<dt>bugs here</dt><dd>${mine.length}, ${mine.filter(isOpen).length} of them open</dd>` +
    `<dt>LLM contributions</dt><dd>${esc(p.llm?.status ? LLM_STATUS[p.llm.status] ?? p.llm.status : "not looked up")}${p.llm?.read ? ` <span class="muted">(read ${esc(p.llm.read)})</span>` : ""}</dd></dl>` +
    (p.llm?.summary ? `<h4>what upstream says of work made with an LLM</h4><p>${rich(p.llm.summary)}</p>` : "") +
    (quotes ? `<h4>in their words</h4>${quotes}` : "") +
    sec("submissions", subs.map((s) => subRef(s, true)));
}

// One thing sent upstream, or to send: its bugs, and what an issue about them needs.
function submissionSheet(t: Tracker, s: Submission, sent?: Sent): string {
  const bs = t.bugsOf(s);
  // A draft written out is the text to take; without one, what the records hold about its bugs.
  const texts = (sent?.texts ?? []).map((x) => pasteBox(x.label, x.text, true,
    `As it stands in ${x.path}, below its line of ---. Read "next" above before sending it: a draft is what was written, not what was checked today.`)).join("");
  const files = (sent?.groups ?? []).map((g) => `${esc(g.what)} <span class="muted">${esc(g.where)}</span><br>${srcLinks(g)}`);
  const rows = Object.entries(s).filter(([k]) => !["id", "title", "state", "fixes"].includes(k))
    .map(([k, v]) => `<dt>${esc(k)}</dt><dd>${rich(flat(v))}</dd>`);
  return `<p class="did">${esc(s.id)} <span class="st">${esc(s.state)}</span></p><p class="dtitle">${rich(s.title)}</p>${llmNote(t.project(s.project))}` +
    `<dl>${rows.join("")}</dl>` + sec("bugs", bs.map(bugRef)) + sec(s.state === "draft" || s.state === "planned" ? "what would be sent" : "what was sent", files) + texts +
    (bs.length && !texts ? pasteBox(bs.length > 1 ? `text for one issue about these ${bs.length} bugs` : "text for an issue", issueText(bs), true) : "");
}

const SUBMISSION_ORDER = ["planned", "draft", "changes-requested", "sent", "merged"];
function upstreamSheet(t: Tracker, projects: Project[], subs: Submission[]): string {
  const rank = (s: Submission) => (SUBMISSION_ORDER.indexOf(s.state ?? "") + 1 || 99);
  return `<p class="did">upstream</p><p class="dtitle">The projects, what each says of work made with an LLM, and what was sent to them</p>` +
    sec("projects", projects.map((p) => `<a href="#project-${esc(p.id)}">${esc(p.name ?? p.id)}</a> · ${esc(llmLine(p))}`)) +
    sec("submissions", [...subs].sort((a, b) => rank(a) - rank(b) || a.id.localeCompare(b.id)).map((s) =>
      `${subRef(s, true)} <span class="muted">${esc(s.project ?? "")}, ${(s.fixes ?? []).length} bug${(s.fixes ?? []).length === 1 ? "" : "s"}</span>`));
}

// `sheets`: the page also holds the sheets of the submissions (not on a public page).
function detail(t: Tracker, b: Bug, code: SourceGroup[] = [], sheets = false, sent?: Map<string, Sent>): string {

  const rows = fields(b).filter(([k]) => k !== "title" && k !== "id")
    .map(([k, v]) => `<dt>${esc(k)}</dt><dd>${k === "uuid" ? `<a href="#${esc(v)}">${esc(v)}</a>` : rich(flat(v))}</dd>`);
  rows.push(`<dt>file</dt><dd>${esc(relative(ROOT, b.file ?? ""))}</dd>`);
  const presence = presenceOf(b).map(([v, p]) =>
    `${esc(v)}: ${esc(p)}${p === "partially-fixed" && residueOf(b, v) ? ` (residue: ${rich(residueOf(b, v))})` : ""}`);
  const discoveries = discoveriesOf(b).map((d: any) =>
    `${esc(discoveryDate(d))}, ${esc(d.by ?? "?")}${d.ref ? ` <span class="muted">${esc(d.ref)}</span>` : ""}`);
  const sources = (b.source ?? []).map((s: any) => esc(s.ref ?? flat(s)));
  const witnesses = (b.witness ?? []).map((w: any) => `${esc(w.kind ?? "?")}: ${rich(witnessText(w))}`);
  const rechecks = rechecksOf(b).map((r: any) => `${esc(recheckText(r))}` +
    ["evidence", "where", "to_fix", "notes"].filter((k) => r[k])
      .map((k) => `<br><span class="muted">${k.replace("_", " ")}:</span> ${rich(r[k])}`).join(""));
  // Only links to bugs on this page: in --public, the others are not named.
  const links = t.links(b).filter((l) => l.bug).map((l) =>
    `${esc(l.label)} ${bugRef(l.bug!)}${l.reason ? `<br><span class="muted">why: ${rich(l.reason)}</span>` : ""}`);
  const codes = code.map((g) => `${esc(g.what)} <span class="muted">${esc(g.where)}</span><br>${srcLinks(g)}`);
  // Each submission about this bug, and the files of its newest version: a draft issue or pull
  // request opens from the bug it is about.
  const subs = (t.fixedBy.get(b.id) ?? []).map((s) => {
    const g = sheets ? sent?.get(s.id)?.groups[0] : undefined;
    return subRef(s, sheets) + (g ? `<br><span class="muted">${esc(g.what)}:</span> ${srcLinks(g)}` : "");
  });
  // What upstream's tracker already holds, and what each program shows for one input.
  const known = upstreamIssuesOf(b).map((u: any) =>
    `${rich(u.url ?? "")} <span class="st">${esc(u.state ?? "?")}</span> ${esc(ISSUE_RELS[u.rel] ?? u.rel ?? "?")}${u.title ? `: ${esc(u.title)}` : ""}` +
    (u.note || u.read ? `<br><span class="muted">${rich(u.note ?? "")}${u.read ? ` (read ${esc(u.read)})` : ""}</span>` : ""));
  const cmps = comparisonsOf(b).map((c: any) =>
    `<pre class="cmp">${esc(comparisonText(c))}</pre><p class="muted qby">${esc([c.date, c.by].filter(Boolean).join(", "))}</p>`).join("");
  return `<p class="did">${esc(b.id)} <span class="st">${esc(b.state)}</span></p><p class="dtitle">${rich(b.title)}</p>${llmNote(t.project(b.project))}<dl>${rows.join("")}</dl>` +
    sec("presence", presence) + sec("discoveries", discoveries) + sec("sources", sources) +
    sec("witnesses", witnesses) + sec("source code", codes) + sec("re-checks", rechecks) + sec("links", links) +
    sec("already upstream", known) + (cmps ? `<h4>comparisons</h4>${cmps}` : "") + sec("submissions", subs) +
    (cmps && isOpen(b) ? pasteBox("text for an issue about this bug", issueText([b])) : "");
}

// The "to fix" column, from the latest re-check: what upstream still has to do.
//   ✗ no fix exists anywhere (ours neither)   ✎ our patch fixes it, not upstream yet
//   ◐ upstream fixed part of it               ✓ nothing left to fix      ? could not be settled
// The "to fix" column's values, by the sign shown.
const FIX_NAME: Record<string, string> = { "✗": "no working fix", "✎": "our series fixes it", "◐": "our series finishes it", "?": "not settled", "✓": "nothing left" };
function fixCell(b: Bug): string {
  const r = lastRecheck(b);
  if (!r) return `<td class="pv" data-k="9" data-v="-"></td>`;
  const open = r.verdict === "present" || r.verdict === "partially-fixed";
  const [k, sym, what] = !open
    ? (r.verdict === "inconclusive" ? [4, "?", "could not be settled"] : [5, "✓", r.verdict === "fixed" ? "fixed upstream, nothing left to fix" : "not a bug, nothing to fix"])
    : r.patched === "green" ? [r.verdict === "present" ? 1 : 2, r.verdict === "present" ? "✎" : "◐", `${r.verdict} upstream; our series fixes it`]
    : [0, "✗", `${r.verdict} upstream; no working fix yet${r.patched ? ` (our series: ${r.patched})` : ""}`];
  return `<td class="pv" data-k="${k}" data-v="${FIX_NAME[sym]}" title="${esc(`re-checked on ${r.version} (${r.method}): ${what}${r.to_fix ? `. To fix: ${r.to_fix}` : ""}`)}">${sym}</td>`;
}

// The writings site's "living ink": a WebGPU shader painted over the nav and the
// title (src/site-assets/, both files as they are there; the table has its own, table-ink.js, which lets the browser draw the text and blends it over one canvas; field-chrome.js picks
// the tier and falls back to the plain colours without WebGPU). Inlined unless
// `field: false` / --no-field; in the page, the nav's "ink" button and
// ?field=off turn it off without a rebuild.
const FIELD_ASSETS = ["field-gpu.js", "field-chrome.js", "table-ink.js"].map((f) => join(import.meta.dir, "site-assets", f));
function fieldJs(): string {
  const src = FIELD_ASSETS.map((f) => readFileSync(f, "utf8"));
  if (src.some((x) => /<\/script/i.test(x))) throw new Error("site: a field asset contains </script");
  return `if (window.__fieldOn) {\n${src.join("\n")}\n}`;
}

// What the "help" button shows.
const help = (prefix: string) => `<p class="pt">signs</p>
<p>Presence, one column per Scotch ${esc(prefix)}x version: ● present, ◐ partially fixed, ○ fixed, blank not recorded.</p>
<p>To fix, from the latest re-check: ✗ still there and no working fix, ✎ still there and our series fixes it, ◐ partly fixed upstream and our series finishes it, ✓ nothing left, ? not settled. Hover a sign for what remains.</p>
<p class="pt">columns</p>
<p>Click a column's name for its sort and the values it shows. The sort button turns up, then down. Tick the values you want, or “only” for a single one; the “show” button goes from all to none to your last selection. What a column shows stays written under its name (“all” when it is not filtered).</p>
<p>Drag a column's name sideways to move it. Drag the right edge of its header to resize it, or double-click that edge to fit its longest cell; “reset” in “columns” gives the widths back. “columns” shows and hides them; drag the rows there to reorder. Version columns belong to a project and appear only while that project is among those shown. When the table is wider than the window, it scrolls sideways.</p>
<p class="pt">views</p>
<p>Search looks in ids, uuids, titles, locations, kinds and states.</p>
<p>Filters, search, columns and sort are all in the address: copy it to share a view. This browser also remembers your columns and sort. “views” lists the built-in views and yours: save the whole current view under a name in this browser, show it again later, update or delete it.</p>
<p class="pt">bugs</p>
<p>Click a row for the bug's detail; Esc, ✕ or a click outside closes it. A bug's anchor is <code>#&lt;uuid&gt;</code>; <code>#&lt;id&gt;</code> works too.</p>
<p class="pt">nav</p>
<p>The drop turns the living ink on (full) or off (empty); the sun or moon switches the theme.</p>`;

// The nav's ink drop, as a font (built once by site-assets/drop-font.mjs).
const dropFont = () => `@font-face { font-family: bugs-drop; src: url(data:font/otf;base64,${readFileSync(join(import.meta.dir, "site-assets", "drop.otf")).toString("base64")}) format("opentype"); }\n`;

// "A", "A and B", "A, B and C".
const listOf = (xs: string[]) => (xs.length < 2 ? xs.join("") : `${xs.slice(0, -1).join(", ")} and ${xs.at(-1)}`);

export function renderSite(all: Tracker, opts: { public?: boolean; commit?: string; repo?: string; sha?: string; code?: Map<string, SourceGroup[]>; sent?: Map<string, Sent>; names?: Record<string, string>; field?: boolean } = {}): string {
  const shown = sortBugs(opts.public ? all.bugs.filter((b) => b.disclosure === "public") : all.bugs);
  // Links and submissions resolve only among the bugs shown.
  const t = new Tracker(shown, all.submissions, all.projects);
  const versions = versionsOf(shown, "scotch");
  const { prefix, short } = shortVersions(versions);
  const states = [...new Set(shown.map((b) => b.state))].sort(byStateOrder);
  const count = (s: string) => shown.filter((b) => b.state === s).length;
  const projects = [...new Set(shown.map((b) => b.project))].sort();
  // Project id → the name the title uses, in the order of projects.toml.
  const order = Object.keys(opts.names ?? {});
  const titled = [...projects].sort((a, b) => (order.indexOf(a) + 1 || 99) - (order.indexOf(b) + 1 || 99));
  const projNames = Object.fromEntries(titled.map((p) => [p, opts.names?.[p] ?? p]));
  const kinds = [...new Set(shown.map((b) => b.kind).filter(Boolean))].sort();
  const open = states.filter((s) => !CLOSED.includes(s));
  // The table's columns, in their default order: `f` can be filtered by value,
  // `pv` is a narrow sign column, `sym` the sign of each of its values, `p` the
  // project it belongs to (shown only while that project is among those selected).
  const cols: { id: string; label: string; f?: 1; pv?: 1; tip?: string; p?: string; sym?: Record<string, string> }[] = [
    { id: "id", label: "id" }, { id: "project", label: "project", f: 1 }, { id: "state", label: "state", f: 1 }, { id: "kind", label: "kind", f: 1 },
    ...versions.map((v, i) => ({ id: v, label: short[i], f: 1 as const, pv: 1 as const, tip: `Scotch ${v}`, sym: PRESENCE, p: "scotch" })),
    { id: "fix", label: "to fix", f: 1, pv: 1, tip: "to fix: what upstream still has to fix, from the latest re-check", sym: Object.fromEntries(Object.entries(FIX_NAME).map(([s, n]) => [n, s])) },
    { id: "title", label: "title" },
  ];
  const json = (x: unknown) => JSON.stringify(x).replace(/</g, "\\u003c");

  const rows = shown.map((b) => {
    const text = [b.id, b.uuid, b.title, b.where, b.kind, b.state, ...(b.aliases ?? [])].join(" ").toLowerCase();
    const pres = versions.map((v) => {
      const p = b.presence?.[v];
      return `<td class="pv" data-k="${p === undefined ? 9 : PRESENCE_RANK[p] ?? 8}" data-v="${esc(p ?? "-")}"${p ? ` title="${esc(`${v}: ${p}`)}"` : ""}>${esc(p === undefined ? "" : PRESENCE[p] ?? "?")}</td>`;
    }).join("");
    return `<tr class="bug${isOpen(b) ? "" : " closed"}" id="${esc(b.uuid)}" data-project="${esc(b.project)}" data-state="${esc(b.state)}" data-kind="${esc(b.kind ?? "")}" data-text="${esc(text)}">` +
      `<td class="id"><a href="#${esc(b.uuid)}">${esc(b.id)}</a></td><td>${esc(b.project)}</td>` +
      `<td data-k="${String(states.indexOf(b.state)).padStart(3, "0")}">${esc(b.state)}</td><td>${esc(b.kind ?? "")}</td>` +
      `${pres}${fixCell(b)}<td class="title" title="${esc(b.title)}">${esc(b.title)}</td></tr>\n`;
  }).join("");
  // A public page has no sheet for a submission: one may name bugs the page hides.
  const subs = opts.public ? [] : all.submissions;
  const sent = opts.public ? undefined : opts.sent;       // nor what a submission holds
  const sheetProjects = all.projects.filter((p) => projects.includes(p.id));
  const details = shown.map((b) => `<div id="d-${esc(b.uuid)}">${detail(t, b, opts.code?.get(b.uuid), !opts.public, sent)}</div>\n`).join("") +
    sheetProjects.map((p) => `<div id="d-project-${esc(p.id)}">${projectSheet(t, p, subs.filter((s) => s.project === p.id))}</div>\n`).join("") +
    subs.map((s) => `<div id="d-submission-${esc(s.id)}">${submissionSheet(t, s, sent?.get(s.id))}</div>\n`).join("") +
    (sheetProjects.length ? `<div id="d-upstream">${upstreamSheet(t, sheetProjects, subs)}</div>\n` : "");

  // id and alias → uuid, for #<id> anchors.
  const names: Record<string, string> = {};
  for (const b of shown) for (const n of [...(b.aliases ?? []), b.id]) names[n.toLowerCase()] = b.uuid;

  const html = `<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>bugs${opts.public ? "" : " (private)"}</title>
<script>${THEME_JS}</script>
<style>${opts.field === false ? "" : dropFont()}${CSS}</style>
</head>
<body>
<nav><a class="brand" href="./">bugs</a>${opts.field === false ? "" : `<button id="field-toggle" onclick="toggleField()" aria-label="living ink"></button>`}<button id="theme-toggle" onclick="cycleTheme()" title="theme"></button></nav>
<h1 id="title">Bugs in ${esc(listOf(Object.values(projNames)))}</h1>
<div class="controls">
<span class="ctl grow"><input id="q" type="search" placeholder="search id, uuid, title, where…"><i class="fc-ring"></i></span>
<span class="ctl"><button id="views-btn" type="button" title="views: the built-in ones and those you saved in this browser">views</button><i class="fc-ring"></i></span>
<span class="ctl"><button id="cols-btn" type="button" title="show, hide and reorder columns">columns</button><i class="fc-ring"></i></span>
<span class="ctl"><button id="up-btn" type="button" title="the projects, what each says of work made with an LLM, and what was sent to them">upstream</button><i class="fc-ring"></i></span>
<span class="ctl"><button id="help-btn" type="button" title="how this page works">help</button><i class="fc-ring"></i></span>
<span id="shown" class="muted"><span class="ph" aria-hidden="true">${"9".repeat(String(shown.length).length)} shown</span><span id="shown-n">…</span></span>
</div>
<div class="tablebox"><div class="wrap"><p id="loading" class="muted"><span class="spin"></span>loading ${shown.length} bugs…</p><table id="bugs" hidden>
<thead><tr>${cols.map((c) => `<th data-id="${esc(c.id)}" tabindex="0"${c.pv ? ` class="pv"` : ""}${c.tip ? ` title="${esc(c.tip)}"` : ""}><span class="hn">${esc(c.label)}</span><span class="hv">${c.f ? "all" : "&nbsp;"}</span><span class="rz" title="drag to resize, double-click to fit"></span></th>`).join("")}</tr></thead>
<tbody></tbody>
</table></div></div>
<p class="muted foot">Generated from ${opts.repo ? `<a href="${esc(opts.repo)}"><code>bugs</code></a>` : `<code>bugs</code>`}${opts.commit ? ` at ${opts.repo ? `<a href="${esc(`${opts.repo}/commit/${opts.sha ?? opts.commit}`)}">${esc(opts.commit)}</a>` : esc(opts.commit)}` : ""}.</p>
<div id="pop" hidden></div>
<div id="modal" hidden><div id="modal-bg" title="close"></div><div class="sheet" role="dialog" aria-modal="true">
<button id="modal-x" aria-label="close"><svg xmlns="http://www.w3.org/2000/svg" fill="none" viewBox="0 0 24 24" stroke="currentColor" stroke-width="3"><path stroke-linecap="round" stroke-linejoin="round" d="M6 18L18 6M6 6l12 12"/></svg></button>
<div id="modal-body"></div></div></div>
<div id="src" hidden><div id="src-bg" title="close"></div><div class="sheet" role="dialog" aria-modal="true">
<button id="src-x" aria-label="close"><svg xmlns="http://www.w3.org/2000/svg" fill="none" viewBox="0 0 24 24" stroke="currentColor" stroke-width="3"><path stroke-linecap="round" stroke-linejoin="round" d="M6 18L18 6M6 6l12 12"/></svg></button>
<p id="src-path" class="did"></p><button type="button" class="copy" id="src-copy" hidden>copy</button><pre id="src-body"></pre></div></div>
<script>const REPO = ${JSON.stringify(opts.repo && opts.sha ? `${opts.repo}/blob/${opts.sha}/` : "")};
const NAMES = ${json(names)};
const PROJECTS = ${json(projNames)};
const COLS = ${json(cols)};
const OPEN = ${json(open)};
${HEAD_JS}</script>${opts.field === false ? "" : `\n<script>${fieldJs()}</script>`}
<template id="rows"><table><tbody>
${rows}</tbody></table></template>
<template id="help">${help(prefix)}</template>
<template id="details">
${details}</template>
<script>${TABLE_JS}</script>
</body>
</html>
`;
  if (opts.public) {
    // Fail closed: no hidden bug may be named anywhere on a public page.
    // Ids and uuids are words of [\w-]: compare whole words (so scotch-api-1
    // isn't found in scotch-api-19); any other name, as a substring.
    const lower = html.toLowerCase(), words = new Set(lower.match(/[\w-]+/g));
    const named = (n: string) => (/^[\w-]+$/.test(n) ? words.has(n.toLowerCase()) : lower.includes(n.toLowerCase()));
    const hidden = all.bugs.filter((b) => b.disclosure !== "public");
    const leaks = hidden.filter((b) => [b.uuid, b.id, ...(b.aliases ?? [])].some((n) => n && named(n)));
    if (leaks.length) throw new Error(`public page would name non-public bugs: ${leaks.map((b) => b.id).join(", ")}`);
  }
  return html;
}

// The writings site's theme: same palettes, cookie and toggle; no field effects.
const THEME_JS = `
(function () {
  var NAME = 'preferred-theme';
  function pref() { var m = document.cookie.match(/(^| )preferred-theme=([^;]+)/); return m ? m[2] : 'default'; }
  function browser() { return matchMedia('(prefers-color-scheme: dark)').matches ? 'dark' : 'light'; }
  function effective() { var p = pref(); return p === 'default' ? browser() : p; }
  function apply() {
    document.documentElement.setAttribute('data-theme', effective());
    var b = document.getElementById('theme-toggle');
    if (b) b.textContent = effective() === 'dark' ? '\\u23FE' : '\\u2600\\uFE0E';
  }
  // Living ink over the nav, the title and the table: on unless turned off
  // here (remembered) or by ?field=off. The curtain (html.fielding) hides the
  // nav and the title until their tier is in place. The drop in the nav is
  // full when it is on, empty when it is off.
  var stored = null; try { stored = localStorage.getItem('bugs-field'); } catch (e) {}
  var fieldParam = new URLSearchParams(location.search).get('field');
  var on = fieldParam ? fieldParam !== 'off' : stored !== 'off';
  window.__fieldOn = on;
  if (on) document.documentElement.classList.add('fielding');
  window.toggleField = function () {
    try { localStorage.setItem('bugs-field', on ? 'off' : 'all'); } catch (e) {}
    var p = new URLSearchParams(location.search); p.delete('field');
    var qs = p.toString();
    location.replace(location.pathname + (qs ? '?' + qs : '') + location.hash);
  };
  document.addEventListener('DOMContentLoaded', function () {
    var b = document.getElementById('field-toggle');
    if (!b) return;
    b.textContent = on ? '\\uE000' : '\\uE001';
    b.title = 'living ink: ' + (on ? 'on (click to turn it off)' : 'off (click to turn it on)');
  });
  window.cycleTheme = function () {
    var domain = location.hostname.endsWith('.cafeine.dev') ? ';domain=.cafeine.dev' : '';
    document.cookie = NAME + '=' + (effective() === 'light' ? 'dark' : 'light') + domain + ';path=/;max-age=31536000;SameSite=Lax';
    apply();
    if (window.reink) window.reink();
  };
  apply();
  document.addEventListener('DOMContentLoaded', apply);
  matchMedia('(prefers-color-scheme: dark)').addEventListener('change', function () { if (pref() === 'default') apply(); });
})();`;

const LIGHT = `--bg: #ffffff; --text: #333; --text-muted: #666; --link: #111; --border: #ddd; --code-bg: #f5f5f5; --tag-bg: #eee; --chrome: #111111; --dots: url(\"data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' width='4' height='4' viewBox='0 0 4 4'%3E%3Cpath fill='%23000000' fill-opacity='0.4' d='M1 3h1v1H1V3zm2-2h1v1H3V1z'%3E%3C/path%3E%3C/svg%3E\");`;
const DARK = `color-scheme: dark; --bg: #000000; --text: #ededed; --text-muted: #808080; --link: #ffffff; --border: #4a4a4a; --code-bg: #141414; --tag-bg: #202020; --chrome: #eeeeee; --dots: url(\"data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' width='4' height='4' viewBox='0 0 4 4'%3E%3Cpath fill='%23ffffff' fill-opacity='0.4' d='M1 3h1v1H1V3zm2-2h1v1H3V1z'%3E%3C/path%3E%3C/svg%3E\");`;
const CSS = `
:root, :root[data-theme="light"] { ${LIGHT} }
@media (prefers-color-scheme: dark) { :root:not([data-theme]) { ${DARK} } }
:root[data-theme="dark"] { ${DARK} }
body { font-family: -apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, sans-serif; line-height: 1.6;
  max-width: 1400px; margin: 24px auto; padding: 0 20px; background: var(--bg); color: var(--text); }
h1, h4 { color: var(--chrome); font-weight: 400; }
h1 { border-bottom: 2px solid var(--chrome); padding-bottom: 10px; font-size: 1.6rem; margin: 0 0 0.6rem;
  white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
h4 { font-size: 0.95rem; margin: 0.8rem 0 0.2rem; }
a { color: var(--link); text-decoration: underline; }
code { background: var(--code-bg); padding: 0.1rem 0.3rem; border-radius: 3px; }
.muted { color: var(--text-muted); }
nav { display: flex; align-items: center; margin-bottom: 1rem; }
nav .brand { color: var(--chrome); font-size: 1.2rem; text-decoration: none; }
/* The drop is a glyph of a two-glyph font (site-assets/drop.otf), so the ink can stencil it like any text. */
#field-toggle { margin-left: auto; margin-right: 0.5rem; background: none; border: none; padding: 0; cursor: pointer;
  font-family: bugs-drop; font-size: 1rem; line-height: 1; color: var(--chrome); }
/* Ink on the table: the id link takes its cell's (transparent) colour, and the
   sticky header stays above the ink canvases (z-index 4). */
/* The table's ink (table-ink.js): a canvas behind the table, kept in the window,
   and the table blended over it. Pure black on pure white with "screen" leaves
   the page white and shows the canvas wherever the text colour was painted
   (white on black with "multiply" in the dark theme). Greys give a paler ink. */
.tablebox { display: grid; isolation: isolate; }
.tablebox > * { grid-area: 1 / 1; min-width: 0; }
canvas.tb-ink { position: sticky; top: 0; align-self: start; width: 100%; pointer-events: none; visibility: hidden; }
html.tb-ink canvas.tb-ink { visibility: visible; }
html.tb-ink .wrap { mix-blend-mode: screen; background: #fff; }
html.tb-ink #bugs th { background: #fff; }
html.tb-ink #bugs :is(th, td) { color: #000; border-color: #000; }
html.tb-ink #bugs tr.closed td { color: #777; }
html.tb-ink #bugs td.id a { color: inherit; }
html.tb-ink[data-theme="dark"] .wrap { mix-blend-mode: multiply; background: #000; }
html.tb-ink[data-theme="dark"] #bugs th { background: #000; }
html.tb-ink[data-theme="dark"] #bugs :is(th, td) { color: #fff; border-color: #fff; }
html.tb-ink[data-theme="dark"] #bugs tr.closed td { color: #888; }
#field-toggle + #theme-toggle { margin-left: 0; }
/* Until the ink's tier is in place, or 0.9s if it never reports. */
html.fielding :is(h1, nav a, #theme-toggle) { opacity: 0; animation: fc-reveal 0.01s 0.9s forwards; }
@keyframes fc-reveal { to { opacity: 1; } }
#theme-toggle { margin-left: auto; background: none; color: var(--chrome); border: none; padding: 0; cursor: pointer;
  font-size: 1.2rem; width: 1.5em; height: 1.5em; line-height: 1.5em; text-align: center; }
.controls { display: flex; flex-wrap: wrap; gap: 0.5rem 0.8rem; align-items: stretch; margin: 0.6rem 0; }
.controls input, .controls button, #pop button, #modal-body button, #modal-body input { font: inherit; font-size: 0.9rem; color: var(--text); background: var(--bg);
  border: 1px solid var(--border); border-radius: 3px; padding: 0.15rem 0.4rem; }
/* A control's frame is a separate empty box over it (.fc-ring), which the ink
   can redraw; the control itself has no border. */
.ctl { position: relative; display: inline-flex; }
.ctl[hidden] { display: none; }
.ctl.grow { flex: 1 1 16rem; }
.ctl > :first-child { border: none; border-radius: 0; background: none; padding: 0.2rem 0.5rem; margin: 0; }
.ctl button { color: var(--chrome); }
.ctl > .fc-ring { position: absolute; inset: 0; border: 2px solid var(--chrome); pointer-events: none; box-sizing: border-box; }
#q { flex: 1; min-width: 0; }
#shown-n { color: var(--chrome); }
/* Separate borders: a header cell moved by the script takes its underline along. */
table { border-collapse: separate; border-spacing: 0; width: auto; min-width: 100%; font-size: 0.82rem; line-height: 1.35; }
/* The table scrolls sideways in its own box. A box that scrolls one way takes
   position: sticky away from the header, so the script keeps it at the top of
   the window instead (stick(), a translate on each th). */
.wrap { position: relative; overflow-x: auto; overflow-y: hidden; }
th { position: relative; z-index: 5; background: var(--bg); color: var(--chrome); font-weight: 400; text-align: left;
  border-bottom: 2px solid var(--chrome); padding: 0.2rem 0.4rem; cursor: pointer; white-space: nowrap; user-select: none; }
th[aria-sort="ascending"] .hn::after { content: " \\25B4"; }
th[aria-sort="descending"] .hn::after { content: " \\25BE"; }
th { vertical-align: bottom; }
/* The right edge of a header resizes its column. */
.rz { position: absolute; top: 0; right: 0; bottom: 0; width: 7px; cursor: col-resize; touch-action: none; }
.rz:hover, .rz.on { background: var(--chrome); opacity: 0.5; }
th:hover, th:focus-visible { background: var(--code-bg); outline: none; }
/* Under a column's name, the values it shows. */
/* They stay in view while a wide column is scrolled sideways under them. */
.hn, .hv { display: block; position: sticky; left: 0.4rem; width: max-content; }
.hv { font-size: 0.68rem; line-height: 1.2; color: var(--text-muted); max-width: 11rem; overflow: hidden; text-overflow: ellipsis; }
th.on .hv { color: var(--chrome); font-weight: 600; }
th.pv .hv { max-width: 3rem; }
.controls button, #pop button, #modal-body button { cursor: pointer; }
#modal-body button:disabled { opacity: 0.35; cursor: default; }
/* The views sheet: the same sheet, small and centred. */
#modal.small .sheet { inset: auto; top: 50%; left: 50%; transform: translate(-50%, -50%); width: min(34rem, 94vw); max-height: 84vh; }
.vrow { display: flex; gap: 0.5rem; align-items: center; margin: 0.25rem 0; }
.vrow .vname { flex: 1; text-align: left; border-color: transparent; color: var(--chrome); overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
.vrow .vname:hover { border-color: var(--chrome); }
.vrow.cur .vname { font-weight: 600; }
.vrow input { flex: 1; min-width: 0; }
#pop button:disabled { opacity: 0.35; cursor: default; }
#pop button.cur { border-color: var(--chrome); color: var(--chrome); }
/* The popover of a column, or of the list of columns: above the table and its ink. */
#pop { position: fixed; z-index: 20; box-sizing: border-box; min-width: 13rem; max-width: min(24rem, 96vw); overflow-y: auto;
  overscroll-behavior: contain; background: var(--bg); border: 2px solid var(--chrome); padding: 0.5rem 0.6rem; font-size: 0.85rem; }
#pop[hidden] { display: none; }
.pt { margin: 0 0 0.3rem; color: var(--chrome); }
.pr { display: flex; flex-wrap: wrap; gap: 0.3rem; align-items: center; margin: 0.3rem 0; }
.pv-row { display: flex; gap: 0.3rem; align-items: center; padding: 0.05rem 0; }
.pv-row label { flex: 1; cursor: pointer; white-space: nowrap; }
.pv-row button { font-size: 0.75rem; padding: 0 0.3rem; }
.pv-row.na { opacity: 0.45; }
.pn { margin: 0; font-size: 0.75rem; }
.grip { cursor: grab; color: var(--text-muted); user-select: none; }
#pop.wide { max-width: min(34rem, 96vw); }
#pop.wide p { margin: 0.2rem 0 0.5rem; }
#pop.wide p.pt { margin: 0.6rem 0 0.2rem; }
/* Black and white toggles. */
#pop input[type="checkbox"] { appearance: none; -webkit-appearance: none; width: 0.95em; height: 0.95em; margin: 0 0.25em 0 0;
  vertical-align: -0.12em; border: 1.5px solid var(--chrome); border-radius: 0; background: var(--bg); cursor: pointer; }
#pop input[type="checkbox"]:checked { background: var(--chrome); box-shadow: inset 0 0 0 2px var(--bg); }
/* Dragging a column: where it would land. */
.dragging { opacity: 0.4; }
th.drop-before { box-shadow: inset 3px 0 0 var(--chrome); }
th.drop-after { box-shadow: inset -3px 0 0 var(--chrome); }
.pv-row.drop-before { box-shadow: inset 0 2px 0 var(--chrome); }
.pv-row.drop-after { box-shadow: inset 0 -2px 0 var(--chrome); }
td { padding: 0.12rem 0.4rem; border-bottom: 1px solid var(--border); white-space: nowrap; vertical-align: top; }
tr.bug { cursor: pointer; }
tr.bug:hover td, tr.bug.open td { background: var(--code-bg); }
tr.closed td { color: var(--text-muted); }
td.id { font-family: ui-monospace, SFMono-Regular, Menlo, Consolas, monospace; font-size: 0.78rem; }
td.id a { text-decoration: none; }
.pv { text-align: center; padding: 0.12rem 0.15rem; }
/* Every column is as wide as its longest cell, titles included: the table is
   usually wider than its box, and scrolls sideways to the end of the last
   column. A column resized by hand is cut with an ellipsis instead. */
/* The count keeps the width of its widest value, so nothing moves when it is filled in. */
#shown { display: inline-grid; align-self: center; }
#shown > * { grid-area: 1 / 1; white-space: nowrap; }
#shown .ph { visibility: hidden; }
#loading { margin: 2rem 0; }
.spin { display: inline-block; width: 0.8em; height: 0.8em; margin-right: 0.6em; vertical-align: -0.05em;
  border: 2px solid var(--border); border-top-color: var(--chrome); border-radius: 50%; animation: spin 0.8s linear infinite; }
@keyframes spin { to { transform: rotate(360deg); } }
/* A bug's detail: a sheet over 96% of the window, on a dotted veil. */
#modal { position: fixed; inset: 0; z-index: 50; }
#modal[hidden] { display: none; }
#modal-bg { position: absolute; inset: 0; background-image: var(--dots); cursor: pointer; }
.sheet { position: absolute; inset: 2vh 2vw; box-sizing: border-box; display: flex; flex-direction: column;
  background: var(--bg); border: 4px solid var(--chrome); }
#modal-body { flex: 1; overflow-y: auto; overscroll-behavior: contain; padding: 1.4rem 2rem 2rem; font-size: 0.9rem; line-height: 1.5; }
#modal-x { position: absolute; top: 0; right: 0; width: 2rem; height: 2rem; padding: 0.2rem; background: var(--bg);
  color: var(--chrome); border: none; cursor: pointer; z-index: 1; }
#modal-x svg { display: block; width: 100%; height: 100%; }
html.modal-open { overflow: hidden; }
/* A source file, in a second sheet over the bug's. */
#src { position: fixed; inset: 0; z-index: 60; }
#src[hidden] { display: none; }
#src-bg { position: absolute; inset: 0; background-image: var(--dots); cursor: pointer; }
#src .sheet { inset: 5vh 5vw; }
#src-x { position: absolute; top: 0; right: 0; width: 2rem; height: 2rem; padding: 0.2rem; background: var(--bg);
  color: var(--chrome); border: none; cursor: pointer; z-index: 1; }
#src-x svg { display: block; width: 100%; height: 100%; }
#src-path { padding: 0.8rem 3rem 0.6rem 1.2rem; border-bottom: 2px solid var(--chrome); overflow-wrap: anywhere; }
#src-path a { color: inherit; }
#src-copy { align-self: flex-start; margin: 0.5rem 1.2rem 0; }
#src-body { flex: 1; margin: 0; overflow: auto; overscroll-behavior: contain; padding: 0.8rem 1.2rem 1.5rem; tab-size: 4;
  white-space: pre-wrap; overflow-wrap: anywhere;   /* long lines wrap: the sheet never scrolls sideways */
  font-family: ui-monospace, SFMono-Regular, Menlo, Consolas, monospace; font-size: 0.78rem; line-height: 1.45; }
/* A patch: what it adds stands out, what it removes steps back. */
#src-body .add { font-weight: 700; color: var(--chrome); }
#src-body .del { color: var(--text-muted); text-decoration: line-through; text-decoration-color: var(--border); }
#src-body .hunk { color: var(--text-muted); }
.did { margin: 0; font-family: ui-monospace, SFMono-Regular, Menlo, Consolas, monospace; font-size: 0.95rem; color: var(--chrome); }
.dtitle { margin: 0.2rem 2rem 0.8rem 0; font-size: 1.15rem; color: var(--text); }
dl { display: grid; grid-template-columns: max-content 1fr; gap: 0 1rem; margin: 0; }
dt { color: var(--text-muted); }
dd { margin: 0; overflow-wrap: anywhere; }
.st { color: var(--text-muted); }
.st::before { content: "["; } .st::after { content: "]"; }
ul { list-style: none; padding-left: 1.2rem; margin: 0.2rem 0; }
li { position: relative; margin: 0.1rem 0; overflow-wrap: anywhere; }
ul li::before { content: ""; position: absolute; left: -0.85em; top: 0.6em; width: 0.38em; height: 0.38em;
  border-radius: 50%; background: var(--chrome); }
/* Upstream: what the project says of LLM work, comparisons, quotes, and a text to copy. */
.llm { margin: -0.5rem 0 0.8rem; font-size: 0.85rem; color: var(--text-muted); }
pre.cmp, .paste pre { margin: 0.3rem 0 0; padding: 0.6rem 0.8rem; border: 1px solid var(--border); overflow-x: auto;
  font-family: ui-monospace, SFMono-Regular, Menlo, Consolas, monospace; font-size: 0.78rem; line-height: 1.45; }
.paste { margin-top: 1rem; }
.paste summary { cursor: pointer; color: var(--chrome); }
.paste pre { white-space: pre-wrap; overflow-wrap: anywhere; }
.paste .copy { margin: 0.2rem 0 0.4rem; }
blockquote { margin: 0.6rem 0 0.1rem; padding: 0.1rem 0 0.1rem 0.9rem; border-left: 3px solid var(--chrome); }
.qby { margin: 0.1rem 0 0.6rem 0.9rem; font-size: 0.8rem; }
pre.cmp + .qby { margin-left: 0; }
.foot { font-size: 0.8rem; margin-top: 1rem; }
/* The repository and the commit are links that look like the text around them. */
.foot a, .foot a:hover, .foot a:visited { color: inherit; text-decoration: none; }
`;

// Runs as soon as the controls are parsed, before the table has arrived: the
// filters are read from the URL and the title says so at the first paint.
const HEAD_JS = `
const q = document.getElementById('q'), h1 = document.getElementById('title');
const COL = Object.fromEntries(COLS.map((c) => [c.id, c]));
const DEFAULT_ORDER = COLS.map((c) => c.id);
const store = {
  get(k) { try { return JSON.parse(localStorage.getItem(k)); } catch (e) { return null; } },
  set(k, v) { try { localStorage.setItem(k, JSON.stringify(v)); } catch (e) {} },
};

// The view: which columns, in which order, which values of each, sorted how.
// A column without an entry in filters shows every value.
const view = { order: DEFAULT_ORDER.slice(), hidden: [], filters: {}, sort: '', dir: 1, widths: {} };
// shown: the columns asked for; visible: those of them that apply to the
// projects selected (a version column belongs to one project).
const shown = () => view.order.filter((id) => !view.hidden.includes(id));
const applies = (c) => !c.p || !view.filters.project || view.filters.project.includes(c.p);
const visible = () => shown().filter((id) => applies(COL[id]));
const active = () => Object.entries(view.filters).filter(([id]) => applies(COL[id]));
function setLayout(order, hidden) {
  const known = (order ?? []).filter((id, i, a) => COL[id] && a.indexOf(id) === i);
  view.order = known.concat(DEFAULT_ORDER.filter((id) => !known.includes(id)));
  view.hidden = (hidden ?? []).filter((id) => COL[id]);
  if (!shown().length) view.hidden = [];
}

// The title says what the table shows: "Bugs in A, B and C", "Open oob bugs
// in A matching “x”, filtered". It stays on one line: of the wordings below,
// the first that fits the width is used (the last is cut with an ellipsis if
// even it does not).
function retitle() {
  const f = view.filters, ids = f.project ?? Object.keys(PROJECTS), names = ids.map((p) => PROJECTS[p] ?? p);
  const list = (xs) => xs.length < 2 ? xs.join('') : xs.slice(0, -1).join(', ') + ' and ' + xs[xs.length - 1];
  let more = false;
  const words = (vs, open) => {
    if (!vs) return '';
    if (open && vs.length === OPEN.length && OPEN.every((s) => vs.includes(s))) return 'open';
    if (vs.length === 1 || vs.length === 2) return vs.join(' or ');
    more = true; return '';
  };
  const what = [words(f.state, true), words(f.kind, false)].filter(Boolean).concat('bugs').join(' ');
  for (const [id] of active()) if (id !== 'project' && id !== 'state' && id !== 'kind') more = true;
  const head = what[0].toUpperCase() + what.slice(1);
  const text = q.value.trim(), match = text ? ' matching “' + text + '”' : '';
  const where = names.length ? ' in ' + list(names) : ' in no project', count = ' in ' + names.length + ' projects';
  const tail = match + (more ? ', filtered' : ''), brief = (match ? ', searched' : '') + (more ? ', filtered' : '');
  const forms = [head + where + tail];
  if (brief !== tail) forms.push(head + where + brief);
  if (names.length > 1) { forms.push(head + count + tail); if (brief !== tail) forms.push(head + count + brief); forms.push(head + count); }
  else forms.push(head + where);
  forms.push(head);
  for (const x of forms) { h1.textContent = x; if (h1.scrollWidth <= h1.clientWidth) break; }
  h1.title = forms[0];
  document.title = forms[0];
  reink();
}
// The ink is a stencil of the text as it was drawn: redo it when the text changes.
var inkT = 0;
function reink() {
  if (inkT || !window.__fieldChromeRefresh) return;
  inkT = requestAnimationFrame(() => {
    inkT = 0;
    // The engine is handed the controls too (field-chrome.js only knows the nav and headings).
    if (window.__fieldGPURefresh && document.documentElement.classList.contains('fc-gpu'))
      window.__fieldGPURefresh([...document.querySelectorAll((dropReady() ? '#field-toggle, ' : '') + 'nav a, #theme-toggle, h1, .ctl:not([hidden]) > button, .ctl:not([hidden]) > .fc-ring, #shown-n')]);
    else window.__fieldChromeRefresh();
  });
}
const dropReady = () => { try { return document.fonts.check('16px bugs-drop', '\\uE000'); } catch (e) { return false; } };
try { document.fonts.load('16px bugs-drop', '\\uE000').then(reink, () => {}); } catch (e) {}
// The table arrives before or after the GPU tier is up: ink it once both are there.
function inkTable(tries) {
  if (!window.__fieldOn || !navigator.gpu) return;
  if (window.__fieldGPURefresh && document.documentElement.classList.contains('fc-gpu')) reink();
  else if (tries > 0) setTimeout(() => inkTable(tries - 1), 150);
}
window.addEventListener('resize', retitle);

// Filters and search live in the URL's query string (?q=…&project=a,b
// &state=…&7.0.18=present&cols=id,state,title&sort=state&dir=desc), the open
// bug in its #fragment: any view can be linked. Columns and sort are also
// remembered by the browser, and used when the URL names none.
function readView() {
  const p = new URLSearchParams(location.search), saved = store.get('bugs-layout') ?? {};
  q.value = p.get('q') ?? '';
  view.filters = {};
  for (const c of COLS) if (c.f && p.has(c.id)) view.filters[c.id] = p.get(c.id).split(',').filter(Boolean);
  if (p.get('open') === '1') view.filters.state = (view.filters.state ?? OPEN).filter((s) => OPEN.includes(s));
  if (p.has('cols')) { const vis = p.get('cols').split(','); setLayout(vis.concat(saved.order ?? []), DEFAULT_ORDER.filter((id) => !vis.includes(id))); }
  else setLayout(saved.order, saved.hidden);
  // Column widths set by hand, in px: ?widths=title:900,kind:80.
  view.widths = {};
  const ws = p.has('widths') ? p.get('widths').split(',').map((x) => x.split(':')) : Object.entries(saved.widths ?? {});
  for (const [id, w] of ws) if (COL[id] && +w >= 20) view.widths[id] = Math.round(+w);
  const s = p.has('sort') ? p.get('sort') : saved.sort;
  const col = COLS.find((c) => c.id === s) ?? COLS.find((c) => c.label === s);
  view.sort = col ? col.id : '';
  view.dir = (p.has('sort') ? p.get('dir') === 'desc' : saved.dir < 0) ? -1 : 1;
  retitle();
}
readView();
`;

// Runs last, after the rows and the details (two inert <template>s): the
// rows are moved into the table already filtered and sorted, in one step, so
// the page never shows a table it then has to correct.
const TABLE_JS = `
const table = document.getElementById('bugs'), headRow = table.querySelector('thead tr'), tbody = table.tBodies[0];
const details = document.getElementById('details').content;
const modal = document.getElementById('modal'), modalBody = document.getElementById('modal-body');
const pop = document.getElementById('pop'), colsBtn = document.getElementById('cols-btn');
const thOf = {};
for (const th of [...headRow.children]) thOf[th.dataset.id] = th;
var rows = [], rows0 = [];
const el = (tag, props, ...kids) => { const e = Object.assign(document.createElement(tag), props ?? {}); e.append(...kids); return e; };
const cmp = (a, b) => String(a).localeCompare(String(b), undefined, { numeric: true });

// Each row keeps its cells by column, whatever the layout shows of them.
function adopt() {
  rows0 = [...tbody.children]; rows = rows0.slice();
  for (const tr of rows) {
    tr._c = {}; tr._v = {};
    [...tr.children].forEach((td, i) => {
      const c = COLS[i];
      tr._c[c.id] = td; td.classList.add('c' + i);
      if (c.f) tr._v[c.id] = td.dataset.v ?? (td.textContent.trim() || '-');
    });
  }
  for (const c of COLS) if (c.f) {
    const m = new Map();
    for (const tr of rows) {
      const v = tr._v[c.id], e = m.get(v) ?? { v: v, n: 0, k: tr._c[c.id].dataset.k ?? v };
      e.n++; m.set(v, e);
    }
    c.values = [...m.values()].sort((a, b) => (a.v === '-') - (b.v === '-') || cmp(a.k, b.k));
  }
}
const long = (c, v) => v === '-' ? '— none' : c.sym && c.sym[v] ? c.sym[v] + ' ' + v : v;
const brief = (c, v) => v === '-' ? '—' : c.sym && c.sym[v] ? c.sym[v] : v;

// Under each column's name, the values it is showing ("all" when not filtered).
function heads() {
  for (const c of COLS) {
    const th = thOf[c.id], f = view.filters[c.id], hv = th.querySelector('.hv');
    const text = !c.f ? ' ' : !f ? 'all' : !f.length ? 'none' : c.id === 'state' && f.length === OPEN.length && OPEN.every((x) => f.includes(x)) ? 'open' : f.map((v) => brief(c, v)).join(c.pv ? '' : ', ');
    hv.textContent = text;
    th.classList.toggle('on', !!f);
    if (f) th.title = (c.tip ? c.tip + ': ' : '') + (f.length ? f.join(', ') : 'none'); else if (c.tip) th.title = c.tip; else th.removeAttribute('title');
    if (view.sort === c.id) th.setAttribute('aria-sort', view.dir > 0 ? 'ascending' : 'descending'); else th.removeAttribute('aria-sort');
  }
}
// A width set by hand holds for the header and every cell of the column (one
// rule per column, in a stylesheet of its own). Once the title has one, the
// table is as wide as its columns instead of as wide as the page.
const sizeCss = document.head.appendChild(document.createElement('style'));
function sizes() {
  sizeCss.textContent = Object.entries(view.widths).map(([id, w]) =>
    '#bugs .c' + DEFAULT_ORDER.indexOf(id) + '{box-sizing:border-box;width:' + w + 'px;min-width:' + w + 'px;max-width:' + w + 'px;overflow:hidden;text-overflow:ellipsis}#bugs th.c' + DEFAULT_ORDER.indexOf(id) + '{overflow:clip}').join('') +
    (view.widths.title ? '#bugs{min-width:0}' : '');
}
function layout() {
  sizes();
  const vis = visible();
  headRow.replaceChildren(...vis.map((id) => thOf[id]));
  for (const tr of rows0) tr.replaceChildren(...vis.map((id) => tr._c[id]));
}
function order() {
  if (!view.sort) { rows = rows0.slice(); tbody.append(...rows); return; }
  const id = view.sort, dir = view.dir, key = (tr) => { const td = tr._c[id]; return td.dataset.k ?? td.textContent; };
  rows = rows0.slice().sort((a, b) => dir * cmp(key(a), key(b)));
  tbody.append(...rows);
}
function filter() {
  const terms = q.value.toLowerCase().split(/\\s+/).filter(Boolean), fs = active();
  let n = 0;
  for (const tr of rows0) {
    const ok = fs.every(([id, vs]) => vs.includes(tr._v[id])) && terms.every((t) => tr.dataset.text.includes(t));
    tr.hidden = !ok;
    if (ok) n++;
  }
  document.getElementById('shown-n').textContent = n + ' shown';
  retitle();
}

// The view as a query string; \`part\` leaves the columns and the sort out.
function query(part) {
  const p = new URLSearchParams();
  if (q.value.trim()) p.set('q', q.value.trim());
  for (const c of COLS) if (view.filters[c.id]) p.set(c.id, view.filters[c.id].join(','));
  if (!part) {
    const vis = shown();
    if (vis.join() !== DEFAULT_ORDER.join()) p.set('cols', vis.join(','));
    if (view.sort) { p.set('sort', view.sort); if (view.dir < 0) p.set('dir', 'desc'); }
    const ws = Object.entries(view.widths).map(([id, w]) => id + ':' + w);
    if (ws.length) p.set('widths', ws.join(','));
  }
  return p.toString().replace(/%2C/g, ',').replace(/%3A/g, ':');
}
// Rewritten in place, so typing and clicking don't fill the history.
function setUrl(qs) {
  const field = new URLSearchParams(location.search).get('field');
  if (field) qs += (qs ? '&' : '') + 'field=' + encodeURIComponent(field);
  history.replaceState(history.state, '', (qs ? '?' + qs : location.pathname) + location.hash);
}
function scrollBack() {
  const top = table.getBoundingClientRect().top;
  if (top < 0) window.scrollBy({ top: top, behavior: 'smooth' });
}
// After any change of the view. \`keep\`: don't remember the layout (it came from the URL).
function render(o) {
  o = o ?? {};
  layout(); heads(); order(); filter();
  setUrl(query());
  if (!o.keep) store.set('bugs-layout', { order: view.order, hidden: view.hidden, sort: view.sort, dir: view.dir, widths: view.widths });
  presets();
  if (popFor) { drawPop(); place(); }
  if (o.scroll) scrollBack();
  stuck = -1; stick();
}
q.addEventListener('input', () => { filter(); setUrl(query()); presets(); scrollBack(); });

// Saved views. The two built in change the filters only; one you save holds
// everything (columns, order, filters, sort, search) and lives in this browser.
// They are managed in a small sheet: apply, save under a name, update, delete.
const BUILTIN = [{ name: 'all bugs', qs: '', part: true }, { name: 'open only', qs: 'state=' + OPEN.join(','), part: true }];
const saved = () => (store.get('bugs-presets') ?? []).filter((p) => p && typeof p.name === 'string' && typeof p.qs === 'string');
const full = () => { const vis = shown(), qs = query(); return qs + (vis.join() === DEFAULT_ORDER.join() ? (qs ? '&' : '') + 'cols=' + vis.join(',') : ''); };
const keep = (name) => store.set('bugs-presets', saved().filter((p) => p.name !== name).concat({ name: name, qs: full() }));
function usePreset(p) {
  let qs = p.qs;
  if (p.part) { const cur = new URLSearchParams(query()), n = new URLSearchParams(qs); for (const k of ['cols', 'sort', 'dir', 'widths']) if (cur.has(k)) n.set(k, cur.get(k)); qs = n.toString().replace(/%2C/g, ','); }
  setUrl(qs);
  readView();
  if (!p.part && !new URLSearchParams(qs).has('sort')) { view.sort = ''; view.dir = 1; }
  if (!p.part && !new URLSearchParams(qs).has('widths')) view.widths = {};
  render({ scroll: true });
}
var viewsOpen = false, viewsNote = '', sure = '';
function presets() { if (viewsOpen) drawViews(); }
function drawViews() {
  const row = (p, mine) => {
    const cur = p.qs === (p.part ? query(true) : full());
    const r = el('div', { className: 'vrow' + (cur ? ' cur' : '') }, el('button', { type: 'button', className: 'vname', textContent: p.name, title: 'show this view', onclick: () => { closeBug(); usePreset(p); } }),
      el('span', { className: 'muted', textContent: cur ? 'current' : mine ? '' : 'built in' }));
    if (mine) r.append(
      el('button', { type: 'button', textContent: 'update', title: 'replace it with what the table shows now', disabled: cur, onclick: () => { keep(p.name); viewsNote = '“' + p.name + '” updated.'; drawViews(); } }),
      el('button', { type: 'button', textContent: sure === p.name ? 'sure?' : 'delete', onclick: () => {
        if (sure !== p.name) { sure = p.name; drawViews(); return; }
        sure = ''; store.set('bugs-presets', saved().filter((x) => x.name !== p.name)); viewsNote = '“' + p.name + '” deleted.'; drawViews();
      } }));
    return r;
  };
  const name = el('input', { type: 'text', id: 'v-name', placeholder: 'name of the new view', maxLength: 60 });
  const form = el('form', { className: 'vrow', onsubmit: (e) => {
    e.preventDefault();
    const n = name.value.trim();
    if (!n) { viewsNote = 'Give the view a name.'; } else if (BUILTIN.some((p) => p.name === n)) { viewsNote = '“' + n + '” is a built-in view; pick another name.'; }
    else { viewsNote = '“' + n + '” ' + (saved().some((p) => p.name === n) ? 'updated.' : 'saved.'); keep(n); }
    drawViews();
  } }, name, el('button', { type: 'submit', textContent: 'save current view' }));
  const mine = saved();
  modalBody.replaceChildren(el('p', { className: 'did', textContent: 'views' }),
    el('p', { className: 'muted', textContent: 'A view is the columns, their order, the filters, the sort and the search. Saved views stay in this browser; to share one, copy the address.' }),
    ...BUILTIN.map((p) => row(p, false)), ...mine.map((p) => row(p, true)),
    el('h4', { textContent: 'save' }), form, el('p', { className: 'muted', id: 'v-note', textContent: viewsNote || '\\u00a0' }));
}
function openViews() {
  closeBug(); closePop();
  viewsOpen = true; viewsNote = ''; sure = '';
  modal.classList.add('small');
  drawViews();
  modal.hidden = false;
  document.documentElement.classList.add('modal-open');
}
document.getElementById('views-btn').addEventListener('click', openViews);

// One popover, for a column (sort, place, values) or for the list of columns.
var popFor = '';
const lastSel = {};
const helpBtn = document.getElementById('help-btn');
const anchor = () => popFor === '#cols' ? colsBtn : popFor === '#help' ? helpBtn : thOf[popFor];
function place() {
  const a = anchor(); if (!a || !a.isConnected) { closePop(); return; }
  const r = a.getBoundingClientRect(), top = Math.max(4, r.bottom + 2);
  pop.style.top = top + 'px';
  pop.style.maxHeight = Math.max(120, innerHeight - top - 8) + 'px';
  pop.style.left = Math.max(4, Math.min(r.left, document.documentElement.clientWidth - pop.offsetWidth - 4)) + 'px';
}
function openPop(id) { popFor = id; drawPop(); pop.hidden = false; place(); }
function closePop() { popFor = ''; pop.hidden = true; }
const btn = (text, a, more) => { const b = el('button', Object.assign({ type: 'button', textContent: text }, more ?? {})); b.dataset.a = a; return b; };
function drawPop() {
  pop.classList.toggle('wide', popFor === '#help');
  if (popFor === '#help') { pop.replaceChildren(...document.getElementById('help').content.cloneNode(true).childNodes); return; }
  if (popFor === '#cols') { drawCols(); return; }
  const c = COL[popFor], f = view.filters[c.id];
  // One line: the sort (a click turns it up, the next one down), and what is
  // shown (a click goes from all to none to the last selection made).
  const some = f && f.length && f.length < c.values.length;
  if (some) lastSel[c.id] = f.slice();
  const line = el('div', { className: 'pr' }, btn(view.sort !== c.id ? 'sort ↕' : view.dir > 0 ? 'sort ▴' : 'sort ▾', 'sort', { className: view.sort === c.id ? 'cur' : '', title: 'sort by this column: up, then down' }));
  const kids = [el('p', { className: 'pt', textContent: c.tip ?? c.label }), line];
  if (c.f) {
    line.append(btn('show: ' + (!f ? 'all' : !f.length ? 'none' : 'selected'), 'show', { className: f ? 'cur' : '', title: 'all, none' + (lastSel[c.id] ? ', your selection' : '') }));
    const list = el('div', { className: 'pl' });
    for (const x of c.values) {
      const box = el('input', { type: 'checkbox', checked: !f || f.includes(x.v) }); box.dataset.v = x.v;
      const only = btn('only', 'only'); only.dataset.v = x.v;
      list.append(el('div', { className: 'pv-row' }, el('label', null, box, long(c, x.v) + ' ', el('span', { className: 'muted', textContent: String(x.n) })), only));
    }
    kids.push(list);
  }
  pop.replaceChildren(...kids);
}
// The columns, then each project's version columns; rows are dragged to reorder.
function drawCols() {
  const row = (id) => {
    const c = COL[id], box = el('input', { type: 'checkbox', checked: !view.hidden.includes(id) }); box.dataset.col = id;
    const r = el('div', { className: 'pv-row' + (applies(c) ? '' : ' na') }, el('span', { className: 'grip', textContent: '⠿', title: 'drag to move' }),
      el('label', null, box, (c.p ? c.id : c.label) + ' ', view.filters[id] ? el('span', { className: 'muted', textContent: 'filtered' }) : ''));
    dragging(r, id, false);
    return r;
  };
  const main = el('div', { className: 'pl' }), by = {};
  for (const id of view.order) { const c = COL[id]; if (c.p) (by[c.p] = by[c.p] ?? []).push(row(id)); else main.append(row(id)); }
  const kids = [el('p', { className: 'pt', textContent: 'columns' }), main];
  for (const p in by) {
    const name = PROJECTS[p] ?? p;
    kids.push(el('p', { className: 'pt', textContent: name + ' versions' }));
    if (!applies({ p: p })) kids.push(el('p', { className: 'muted pn', textContent: 'shown when ' + name + ' is among the projects' }));
    kids.push(el('div', { className: 'pl' }, ...by[p]));
  }
  kids.push(el('div', { className: 'pr' }, btn('show all', 'showall'), btn('reset', 'reset', { title: 'default columns, order and widths, no sort' })));
  pop.replaceChildren(...kids);
}
// Drag and drop of a column, by its header (sideways) or its row in "columns".
var dragId = '', resizing = false;
const unmark = () => { for (const x of document.querySelectorAll('.drop-before, .drop-after, .dragging')) x.classList.remove('drop-before', 'drop-after', 'dragging'); };
function moveCol(id, target, after) {
  const o = view.order.filter((x) => x !== id), at = o.indexOf(target);
  if (!id || id === target || at < 0) return;
  o.splice(at + (after ? 1 : 0), 0, id);
  view.order = o;
  render();
}
function dragging(node, id, sideways) {
  const after = (e) => { const r = node.getBoundingClientRect(); return sideways ? e.clientX > r.left + r.width / 2 : e.clientY > r.top + r.height / 2; };
  node.draggable = true;
  node.addEventListener('dragstart', (e) => { if (resizing) { e.preventDefault(); return; } dragId = id; if (e.dataTransfer) { e.dataTransfer.effectAllowed = 'move'; e.dataTransfer.setData('text/plain', id); } node.classList.add('dragging'); });
  node.addEventListener('dragend', () => { dragId = ''; unmark(); });
  node.addEventListener('dragover', (e) => {
    if (!dragId || dragId === id) return;
    e.preventDefault();
    // One line per gap: "after this one" is shown as "before the next one".
    const next = after(e) ? node.nextElementSibling : node, to = next ?? node, cls = next ? 'drop-before' : 'drop-after';
    if (to.classList.contains(cls)) return;
    for (const x of document.querySelectorAll('.drop-before, .drop-after')) x.classList.remove('drop-before', 'drop-after');
    to.classList.add(cls);
  });
  node.addEventListener('drop', (e) => { if (!dragId) return; e.preventDefault(); const from = dragId, a = after(e); dragId = ''; unmark(); moveCol(from, id, a); });
}
pop.addEventListener('click', (e) => {
  const b = e.target.closest('button[data-a]'); if (!b || !popFor) return;
  const a = b.dataset.a, id = popFor, c = COL[id];
  if (a === 'sort') { if (view.sort === id) view.dir = -view.dir; else { view.sort = id; view.dir = 1; } render(); }
  else if (a === 'show') {
    const f = view.filters[id], last = lastSel[id];
    if (!f) view.filters[id] = []; else if (!f.length && last) view.filters[id] = last.slice(); else delete view.filters[id];
    render({ scroll: true });
  }
  else if (a === 'only') { view.filters[id] = [b.dataset.v]; render({ scroll: true }); }
  else if (a === 'showall') { view.hidden = []; render(); }
  else if (a === 'reset') { view.order = DEFAULT_ORDER.slice(); view.hidden = []; view.sort = ''; view.dir = 1; view.widths = {}; render(); }
});
pop.addEventListener('change', (e) => {
  const box = e.target; if (!box.dataset) return;
  if (box.dataset.col) {
    const id = box.dataset.col;
    if (box.checked) view.hidden = view.hidden.filter((x) => x !== id); else if (shown().length > 1) view.hidden.push(id);
    render(); return;
  }
  const c = COL[popFor]; if (!c || !c.f) return;
  const on = [...pop.querySelectorAll('input[data-v]')].filter((x) => x.checked).map((x) => x.dataset.v);
  if (on.length === c.values.length) delete view.filters[c.id]; else view.filters[c.id] = on;
  render({ scroll: true });
});
for (const id in thOf) {
  const th = thOf[id], go = () => { if (popFor === id) closePop(); else openPop(id); };
  th.addEventListener('click', go);
  dragging(th, id, true);
  th.classList.add('c' + DEFAULT_ORDER.indexOf(id));
  // Resize by the right edge: drag, or double-click to fit the longest cell.
  const rz = th.querySelector('.rz');
  let lastDown = 0;
  rz.addEventListener('click', (e) => e.stopPropagation());
  rz.addEventListener('pointerdown', (e) => {
    e.preventDefault(); e.stopPropagation();
    resizing = true; rz.classList.add('on'); closePop();
    const x0 = e.clientX, w0 = th.getBoundingClientRect().width, twice = e.timeStamp - lastDown < 400;
    lastDown = twice ? 0 : e.timeStamp;
    if (twice) {
      // Fit the longest visible cell. Measured with the column's width taken off.
      delete view.widths[id]; sizes();
      let w = th.scrollWidth;
      for (const tr of rows0) if (!tr.hidden) w = Math.max(w, tr._c[id].scrollWidth);
      view.widths[id] = Math.min(4000, w + 2);
    }
    const move = (m) => { view.widths[id] = Math.max(24, Math.round(w0 + m.clientX - x0)); sizes(); };
    const up = () => {
      removeEventListener('pointermove', move); removeEventListener('pointerup', up); removeEventListener('pointercancel', up);
      rz.classList.remove('on'); setTimeout(() => { resizing = false; }, 0);
      render();
    };
    addEventListener('pointermove', move); addEventListener('pointerup', up); addEventListener('pointercancel', up);
  });
  th.addEventListener('keydown', (e) => { if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); go(); } });
}
colsBtn.addEventListener('click', () => { if (popFor === '#cols') closePop(); else openPop('#cols'); });
helpBtn.addEventListener('click', () => { if (popFor === '#help') closePop(); else openPop('#help'); });
// The header stays at the top of the window while the page scrolls down the
// table; sideways, the box scrolls and the ink is laid again once it stops.
const wrap = document.querySelector('.wrap');
var stuck = -1;
function stick() {
  const r = wrap.getBoundingClientRect(), y = Math.round(Math.max(0, Math.min(-r.top, r.height - headRow.offsetHeight * 2)));
  if (y === stuck) return;
  stuck = y;
  for (const id in thOf) thOf[id].style.transform = y ? 'translateY(' + y + 'px)' : '';
}
window.addEventListener('scroll', () => { stick(); if (popFor) place(); }, { passive: true });
wrap.addEventListener('scroll', () => { if (popFor) place(); }, { passive: true });
window.addEventListener('resize', () => { stick(); if (popFor) place(); });

// A bug's detail opens in the sheet; the filters and the table stay as they are behind it.
function openBug(uuid) {
  const d = details.getElementById('d-' + uuid);
  if (!d) return false;
  for (const tr of tbody.querySelectorAll('tr.open')) tr.classList.remove('open');
  const tr = document.getElementById(uuid);
  if (tr) tr.classList.add('open');
  viewsOpen = false; modal.classList.remove('small');
  modalBody.replaceChildren(...d.cloneNode(true).childNodes);
  modal.hidden = false;
  document.documentElement.classList.add('modal-open');
  modalBody.scrollTop = 0;
  return true;
}
function closeBug() {
  if (modal.hidden) return;
  modal.hidden = true; viewsOpen = false; modal.classList.remove('small');
  document.documentElement.classList.remove('modal-open');
  for (const tr of tbody.querySelectorAll('tr.open')) tr.classList.remove('open');
  if (location.hash) history.replaceState(history.state, '', location.pathname + location.search);
}

// Show a bug by uuid, id or alias.
function reveal(name) {
  if (!name) { closeBug(); return; }
  const uuid = details.getElementById('d-' + name) ? name : NAMES[name.toLowerCase()];
  if (!uuid || !openBug(uuid)) return;
  if (location.hash !== '#' + uuid) history.replaceState(history.state, '', '#' + uuid);
  const tr = document.getElementById(uuid);
  if (tr && !tr.hidden) tr.scrollIntoView({ block: 'nearest' });
}
const hashName = () => decodeURIComponent(location.hash.slice(1));
window.addEventListener('hashchange', () => reveal(hashName()));
window.addEventListener('popstate', () => { readView(); render({ keep: true }); reveal(hashName()); });
document.addEventListener('keydown', (e) => { if (e.key === 'Escape') { if (!srcBox.hidden) closeSrc(); else if (popFor) closePop(); else closeBug(); } });

// A source file named in a bug's detail opens in a second sheet, over the
// bug's. The files are beside the page (src/…), fetched when asked for.
const srcBox = document.getElementById('src'), srcBody = document.getElementById('src-body'), srcPath = document.getElementById('src-path');
const srcCopy = document.getElementById('src-copy');
// What the sheet's "copy" takes: the file, or, of a draft for upstream (issue.md, issue-*.md
// or pr.md, in a submission or as a hunt handed it over), what follows its first line of ---:
// above that line the writer speaks to the reviewer.
var srcAsked = 0, srcText = null;
function closeSrc() { srcBox.hidden = true; srcBody.textContent = ''; srcCopy.hidden = true; srcText = null; }
function openSrc(path, href) {
  const asked = ++srcAsked;
  srcCopy.hidden = true; srcText = null;
  srcPath.replaceChildren(REPO ? el('a', { href: REPO + path, target: '_blank', rel: 'noopener noreferrer', textContent: path, title: 'this file on GitHub' }) : path);
  srcBody.textContent = 'loading…';
  srcBox.hidden = false;
  fetch(href).then((r) => { if (!r.ok) throw new Error(r.status); return r.text(); }).then((text) => {
    if (asked !== srcAsked) return;
    const lines = text.split('\\n'), cut = lines.indexOf('---');
    const draft = cut >= 0 && /[/](issue(-[^/]*)?|pr)[.]md$/.test(path);
    srcText = draft ? lines.slice(cut + 1).join('\\n').trim() + '\\n' : text;
    srcCopy.dataset.label = srcCopy.textContent = draft ? 'copy the part to post' : 'copy';
    srcCopy.hidden = false;
    if (!/\\.(patch|diff)$/.test(path)) { srcBody.textContent = text; return; }
    // A patch: its header as it is, then added, removed and hunk lines marked.
    let inDiff = false;
    srcBody.replaceChildren(...text.split('\\n').map((line) => {
      if (line.startsWith('diff --git')) inDiff = true;
      const cls = !inDiff ? '' : line.startsWith('@@') ? 'hunk' : /^\\+(?!\\+\\+ )/.test(line) ? 'add' : /^-(?!-- )/.test(line) ? 'del' : '';
      return el('span', { className: cls, textContent: line + '\\n' });
    }));
  }).catch(() => {
    if (asked !== srcAsked) return;
    srcBody.textContent = 'This file could not be loaded (the page was opened without its src/ folder, or as a local file).\\nIn the repository it is at ' + path;
  });
}
// "copy" puts the text of its box on the clipboard. The Clipboard API needs a
// secure context (https, or localhost): elsewhere the text is selected and
// copied the old way, and stays selected if that fails too.
function copyBox(btn) {
  const pre = btn.parentElement.querySelector('pre'), label = btn.dataset.label || 'copy';
  const text = btn === srcCopy && srcText !== null ? srcText : pre.textContent;
  const done = (ok) => { btn.textContent = ok ? 'copied' : 'selected: copy it by hand'; setTimeout(() => { btn.textContent = label; }, 1800); };
  const old = () => {
    let ok = false;
    if (text !== pre.textContent) {
      // Part of what is shown: the old way copies a selection, so it gets a field of its own.
      const area = el('textarea', { value: text, readOnly: true });
      area.style.cssText = 'position: fixed; top: 0; left: 0; opacity: 0;';
      btn.parentElement.append(area); area.select();
      try { ok = document.execCommand('copy'); } catch (e) {}
      area.remove();
      if (ok) { done(true); return; }
    }
    const r = document.createRange(), s = getSelection();
    r.selectNodeContents(pre); s.removeAllRanges(); s.addRange(r);
    if (text === pre.textContent) try { ok = document.execCommand('copy'); } catch (e) {}
    if (ok) s.removeAllRanges();
    done(ok);
  };
  if (navigator.clipboard && window.isSecureContext) navigator.clipboard.writeText(text).then(() => done(true), old); else old();
}
document.getElementById('up-btn').addEventListener('click', () => reveal('upstream'));
document.getElementById('src-bg').addEventListener('click', closeSrc);
document.getElementById('src-x').addEventListener('click', closeSrc);
document.getElementById('modal-bg').addEventListener('click', closeBug);
document.getElementById('modal-x').addEventListener('click', closeBug);

document.addEventListener('click', (e) => {
  if (popFor && e.target.isConnected && !e.target.closest('#pop, #bugs th, #cols-btn, #help-btn, #views-btn')) { closePop(); if (e.target.closest('tr.bug') && !e.target.closest('a')) return; }
  const copy = e.target.closest('button.copy');
  if (copy) { copyBox(copy); return; }
  const file = e.target.closest('a.src');
  if (file) { e.preventDefault(); openSrc(file.getAttribute('href').slice(4), file.getAttribute('href')); return; }
  const a = e.target.closest('a[href^="#"]');
  const tr = e.target.closest('tr.bug');
  if (a) { e.preventDefault(); reveal(a.getAttribute('href').slice(1)); return; }
  if (!tr || String(getSelection())) return;
  reveal(tr.id);
});

// After the first paint (the loader shows meanwhile): rows in, laid out, filtered, sorted, shown.
requestAnimationFrame(() => setTimeout(() => {
  tbody.append(...document.getElementById('rows').content.querySelector('tbody').children);
  adopt();
  readView();
  render({ keep: true });
  document.getElementById('loading').remove();
  table.hidden = false;
  reveal(hashName());
  inkTable(80);
  if (window.__fieldOn && window.__tableInk) window.__tableInk(document.querySelector('.tablebox'));
}, 0));
`;

if (import.meta.main) {
  const args = process.argv.slice(2);
  let pub = false, field = true, dir = join(ROOT, "site");
  for (let i = 0; i < args.length; i++) {
    if (args[i] === "--public") pub = true;
    else if (args[i] === "--no-field") field = false;
    else if (args[i] === "--out" && args[i + 1]) dir = resolve(args[++i]);
    else {
      console.error("usage: bun run site [--public] [--no-field] [--out dir]");
      process.exit(2);
    }
  }
  const git = (...a: string[]) => Bun.spawnSync(["git", ...a], { cwd: ROOT }).stdout.toString().trim();
  const commit = git("rev-parse", "--short", "HEAD"), sha = git("rev-parse", "HEAD");
  // git@github.com:owner/name.git or https://github.com/owner/name(.git) → the repository's page.
  const gh = git("remote", "get-url", "origin").match(/github\.com[:/]([^/]+\/[^/]+?)(?:\.git)?$/);
  const repo = gh ? `https://github.com/${gh[1]}` : undefined;
  const t = await load();
  const names = Object.fromEntries((await readToml(join(DATA, "projects.toml"))).project.map((p: any) => [p.id, p.name ?? p.id]));
  // The source files the details link to are copied beside the page, under
  // src/ (rebuilt each time). A public page gets those of its bugs only, and
  // none that names a bug it hides.
  const shownBugs = pub ? t.bugs.filter((b) => b.disclosure === "public") : t.bugs;
  const hidden = pub ? t.bugs.filter((b) => b.disclosure !== "public").flatMap((b) => [b.uuid, b.id, ...(b.aliases ?? [])]).filter(Boolean).map((n) => n.toLowerCase()) : [];
  const leaks = (p: string) => {
    if (!hidden.length) return false;
    const lower = readFileSync(join(ROOT, p), "utf8").toLowerCase(), words = new Set(lower.match(/[\w-]+/g));
    return hidden.some((n) => (/^[\w-]+$/.test(n) ? words.has(n) : lower.includes(n)));
  };
  const code = new Map<string, SourceGroup[]>(), copy = new Set<string>(), safe = new Map<string, boolean>();
  let withheld = 0;
  for (const b of shownBugs) {
    const groups = sourcesOf(b).map((g) => ({ ...g, files: g.files.filter((f) => {
      if (!safe.has(f.path)) { safe.set(f.path, !leaks(f.path)); if (!safe.get(f.path)) withheld++; }
      return safe.get(f.path);
    }) })).filter((g) => g.files.length);
    if (groups.length) code.set(b.uuid, groups);
    for (const g of groups) for (const f of g.files) copy.add(f.path);
  }
  // What the submissions hold (the drafts to send, the patches as sent): on the private page only.
  const sent = new Map<string, Sent>();
  if (!pub) for (const s of t.submissions) {
    const x = sentOf(s);
    if (x.groups.length) sent.set(s.id, x);
    for (const g of x.groups) for (const f of g.files) copy.add(f.path);
  }
  const html = renderSite(t, { public: pub, commit, repo, sha, names, field, code, sent });
  mkdirSync(dir, { recursive: true });
  rmSync(join(dir, "src"), { recursive: true, force: true });
  for (const p of copy) { mkdirSync(dirname(join(dir, "src", p)), { recursive: true }); cpSync(join(ROOT, p), join(dir, "src", p)); }
  let srcBytes = 0; for (const p of copy) srcBytes += statSync(join(ROOT, p)).size;
  console.log(`site: ${copy.size} source files → ${relative(process.cwd(), join(dir, "src")) || "src"} (${Math.round(srcBytes / 1024)} KiB)${withheld ? `, ${withheld} withheld (they name a hidden bug)` : ""}`);
  await Bun.write(join(dir, "index.html"), html);
  const n = pub ? t.bugs.filter((b) => b.disclosure === "public").length : t.bugs.length;
  const out = join(dir, "index.html"), rel = relative(process.cwd(), out);
  console.log(`site: ${n} bugs${pub ? " (public)" : ""} → ${rel.startsWith("..") ? out : rel} (${Math.round(html.length / 1024)} KiB)`);
}
