// `bun run trees`: what it would build, and when it takes a tree for built.
import { expect, test } from "bun:test";
import { existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { ROOT } from "../src/lib";
import { COMMITS, TREES, makefileInc, stateOf } from "../src/trees";
import { FLAVOURS } from "../src/witness";

test("every tree names a pinned commit, a flavour the runner knows and its targets", () => {
  for (const [name, t] of Object.entries(TREES)) {
    expect(COMMITS[t.tag], name).toMatch(/^[0-9a-f]{40}$/);
    expect(FLAVOURS, name).toContain(t.flavour);
    expect(t.targets[0], name).toBe("scotch");
    if (t.patches) expect(existsSync(t.patches), `${name}: ${t.patches}`).toBe(true);
  }
});

test("the flavours differ by the sanitizer and the integer size only", () => {
  const plain = makefileInc("plain");
  expect(plain).not.toContain("-fsanitize");
  expect(plain).toContain("-DINTSIZE32");
  expect(makefileInc("asan").replaceAll(" -fsanitize=address,undefined", " ")).toBe(plain);
  expect(makefileInc("tsan").replaceAll(" -fsanitize=thread", " ")).toBe(plain);
  expect(makefileInc("asan64")).toBe(makefileInc("asan").replace("-DINTSIZE32", "-DINTSIZE64"));
  expect(() => makefileInc("ubsan")).toThrow();
});

test("a build that failed or was interrupted is not a built tree", () => {
  const dir = mkdtempSync(join(tmpdir(), "bugs-trees-"));
  try {
    const tree = (name: string, status?: string, lib = false) => {
      const t = join(dir, name);
      mkdirSync(join(t, "lib"), { recursive: true });
      if (status !== undefined) writeFileSync(join(t, "build.status"), status);
      if (lib) writeFileSync(join(t, "lib/libscotch.so"), "");
      return t;
    };
    expect(stateOf(join(dir, "nothing"))).toBe("missing");
    expect(stateOf(tree("interrupted", "old/v7.0.10-plain building\n", true))).toBe("not built");
    expect(stateOf(tree("failed", "infra18/tsan rc=2 41 s\n", true))).toBe("not built");
    expect(stateOf(tree("built", "infra18/tsan rc=0 93 s\n", true))).toBe("built");
    expect(stateOf(tree("built-earlier", "asan rc=0\n", true))).toBe("built");      // the status the first trees have
    expect(stateOf(tree("by-hand", undefined, true))).toBe("built");                // no status: the library is the evidence
    expect(stateOf(tree("empty"))).toBe("not built");
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
});

// The trees of the 2026-12-07 run, where hunts/.cache/ still has them (it is not committed).
const RUN: [string, string][] = [
  ["infra18/asan", "asan"], ["infra18/asan64", "asan64"], ["infra18/plain", "plain"], ["infra18/tsan", "tsan"],
  ["infra18/patched", "asan"], ["infra17/asan", "asan"], ["infra16/asan", "asan"], ["infra16/plain", "plain"],
];
const there = RUN.filter(([d]) => existsSync(join(ROOT, "hunts/.cache", d, "src/Makefile.inc")));
test.skipIf(!there.length)("Makefile.inc is the one the trees of the run were built with", () => {
  for (const [d, flavour] of there) {
    expect(TREES[d].flavour, d).toBe(flavour);
    expect(readFileSync(join(ROOT, "hunts/.cache", d, "src/Makefile.inc"), "utf8"), d).toBe(makefileInc(flavour));
  }
});
