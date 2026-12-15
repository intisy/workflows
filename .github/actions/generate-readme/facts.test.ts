import { mkdtempSync, readFileSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { describe, expect, it } from "vitest";

import { current, isAging, readStore, refresh, refreshAll, totalDownloads, writeStore } from "./facts.ts";
import type { Reader } from "./facts.ts";

const today = "2026-12-15";
const down = () => Promise.reject(new Error("503"));

describe("facts", () => {
  it("stores a fresh value with its date", async () => {
    expect(await refresh({}, "a", async () => 9, today)).toEqual({ a: { value: 9, measured: today } });
  });

  it("keeps the last value and its date when a read fails", async () => {
    const store = { a: { value: 7, measured: "2026-12-10" } };
    expect(await refresh(store, "a", down, today)).toEqual(store);
  });

  it("drops a value after fourteen days", () => {
    const store = { a: { value: 7, measured: "2026-12-01" } };
    expect(current(store, "a", "2026-12-15")).toBe(7);
    expect(current(store, "a", "2026-12-16")).toBeNull();
  });

  it("calls a store aging from seven days on", () => {
    const store = { a: { value: 7, measured: "2026-12-08" } };
    expect(isAging(store, "2026-12-14")).toBe(false);
    expect(isAging(store, "2026-12-15")).toBe(true);
    expect(isAging({}, today)).toBe(false);
  });

  it("keeps a dead source's last value in the total", async () => {
    const readers: Reader[] = [
      { key: "downloads:github", read: async () => 4958 },
      { key: "downloads:spigot:134248", read: down },
    ];
    const store = { "downloads:spigot:134248": { value: 2192, measured: "2026-12-12" } };
    expect(totalDownloads(await refreshAll(store, readers, today), readers, today)).toBe(7150);
  });

  it("has no total without a single current value", () => {
    expect(totalDownloads({}, [{ key: "downloads:github", read: down }], today)).toBeNull();
  });

  it("writes keys in a stable order and reads them back", () => {
    const directory = mkdtempSync(join(tmpdir(), "facts-"));
    const path = join(directory, "deep", "facts.json");
    const store = { b: { value: 2, measured: today }, a: { value: 1, measured: today } };
    writeStore(store, path);
    expect(readFileSync(path, "utf8").indexOf('"a"')).toBeLessThan(readFileSync(path, "utf8").indexOf('"b"'));
    expect(readStore(path)).toEqual(store);
    rmSync(directory, { recursive: true, force: true });
  });

  it("reads a missing store as empty", () => {
    expect(readStore("does/not/exist.json")).toEqual({});
  });
});
