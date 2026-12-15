import { describe, expect, it } from "vitest";

import { contrast, dailyMeans, drawChart, readableOn } from "./chart.ts";

const DAY = 86_400_000;
const start = Date.parse("2026-09-17T00:00:00Z");

describe("chart", () => {
  it("averages the readings of each day", () => {
    expect(dailyMeans([[start, 100], [start + DAY / 2, 200], [start + DAY, 50]])).toEqual([
      { day: "2026-09-17", value: 150 }, { day: "2026-09-18", value: 50 },
    ]);
  });

  it("refuses readings of another shape", () => {
    expect(() => dailyMeans([["x", "y"]])).toThrow("reading");
  });

  it("lightens an accent until it reads on a dark page", () => {
    expect(contrast("3f7d20", "0d1117")).toBeLessThan(4.5);
    expect(contrast(readableOn("3f7d20", "0d1117"), "0d1117")).toBeGreaterThanOrEqual(4.5);
    expect(readableOn("3f7d20", "ffffff")).toBe("3f7d20");
  });

  const points = dailyMeans(Array.from({ length: 90 }, (_, index) => [start + index * DAY, 100 + index]));

  it("draws one line from zero with its latest value and months", () => {
    const svg = drawChart(points, { title: "Servers online, last 90 days", accent: "3f7d20", dark: false });
    expect(svg).toContain("<title>Servers online, last 90 days: 189 on 2026-12-15</title>");
    expect(svg).toContain(">189<");
    expect(svg).toContain(">Oct<");
    expect(svg).toContain(">0<");
    expect(svg).not.toMatch(/NaN|undefined|Infinity/);
  });

  it("draws a flat and a single day series without dividing by zero", () => {
    expect(drawChart([{ day: "2026-12-15", value: 0 }], { title: "t", accent: "3f7d20", dark: true }))
      .not.toMatch(/NaN|Infinity/);
  });
});
