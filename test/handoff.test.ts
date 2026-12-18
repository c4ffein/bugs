// hunts/SENDING.md and hunts/check-handoff.py: the brief and the checker given
// to agents in other containers (CLAUDE.md, "Work arriving from other
// containers").  They are read where blind hunts run, so they name no bug;
// and they are one contract with hunts/INTAKE.md and src/intake.ts.
import { expect, test } from "bun:test";
import { mkdirSync, mkdtempSync, readFileSync, rmSync, symlinkSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join } from "node:path";
import { carried, findingsOf, isDraft, readRun, tally } from "../src/intake";
import { DATA, ROOT, bugs, readToml } from "../src/lib";

const SENT = ["hunts/SENDING.md", "hunts/check-handoff.py"];
const text = (p: string) => readFileSync(join(ROOT, p), "utf8");
const python = Bun.which("python3");

test("what a sender is given names no bug", async () => {
  const names = new Set<string>();
  for (const line of text("data/uuids.txt").split("\n")) for (const w of line.split(/\s+/)) if (w.length > 8) names.add(w);
  for (const b of await bugs()) for (const n of [b.uuid, b.id, ...(b.aliases ?? [])]) if (n) names.add(String(n));
  expect(names.size).toBeGreaterThan(400);
  for (const p of SENT) {
    const t = text(p);
    expect([...names].filter((n) => t.includes(n)).map((n) => `${p} names ${n}`)).toEqual([]);
    expect(t).not.toMatch(/[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}/);   // no uuid at all
    expect(t).not.toMatch(/\b[0-9a-f]{12,40}\b/);                                           // no commit: a fix names its bug
  }
});

test("the brief lists the projects of data/projects.toml", async () => {
  const ids = ((await readToml(join(DATA, "projects.toml"))).project ?? []).map((p: any) => p.id).sort();
  const line = text("hunts/SENDING.md").replace(/\s+/g, " ").match(/Known when this brief was last checked: ([^.]*)\./);
  expect(line).not.toBeNull();
  expect([...line![1].matchAll(/`([^`]+)`/g)].map((m) => m[1]).sort()).toEqual(ids);
});

const FINDING = (id: string) => `[[finding]]\nid = "${id}"\ntier = "suspect"\nproject = "linux"\ntitle = "a title"\n` +
  `where = "fs/x.c: f()"\nrepro = "mount images/a.img"\nreport = "A"\nnotes = ""\n`;

function handoff(files: Record<string, string>): string {
  const dir = join(mkdtempSync(join(tmpdir(), "handoff-")), "2026-01-02-a-slug");
  mkdirSync(join(dir, "images"), { recursive: true });
  for (const [name, body] of Object.entries(files)) { mkdirSync(dirname(join(dir, name)), { recursive: true }); writeFileSync(join(dir, name), body); }
  return dir;
}
const check = (dir: string) => {
  const r = Bun.spawnSync([python!, "-I", join(ROOT, "hunts/check-handoff.py"), dir]);
  return { code: r.exitCode, out: r.stdout.toString() + r.stderr.toString() };
};
// Each finding with its own directory: a reproducer, and for the first one the drafts for upstream.
const GOOD = { "intake.toml": 'format = "findings"\nproject = "linux"\n', "findings.toml": FINDING("one") + FINDING("two"), "REPORT.md": "# R\n## A. one\n",
  "one/repro.sh": "mount images/a.img\n", "one/issue.md": "written against v1\n---\n# a title\n", "one/pr.md": "---\nfixes it\n", "one/fix.patch": "diff --git a/x b/x\n",
  "two/repro.sh": "mount images/a.img\n" };
const without = (o: Record<string, string>, ...keys: string[]) => Object.fromEntries(Object.entries(o).filter(([k]) => !keys.includes(k)));

test.skipIf(!python)("a handoff the checker passes is one intake reads, with the same keys", async () => {
  const dir = handoff(GOOD);
  try {
    expect(check(dir)).toEqual({ code: 0, out: "2026-01-02-a-slug: 2 findings, 0 errors\n" });
    const run = await readRun(dir);
    const t = tally(run, await findingsOf(run), new Set());
    expect(t.problems).toEqual([]);
    expect(t.pending.map((f) => [f.key, f.where, f.project])).toEqual([["one", "fs/x.c: f()", "linux"], ["two", "fs/x.c: f()", "linux"]]);
    // What intake sees of each finding's directory, and which of it is a draft for upstream.
    expect(carried(run, "one")).toEqual(["fix.patch", "issue.md", "pr.md", "repro.sh"]);
    expect(carried(run, "one").filter(isDraft)).toEqual(["fix.patch", "issue.md", "pr.md"]);
    expect(carried(run, "gone")).toEqual([]);
  } finally { rmSync(join(dir, ".."), { recursive: true }); }
});

test.skipIf(!python)("the checker refuses what the bugs side would trip on", () => {
  const bad: [string, Record<string, string>, string][] = [
    ["an outcome written by the sender", { ...GOOD, "intake.toml": GOOD["intake.toml"] + 'closed = true\n[[item]]\nkey = "one"\ndismissed = "x"\n' }, "written by the bugs side"],
    ["two findings with one id", { ...GOOD, "findings.toml": FINDING("one") + FINDING("one") }, "id used twice"],
    ["a finding that is not a table", { ...GOOD, "findings.toml": 'finding = "one"\n' }, "array of tables"],
    ["a missing key", { ...GOOD, "findings.toml": FINDING("one").replace(/^where.*\n/m, "") }, "'where' is missing"],
    ["an unknown tier", { ...GOOD, "findings.toml": FINDING("one").replace("suspect", "confirmed") }, "tier must be one of"],
    ["no report", without(GOOD, "REPORT.md"), "REPORT.md: missing"],
    ["a finding that reproduces, sent without its files", without(GOOD, "two/repro.sh"), "no directory two/ with its reproducer"],
    ["a draft with no line between the notes and the text", { ...GOOD, "one/issue.md": "# a title\n" }, "one/issue.md: no line of ---"],
    ["a draft with nothing to post", { ...GOOD, "one/issue.md": "notes\n---\n\n" }, "one/issue.md: nothing below its line of ---"],
    ["a pull request text without its patch", without(GOOD, "one/fix.patch"), "one/pr.md: no *.patch next to it"],
    ["a checksum that does not hold", { ...GOOD, "images/a.img": "x", "images/SHA256SUMS": `${"0".repeat(64)}  a.img\n` }, "does not match its checksum"],
  ];
  for (const [what, files, message] of bad) {
    const dir = handoff(files);
    try {
      const r = check(dir);
      expect([what, r.code]).toEqual([what, 1]);
      expect(r.out).toContain(message);
    } finally { rmSync(join(dir, ".."), { recursive: true }); }
  }
  const dir = handoff(GOOD);
  try {
    symlinkSync("/etc/hostname", join(dir, "images/link"));
    expect(check(dir).out).toContain("a symbolic link");
  } finally { rmSync(join(dir, ".."), { recursive: true }); }
});
