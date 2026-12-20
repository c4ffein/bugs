// The views: list's filters, show's reverse links, site's anchors and --public.
import { expect, test } from "bun:test";
import { mkdtempSync, readFileSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { filterBugs, parseFilters, table } from "../src/list";
import { showText } from "../src/show";
import { renderSite, sentOf, textToPost } from "../src/site";
import { CLOSED, Tracker, comparisonText, issueText, llmLine, load } from "../src/views";

const ROOT = join(import.meta.dir, "..");
const t = await load();
const list = (args: string[]) => filterBugs(t.bugs, parseFilters(args));

// A small made-up tracker: one bug of each kind of link, a private bug, and
// the fields the data model is about to gain.
let n = 0;
const bug = (id: string, more: any = {}): any => ({
  uuid: `00000000-0000-4000-8000-${String(++n).padStart(12, "0")}`,
  id, project: "scotch", title: `title of ${id}`, state: "confirmed", disclosure: "public", file: `${ROOT}/x/${id}.toml`, ...more,
});
function fixture() {
  const a = bug("scotch-a", { presence: { "7.0.18": "partially-fixed" }, residue: "one site left", state: "unclear",
    unclear: "maybe only a doc gap", mystery: "a field no view knows" });
  const b = bug("scotch-b", { state: "duplicate", link: [{ to: "scotch-a", rel: "duplicate-of", reason: "same thing" }] });
  const c = bug("scotch-c", { link: [{ to: "scotch-a", rel: "covered-by" }, { to: a.uuid, rel: "incomplete-fix-of" }, { to: "scotch-a", rel: "related" }] });
  const d = bug("scotch-d", { state: "split", link: [{ to: "scotch-a", rel: "split-into" }, { to: "scotch-c", rel: "split-into" }] });
  const p = bug("scotch-private", { disclosure: "private", title: "a secret", link: [{ to: "scotch-a", rel: "same-root-cause" }] });
  a.link = [{ to: "scotch-c", rel: "related" }, { to: "scotch-private", rel: "masked-by" }];
  const subs = [{ id: "scotch-fix-report", title: "the fix", state: "sent", fixes: ["scotch-a", "scotch-private"] }];
  return { a, b, c, d, p, t: new Tracker([a, b, c, d, p], subs) };
}

test("list: --project, repeated --state, --kind, --text, --open", () => {
  expect(list(["--project", "linux"]).every((b) => b.project === "linux")).toBe(true);
  expect(list(["--project", "linux"]).length).toBe(t.bugs.filter((b) => b.project === "linux").length);
  const two = list(["--state", "duplicate", "--state", "split"]);
  expect(two.length).toBe(t.bugs.filter((b) => ["duplicate", "split"].includes(b.state)).length);
  expect(new Set(two.map((b) => b.state))).toEqual(new Set(["duplicate", "split"]));
  expect(list(["--state", "duplicate,split"]).length).toBe(two.length);
  expect(list(["--kind", "oob"]).every((b) => b.kind === "oob")).toBe(true);
  expect(list(["--text", "DOMNNBR"]).map((b) => b.id)).toContain("scotch-kgraphmapfm-domnnbr");
  expect(list(["--text", "kgraph_map_fm.c"]).length).toBeGreaterThan(1); // matches `where`
  const open = list(["--open"]);
  expect(open.some((b) => CLOSED.includes(b.state))).toBe(false);
  expect(open.length).toBe(t.bugs.filter((b) => !CLOSED.includes(b.state)).length);
  expect(() => parseFilters(["--bogus"])).toThrow();
});

test("list: sorted by project then id, unknown states count as open", () => {
  const all = list([]);
  const keys = all.map((b) => `${b.project}\u0000${b.id}`);
  expect(keys).toEqual([...keys].sort((x, y) => x.localeCompare(y)));
  const f = fixture();
  expect(filterBugs(f.t.bugs, parseFilters(["--open"])).map((b) => b.id)).toEqual(["scotch-a", "scotch-c", "scotch-private"]);
  const lines = table(f.t.bugs, 40);
  expect(lines.every((l) => l.length <= 40)).toBe(true);
  expect(lines.find((l) => l.startsWith("scotch-a "))).toContain("~");
});

test("show: reverse links from real data", () => {
  const g02 = showText(t, t.resolve("scotch-ps3-g02-6")!);
  expect(g02).toMatch(/duplicated by\s+scotch-ps3-g12-3/);
  expect(showText(t, t.resolve("scotch-sep-23")!)).toMatch(/split from\s+scotch-sa09-12-bundle/);
  expect(t.resolve("PS3-G02-4")?.id).toBe("scotch-ps3-g12-1"); // alias
  expect(t.resolve("db3640cf-3a04-42bd-aa89-38b196107b4a")?.id).toBe("scotch-kgraphmapfm-domnnbr");
  const fm = showText(t, t.resolve("scotch-kgraphmapfm-domnnbr")!);
  expect(fm).toContain("scotch-props-2026-10-report [planned]");
  expect(fm).toContain("hegel-c-findings: id=scotch-kgraphmapfm-domnnbr");
  expect(fm).not.toContain("how = ");
  expect(showText(t, t.resolve("scotch-kgraphmapfm-domnnbr")!, true)).toContain('[imported.hegel-c-findings]\nid = "scotch-kgraphmapfm-domnnbr"');
});

test("show: every reverse label, symmetric links once, new fields shown", () => {
  const { a, t: ft } = fixture();
  const s = showText(ft, a);
  expect(s).toMatch(/duplicated by\s+scotch-b/);
  expect(s).toMatch(/why: same thing/);
  expect(s).toMatch(/covers\s+scotch-c/);
  expect(s).toMatch(/fixed incompletely by\s+scotch-c/); // linked by uuid
  expect(s).toMatch(/split from\s+scotch-d/);
  expect(s).toMatch(/masked by\s+scotch-private/);
  expect(s).toMatch(/same root cause as\s+scotch-private/);
  expect(s.match(/related to\s+scotch-c/g)?.length).toBe(1); // stored on both sides, shown once
  expect(s).toContain("scotch-a  [unclear]");
  expect(s).toMatch(/7\.0\.18\s+partially-fixed\s+\(residue: one site left\)/);
  expect(s).toMatch(/unclear\s+maybe only a doc gap/);
  expect(s).toMatch(/mystery\s+a field no view knows/);
  expect(s).toContain("scotch-fix-report [sent]");
});

test("site --public drops non-public bugs and every reference to them", () => {
  const f = fixture();
  const all = renderSite(f.t);
  expect(all).toContain(`id="${f.p.uuid}"`);
  const pub = renderSite(f.t, { public: true });
  for (const b of [f.a, f.b, f.c, f.d]) expect(pub).toContain(`id="${b.uuid}"`);
  expect(pub).not.toContain(f.p.uuid);
  expect(pub).not.toContain("scotch-private");
  expect(pub).not.toContain("a secret");
  expect(pub).toContain("scotch-fix-report"); // the submission stays, without its private bug
  expect(pub).toContain(`<a href="#${f.a.uuid}">scotch-a</a>`); // in-page links to public bugs
  // A public bug whose text names a private one: refused, not published.
  f.c.notes = "see scotch-private";
  expect(() => renderSite(new Tracker([f.a, f.c, f.p]), { public: true })).toThrow(/scotch-private/);
});

test("site: every public bug has its uuid anchor, and #id redirects", () => {
  const dir = mkdtempSync(join(tmpdir(), "bugs-site-"));
  try {
    const r = Bun.spawnSync(["bun", "src/site.ts", "--public", "--out", dir], { cwd: ROOT });
    expect(r.exitCode).toBe(0);
    const html = readFileSync(join(dir, "index.html"), "utf8");
    const pub = t.bugs.filter((b) => b.disclosure === "public");
    for (const b of pub) expect(html).toContain(`<tr class="bug${["not-a-bug", "withdrawn", "duplicate", "split", "fixed-upstream"].includes(b.state) ? " closed" : ""}" id="${b.uuid}"`);
    expect(html.match(/<tr class="bug/g)?.length).toBe(pub.length);
    expect(html).toContain(`"scotch-kgraphmapfm-domnnbr":"db3640cf-3a04-42bd-aa89-38b196107b4a"`);
    expect(html).not.toMatch(/<(script|link)[^>]+(src|href)=/); // self-contained
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
});

// A project that refuses LLM work, a suspected bug of it with a known upstream
// issue and a comparison, a confirmed one without, and a planned report of both.
function upstreamFixture() {
  const project = { id: "scotch", name: "Scotch", upstream: "https://example.org/scotch", llm: { status: "refused", read: "2026-12-08",
    summary: "refused in a comment", quote: [{ text: "No LLM <contributions> at this time.", by: "a maintainer", date: "2026-11-07", url: "https://example.org/scotch/pull/1#c2" }] } };
  const shows = [
    { program: "ours 1.0", screen: ["aa", "  "], cursor: [0, 1], pending_wrap: true },
    { program: "xterm 398", screen: ["aa", "a "], cursor: [1, 1] },
    { program: "tmux 3.5a", screen: ["aa", "a "], cursor: [1, 1], pending_wrap: false },
  ];
  const a = bug("scotch-wrap", { state: "suspected", where: "a guess at the function",
    upstream_issue: [{ url: "https://example.org/scotch/issues/9", title: "wrap goes wrong", state: "open", rel: "unsure", read: "2026-12-08", note: "not compared" }],
    comparison: [{ input: "printf 'aa\\0337a'", columns: 2, rows: 2, date: "2026-12-08", by: "make screens", shows }] });
  const b = bug("scotch-crash", { where: "src/x.c: f()", repro: "gord -x", versions_seen: ["7.0.18"] });
  const p = bug("scotch-hidden", { disclosure: "private" });
  const subs = [{ id: "scotch-wrap-report", project: "scotch", title: "two things", kind: "report", state: "planned", fixes: ["scotch-wrap", "scotch-crash", "scotch-hidden"] }];
  return { a, b, p, project, t: new Tracker([a, b, p], subs, [project]) };
}

test("a comparison groups the programs that show the same thing, cursor counted from 1", () => {
  const { a } = upstreamFixture();
  expect(comparisonText(a.comparison[0])).toBe([
    "printf 'aa\\0337a'      (screen: 2 columns x 2 rows)", "",
    "ours 1.0", "    |aa|", "    |  |", "    cursor: row 1, column 2", "",
    "xterm 398, tmux 3.5a", "    |aa|", "    |a |", "    cursor: row 2, column 2",
  ].join("\n"));
});

test("the text for an issue holds the records' facts: no guessed `where`, what the tracker already has", () => {
  const { a, b } = upstreamFixture();
  const text = issueText([a, b]);
  expect(text).toContain("### title of scotch-wrap");
  expect(text).not.toContain("a guess at the function");               // suspected: the cause is not settled
  expect(text).toContain("- https://example.org/scotch/issues/9 (open, may be the same bug): wrap goes wrong");
  expect(text).toContain("Where: src/x.c: f()");                        // confirmed
  expect(text).toContain("Reproducer: gord -x");
  expect(text).toContain("Seen in: 7.0.18");
  expect(text.match(/^```$/gm)?.length).toBe(2);                         // one fenced comparison
});

test("show and site: what upstream says of LLM work, what it already has, what to send", () => {
  const f = upstreamFixture();
  expect(llmLine(f.project)).toBe("LLM contributions: refused (read 2026-12-08)");
  expect(llmLine({ id: "x" })).toBe("LLM contributions: not looked up");
  const s = showText(f.t, f.a);
  expect(s).toMatch(/upstream\s+LLM contributions: refused/);
  expect(s).toContain("https://example.org/scotch/issues/9 [open] may be the same bug: wrap goes wrong");
  expect(s).toContain("xterm 398, tmux 3.5a");

  const html = renderSite(f.t);
  expect(html).toContain(`<a href="#project-scotch">Scotch upstream</a> · LLM contributions: refused (read 2026-12-08)`);
  expect(html).toContain(`<div id="d-project-scotch">`);
  expect(html).toContain("<blockquote>No LLM &#60;contributions&#62; at this time.</blockquote>");   // word for word, escaped
  expect(html).toContain(`<div id="d-submission-scotch-wrap-report">`);
  expect(html).toContain(`<a href="#submission-scotch-wrap-report">scotch-wrap-report</a>`);
  expect(html).toContain("text for one issue about these 3 bugs");
  expect(html).toContain(`<div id="d-upstream">`);
  expect(html).toContain("text for an issue about this bug");            // on the bug that has a comparison

  // A public page keeps the project's sheet and has none for a submission, which may name a hidden bug.
  const pub = renderSite(f.t, { public: true });
  expect(pub).toContain(`<div id="d-project-scotch">`);
  expect(pub).not.toContain("d-submission-");
  expect(pub).not.toContain("#submission-");
  expect(pub).not.toContain("scotch-hidden");
});

test("site: what a submission holds, and a draft's text to post, on its sheet and on its bug's; never on a public page", () => {
  const id = "libhegel-leap-day-not-nearest-report", file = `data/submissions/${id}/v1/issue.md`;
  const sent = new Map(t.submissions.map((s) => [s.id, sentOf(s)]));
  expect(sent.get(id)!.groups.map((g) => [g.what, g.files.map((f) => f.path)])).toEqual([["v1", [file]]]);
  // The text to post is what follows the first line of ---: the writer's notes to the reviewer stay out of it.
  const text = sent.get(id)!.texts[0].text;
  expect(text.startsWith("# A date failing on every 29 February")).toBe(true);
  expect(text).not.toContain("not posted");
  expect(textToPost("to the reviewer\n---\npost\n---\nthis\n")).toBe("post\n---\nthis\n");
  expect(textToPost("no line at all\n")).toBe("no line at all\n");
  // One submission holds a bug's issue, its pull request text and its patch.
  const fix = sent.get("libhegel-grammar-shrink-cap-fix")!;
  expect(fix.groups[0].files.map((f) => f.label)).toEqual(["fix.patch", "issue.md", "pr.md"]);
  expect(fix.texts.map((x) => x.label)).toEqual(["draft issue: the text to post", "draft pull request: the text to post"]);
  // A submission that was sent offers its files, newest version first, and no text to post.
  const series = sent.get("linux-sg-split-series")!;
  expect(series.groups.map((g) => g.what)).toEqual(["v3-ours", "v3-agent", "v2", "v1"]);
  expect(series.texts).toEqual([]);
  const html = renderSite(t, { sent });
  const link = `<a class="src" href="src/${file}">issue.md</a>`;
  expect(html.split(link).length - 1).toBe(2);              // on the submission's sheet and on its bug's
  expect(html).toContain("draft issue: the text to post");
  expect(html).toContain("<h4>what would be sent</h4>");
  expect(html).toContain("<h4>what was sent</h4>");
  const pub = renderSite(t, { public: true, sent });
  expect(pub).not.toContain("src/data/submissions/");
  expect(pub).not.toContain("the text to post");
});
