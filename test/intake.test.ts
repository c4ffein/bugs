// bun run intake: findings of the hunts and their dispositions.
import { expect, test } from "bun:test";
import { type Finding, type Run, draftsTaken, provenance, tally } from "../src/intake";

const U1 = "8c229d24-4b71-4e69-b782-ddcf94bbf1fd";
const bugsKnown = new Set([U1]);
const f = (key: string, where = `where of ${key}`): Finding => ({ key, where, text: "", from: "test" });
const run = (items: any[], closed = false): Run => ({ dir: "", name: "t", format: "findings", closed, items });

test("a finding with no item is pending, and that is not an error", () => {
  const t = tally(run([]), [f("a"), f("b")], bugsKnown);
  expect(t.pending.map((x) => x.key)).toEqual(["a", "b"]);
  expect(t.problems).toEqual([]);
});

test("items count as mapped or dismissed; two findings may share a bug", () => {
  const t = tally(run([{ key: "a", bug: U1 }, { key: "b", bug: U1 }, { key: "c", dismissed: "a shim artifact" }]), [f("a"), f("b"), f("c"), f("d")], bugsKnown);
  expect([t.mapped, t.dismissed, t.pending.length]).toEqual([2, 1, 1]);
  expect(t.problems).toEqual([]);
});

test("what is wrong in an item is reported", () => {
  const items = [
    { key: "gone", bug: U1 },                                   // no such finding
    { key: "a", bug: "11111111-1111-4111-8111-111111111111" },  // no such bug
    { key: "b" },                                               // neither disposition
    { key: "c", bug: U1, dismissed: "x" },                      // both
    { key: "d", dismissed: " " },                               // no reason
    { key: "e", bug: U1, where: "somewhere else" },             // the finding moved under the item
    { key: "g", bug: U1 }, { key: "g", bug: U1 },               // twice
  ];
  const t = tally(run(items), ["a", "b", "c", "d", "e", "g"].map((k) => f(k)), bugsKnown);
  expect(t.problems.length).toBe(7);
  expect(t.mapped).toBe(2); // e (still counted, with its error) and g once
});

test("a closed run may not have pending findings", () => {
  expect(tally(run([], true), [f("a")], bugsKnown).problems).toEqual(["marked closed with 1 findings pending"]);
});

test("a record and its hunt name each other", () => {
  const r = run([{ key: "a", bug: U1 }]);
  const bug = (refs: string[]) => [{ uuid: U1, id: "p-x", discovery: refs.map((ref) => ({ ref })) }];
  expect(provenance([r], bug(["hunts/t#a"])).get("t")).toEqual([]);
  expect(provenance([r], bug(["some-source#a"])).get("t")).toEqual(['p-x has no [[discovery]] with ref = "hunts/t#<key>"']);
  expect(provenance([r], bug(["hunts/t#a", "hunts/t#b"])).get("t")).toEqual(['p-x was discovered by hunts/t#b, but no item "b" maps to it']);
  expect(provenance([r], bug(["hunts/t#a", "hunts/gone#a"])).get("gone")).toEqual(["p-x was discovered by hunts/gone#a: no such run"]);
});

test("a draft that came with a finding is taken in as a submission, or it is an error", () => {
  const r = run([{ key: "a", bug: U1 }, { key: "b", dismissed: "a wish" }]);
  const files = (_: Run, key: string) => (({ a: ["issue.md", "repro.c"], b: ["issue.md"] }) as Record<string, string[]>)[key] ?? [];
  const keys = new Map([["t", new Set(["a", "b"])]]);
  // a became a bug and carries a draft: some submission is from it. b was dismissed: its draft may stay where it is.
  expect(draftsTaken([r], keys, new Map(), files).get("t")).toEqual(['item "a": the handoff carries issue.md, and no submission has from = "hunts/t#a"']);
  expect(draftsTaken([r], keys, new Map([["p-x-report", "hunts/t#a"]]), files).get("t")).toEqual([]);
  // and a submission's `from` names a finding that exists
  expect(draftsTaken([r], keys, new Map([["s", "hunts/t#a"], ["s2", "hunts/t#gone"]]), files).get("t")).toEqual(["submission s2 is from hunts/t#gone: no such finding"]);
  expect(draftsTaken([r], keys, new Map([["s", "hunts/t#a"], ["s2", "hunts/nowhere#a"]]), files).get("nowhere")).toEqual(["submission s2 is from hunts/nowhere#a: no such run"]);
});

test("the runs in hunts/ read without errors", () => {
  const r = Bun.spawnSync(["bun", "src/intake.ts"], { cwd: `${import.meta.dir}/..` });
  expect(r.stdout.toString()).toMatch(/intake: \d+ runs, \d+ findings, \d+ pending, 0 errors/);
});
