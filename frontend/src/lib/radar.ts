// Geometry for the skill radar. Pure functions, so they are easy to test.
export function point(index: number, count: number, radius: number, centre: number): [number, number] {
  const angle = (Math.PI * 2 * index) / count - Math.PI / 2; // start at 12 o'clock
  return [centre + Math.cos(angle) * radius, centre + Math.sin(angle) * radius];
}

export function radarPath(values: number[], maxRadius: number, centre: number): string {
  const corners = values.map((value, i) => {
    const clamped = Math.min(100, Math.max(0, value));
    const [x, y] = point(i, values.length, (clamped / 100) * maxRadius, centre);
    return `${x.toFixed(2)} ${y.toFixed(2)}`;
  });
  return `M ${corners.join(' L ')} Z`;
}
