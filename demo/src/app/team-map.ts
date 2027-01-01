import {
  addProtocol,
  LngLatBounds,
  Map as MapLibre,
  Marker,
  NavigationControl,
  ScaleControl,
  setWorkerUrl,
} from "maplibre-gl";
import workerUrl from "maplibre-gl/dist/maplibre-gl-worker.mjs?worker&url";
import "maplibre-gl/dist/maplibre-gl.css";
import { PMTiles, type RangeResponse, type Source } from "pmtiles";
import type { MapInfo } from "../worker/map.ts";
import { mapStyle } from "./map-style.ts";
import type { Member, Spot } from "./messages.ts";

/** One version of the map of East Flanders, read in parts. */
class ServerFile implements Source {
  constructor(private readonly version: number) {}
  getKey(): string {
    return String(this.version);
  }
  async getBytes(offset: number, length: number, signal?: AbortSignal): Promise<RangeResponse> {
    // Chrome lets requests for one address wait for each other, so each part has its own.
    const reply = await fetch(`/map/${this.version}?from=${offset}`, {
      headers: { Range: `bytes=${offset}-${offset + length - 1}` },
      ...(signal && { signal }),
    });
    if (reply.status !== 206) throw new Error("The map can't be reached.");
    return { data: await reply.arrayBuffer() };
  }
}

let file: Promise<PMTiles> | undefined;
async function findFile(): Promise<PMTiles> {
  const reply = await fetch("/map/info");
  if (!reply.ok) throw new Error("The map can't be reached.");
  const { version } = (await reply.json()) as MapInfo;
  return new PMTiles(new ServerFile(version));
}

setWorkerUrl(workerUrl);
addProtocol("map", async ({ url }, { signal }) => {
  const [z = 0, x = 0, y = 0] = url.slice("map://".length).split("/").map(Number);
  file ??= findFile().catch((error: unknown) => {
    file = undefined;
    throw error;
  });
  const tile = await (await file).getZxy(z, x, y, signal);
  // Nothing outside the province. An empty tile is not an error.
  return { data: tile?.data ?? new ArrayBuffer(0) };
});

const system = matchMedia("(prefers-color-scheme: dark)");
/** The switch of the UI kit sets data-theme. Without it, the colours follow the system. */
const isDark = (): boolean => {
  const { theme } = document.documentElement.dataset;
  return theme ? theme === "dark" : system.matches;
};

/** Owns the MapLibre map. The marks are elements that someone else draws. */
export class TeamMapView {
  readonly #map: MapLibre;
  readonly #marks = new Map<number, Marker>();
  readonly #watcher: MutationObserver;
  #isFitted = false;
  #isDark = isDark();

  constructor(container: HTMLElement) {
    this.#map = new MapLibre({
      container,
      style: mapStyle(this.#isDark),
      maxZoom: 18,
      dragRotate: false,
      attributionControl: { compact: true },
    });
    container.classList.toggle("dark", this.#isDark);
    this.#map.touchZoomRotate.disableRotation();
    this.#map.addControl(new NavigationControl({ showCompass: false }), "top-right");
    this.#map.addControl(new ScaleControl(), "bottom-left");
    // Without the background the marks and the scale still work.
    this.#map.on("error", ({ error }) => console.warn("Map", error.message));
    this.#watcher = new MutationObserver(this.#paint);
    this.#watcher.observe(document.documentElement, { attributeFilter: ["data-theme"] });
    system.addEventListener("change", this.#paint);
  }

  readonly #paint = (): void => {
    if (this.#isDark === isDark()) return;
    this.#isDark = isDark();
    this.#map.getContainer().classList.toggle("dark", this.#isDark);
    this.#map.setStyle(mapStyle(this.#isDark));
  };

  destroy(): void {
    this.#watcher.disconnect();
    system.removeEventListener("change", this.#paint);
    this.#map.remove();
  }

  /** Puts each mark at the last position. The first time the map moves to show them all. */
  show(
    members: readonly Member[],
    elementOf: (number: number) => HTMLElement | undefined,
  ): void {
    for (const [number, mark] of this.#marks) {
      if (members.some((member) => member.number === number && member.spot)) continue;
      mark.remove();
      this.#marks.delete(number);
    }
    for (const { number, spot } of members) {
      const element = elementOf(number);
      if (spot && element) this.#place(number, spot, element);
    }
    if (!this.#isFitted) this.showAll(members, 0);
  }

  #place(number: number, { latitude, longitude }: Spot, element: HTMLElement): void {
    let mark = this.#marks.get(number);
    if (!mark) {
      mark = new Marker({ element });
      this.#marks.set(number, mark);
      mark.setLngLat([longitude, latitude]).addTo(this.#map);
    } else mark.setLngLat([longitude, latitude]);
  }

  showAll(members: readonly Member[], duration = 400): void {
    const bounds = new LngLatBounds();
    for (const { spot } of members) if (spot) bounds.extend([spot.longitude, spot.latitude]);
    if (bounds.isEmpty()) return;
    this.#isFitted = true;
    // It may have been hidden until now.
    this.#map.resize();
    this.#map.fitBounds(bounds, { padding: 60, maxZoom: 16, duration });
  }
}
