import { afterEach, describe, expect, it, vi } from "vitest";

import { downloadReaders, serversReader } from "./sources.ts";

const repository = { owner: "Slimefun5", name: "Slimefun5" };

afterEach(() => vi.unstubAllGlobals());

function answer(body: unknown): void {
  vi.stubGlobal("fetch", async () => new Response(JSON.stringify(body), { status: 200 }));
}

function readerFor(entry: string) {
  return downloadReaders([entry], repository)[0];
}

describe("sources", () => {
  it("reads each listing", async () => {
    answer({ downloads: 1017 });
    expect(await readerFor("modrinth:slimefun-remastered").read()).toBe(1017);
    expect(await readerFor("spigot:134248").read()).toBe(1017);
    answer({ namespace: { owner: "Slimefun" }, stats: { downloads: 719 } });
    expect(await readerFor("hangar:Slimefun/Slimefun").read()).toBe(719);
  });

  it("treats a wrongly shaped answer as a failure", async () => {
    answer({ downloads: "many" });
    await expect(readerFor("modrinth:x").read()).rejects.toThrow("modrinth:x");
  });

  it("refuses a hangar project of another owner", async () => {
    answer({ namespace: { owner: "someone" }, stats: { downloads: 5 } });
    await expect(readerFor("hangar:Slimefun/Slimefun").read()).rejects.toThrow("someone");
  });

  it("refuses a source it does not know", () => {
    expect(() => downloadReaders(["curseforge:1"], repository)).toThrow("curseforge:1");
  });

  it("averages the servers of the last day", async () => {
    answer([[1, 190], [2, 200], [3, 211]]);
    expect(await serversReader("31272").read()).toBe(200);
  });

  it("refuses an empty server chart", async () => {
    answer([]);
    await expect(serversReader("31272").read()).rejects.toThrow("bstats:31272");
  });
});
