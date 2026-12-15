export interface DayValue {
  /** YYYY-MM-DD */
  day: string;
  value: number;
}

export interface ChartStyle {
  title: string;
  accent: string;
  dark: boolean;
}

const WIDTH = 720;
const HEIGHT = 200;
const PLOT = { left: 40, right: 672, top: 40, bottom: 168 };
const FONT = "-apple-system, 'Segoe UI', Helvetica, Arial, sans-serif";
const LIGHT = { page: "ffffff", ink: "1f2328", quiet: "59636e", grid: "d1d9e0" };
const DARK = { page: "0d1117", ink: "f0f6fc", quiet: "9198a1", grid: "3d444d" };
const READABLE_CONTRAST = 4.5;

function channels(hex: string): number[] {
  return [0, 2, 4].map((index) => parseInt(hex.slice(index, index + 2), 16));
}

function luminance(hex: string): number {
  const [red, green, blue] = channels(hex).map((channel) => {
    const part = channel / 255;
    return part <= 0.04045 ? part / 12.92 : ((part + 0.055) / 1.055) ** 2.4;
  });
  return 0.2126 * red + 0.7152 * green + 0.0722 * blue;
}

/** The WCAG contrast ratio of two colours. */
export function contrast(left: string, right: string): number {
  const [light, dark] = [luminance(left), luminance(right)].sort((a, b) => b - a);
  return (light + 0.05) / (dark + 0.05);
}

/** The accent, mixed with white or black only as far as it needs to be read on the page. */
export function readableOn(accent: string, page: string): string {
  const target = luminance(page) < 0.5 ? 255 : 0;
  for (let share = 0; share < 1; share += 0.05) {
    const mixed = channels(accent)
      .map((channel) => Math.round(channel + (target - channel) * share).toString(16).padStart(2, "0")).join("");
    if (contrast(mixed, page) >= READABLE_CONTRAST) return mixed;
  }
  return target === 255 ? "ffffff" : "000000";
}

export function dailyMeans(readings: unknown[]): DayValue[] {
  const days = new Map<string, number[]>();
  for (const reading of readings) {
    const [time, value] = Array.isArray(reading) ? reading : [];
    if (typeof time !== "number" || typeof value !== "number") throw new Error("a reading is not [time, value]");
    const day = new Date(time).toISOString().slice(0, 10);
    days.set(day, [...(days.get(day) ?? []), value]);
  }
  return [...days].sort(([left], [right]) => (left < right ? -1 : 1))
    .map(([day, values]) => ({ day, value: Math.round(values.reduce((sum, value) => sum + value, 0) / values.length) }));
}

function topOfScale(highest: number): number {
  const step = [10, 20, 50, 100, 200, 500, 1000, 2000, 5000].find((size) => highest <= size * 3) ?? highest;
  return Math.max(step, Math.ceil(highest / step) * step);
}

export function drawChart(points: DayValue[], { title, accent, dark }: ChartStyle): string {
  const colours = dark ? DARK : LIGHT;
  const line = readableOn(accent, colours.page);
  const top = topOfScale(Math.max(...points.map((point) => point.value)));
  const x = (index: number) => Math.round(PLOT.left + (PLOT.right - PLOT.left) * (index / Math.max(1, points.length - 1)));
  const y = (value: number) => Math.round(PLOT.bottom - (PLOT.bottom - PLOT.top) * (value / top));
  const label = (text: string | number, left: number, baseline: number, anchor: string, fill = colours.quiet, size = 12) =>
    `<text x="${left}" y="${baseline}" text-anchor="${anchor}" fill="#${fill}" font-size="${size}">${text}</text>`;

  const path = points.map((point, index) => `${index === 0 ? "M" : "L"}${x(index)} ${y(point.value)}`).join("");
  const last = points.length - 1;
  const { day, value } = points[last];
  const months = points.flatMap((point, index) => (point.day.endsWith("-01")
    ? [label(new Date(point.day).toLocaleString("en-US", { month: "short", timeZone: "UTC" }), x(index), 188, "middle")] : []));
  const grid = [0, top / 2, top].flatMap((level) => [
    `<line x1="${PLOT.left}" x2="${PLOT.right}" y1="${y(level)}" y2="${y(level)}" stroke="#${colours.grid}"/>`,
    label(level, PLOT.left - 8, y(level) + 4, "end"),
  ]);

  return [
    `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 ${WIDTH} ${HEIGHT}" role="img" font-family="${FONT}">`,
    `<title>${title}: ${value} on ${day}</title>`,
    label(title, 0, 16, "start", colours.ink, 14),
    ...grid,
    `<path d="${path}L${x(last)} ${PLOT.bottom}L${PLOT.left} ${PLOT.bottom}Z" fill="#${line}" fill-opacity="0.14"/>`,
    `<path d="${path}" fill="none" stroke="#${line}" stroke-width="2" stroke-linejoin="round" stroke-linecap="round"/>`,
    `<circle cx="${x(last)}" cy="${y(value)}" r="4" fill="#${line}" stroke="#${colours.page}" stroke-width="2"/>`,
    label(value, x(last) + 10, y(value) + 5, "start", colours.ink, 14),
    ...months,
    "</svg>",
  ].join("\n") + "\n";
}
