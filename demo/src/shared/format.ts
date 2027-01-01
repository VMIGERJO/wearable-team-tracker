/** A distance as someone would say it: "35 m", "640 m" or "1.2 km". */
export function walking(n: number): string {
  if (n >= 995) return `${(n / 1000).toFixed(1)} km`;
  const step = n < 100 ? 5 : 10;
  return `${Math.round(n / step) * step} m`;
}

/** The nearest of the eight winds, such as "NE". */
export const wind = (degrees: number): string =>
  ["N", "NE", "E", "SE", "S", "SW", "W", "NW"][Math.round(degrees / 45) % 8] ?? "N";

/** "20 s ago", "5 min ago" or "3 h ago". */
export function ago(seconds: number): string {
  if (seconds < 100) return `${seconds} s ago`;
  const minutes = Math.round(seconds / 60);
  return minutes < 100 ? `${minutes} min ago` : `${Math.round(minutes / 60)} h ago`;
}
