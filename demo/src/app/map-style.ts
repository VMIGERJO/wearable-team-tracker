import type {
  ExpressionSpecification,
  LayerSpecification,
  StyleSpecification,
} from "maplibre-gl";

/*
 * Quiet, so the team stands out. It follows the Protomaps v4 schema
 * (https://docs.protomaps.com/basemaps/layers), and comes from the map of the routes app.
 */
const LIGHT = {
  land: "#f3f1e7",
  forest: "#b4d3a2",
  green: "#d5e6c1",
  built: "#dfe0e3",
  water: "#a7cde0",
  building: "#c3c5ca",
  rail: "#85888f",
  road: "#ffffff",
  roadEdge: "#a9adb4",
  roadText: "#4a4f57",
  text: "#26292e",
  /** Around text, so it stands out from what is below. */
  halo: "#ffffff",
};
type Colors = typeof LIGHT;
const DARK: Colors = {
  land: "#171c1b",
  forest: "#1f3a26",
  green: "#22301f",
  built: "#272c30",
  water: "#1b3e52",
  building: "#3a4146",
  rail: "#7b8388",
  road: "#59626a",
  roadEdge: "#6d777d",
  roadText: "#c3cbcc",
  text: "#e6ecea",
  halo: "#0b0f10",
};

const FOREST = ["forest", "wood"];
const GREEN = [
  "park",
  "nature_reserve",
  "protected_area",
  "national_park",
  "grass",
  "grassland",
  "meadow",
  "scrub",
  "wetland",
  "garden",
  "golf_course",
  "recreation_ground",
  "village_green",
  "orchard",
  "allotments",
];
const BUILT = [
  "residential",
  "industrial",
  "commercial",
  "retail",
  "railway",
  "school",
  "university",
  "college",
  "hospital",
  "pedestrian",
  "farmyard",
];
/** A ditch around a field comes as a filled shape, field included. So these are always lines. */
const NARROW_WATER = ["drain", "ditch", "stream", "canal"];
const ROADS = ["highway", "major_road", "minor_road"];

const kindIn = (kinds: string[]): ExpressionSpecification => [
  "in",
  ["get", "kind"],
  ["literal", kinds],
];
// The types want a tuple with every stop written out.
const width = (...stops: number[]): ExpressionSpecification =>
  [
    "interpolate",
    ["exponential", 1.6],
    ["zoom"],
    ...stops,
  ] as unknown as ExpressionSpecification;
const roadWidth = (extra: number): ExpressionSpecification =>
  width(10, 0.5 + extra, 14, 2 + extra, 16, 7 + extra, 18, 18 + extra);
const from = (layer: string): { source: string; "source-layer": string } => ({
  source: "base",
  "source-layer": layer,
});
const round = { "line-cap": "round", "line-join": "round" } as const;
// No glyphs are set, so MapLibre draws text with the device's own fonts.
const FONT = ["system-ui"];

const areaLayers = (color: Colors): LayerSpecification[] => [
  { id: "land", type: "background", paint: { "background-color": color.land } },
  {
    id: "built",
    ...from("landuse"),
    type: "fill",
    filter: kindIn(BUILT),
    paint: { "fill-color": color.built },
  },
  {
    id: "green",
    ...from("landuse"),
    type: "fill",
    filter: kindIn(GREEN),
    paint: { "fill-color": color.green },
  },
  {
    id: "forest",
    ...from("landuse"),
    type: "fill",
    filter: kindIn(FOREST),
    paint: { "fill-color": color.forest },
  },
  {
    id: "water",
    ...from("water"),
    type: "fill",
    filter: ["all", ["==", ["geometry-type"], "Polygon"], ["!", kindIn(NARROW_WATER)]],
    paint: { "fill-color": color.water },
  },
  {
    id: "streams",
    ...from("water"),
    type: "line",
    filter: ["any", ["==", ["geometry-type"], "LineString"], kindIn(NARROW_WATER)],
    paint: { "line-color": color.water, "line-width": width(11, 0.5, 16, 3) },
  },
  {
    id: "buildings",
    ...from("buildings"),
    type: "fill",
    minzoom: 13,
    filter: ["!=", ["get", "kind"], "address"],
    paint: { "fill-color": color.building },
  },
];

const roadLayers = (color: Colors): LayerSpecification[] => [
  {
    id: "railways",
    ...from("roads"),
    type: "line",
    filter: kindIn(["rail"]),
    paint: { "line-color": color.rail, "line-width": 1, "line-dasharray": [4, 3] },
  },
  {
    id: "small-ways",
    ...from("roads"),
    type: "line",
    minzoom: 13,
    filter: kindIn(["path", "other"]),
    paint: { "line-color": color.roadEdge, "line-width": width(13, 0.6, 17, 2.5) },
  },
  {
    id: "road-edges",
    ...from("roads"),
    type: "line",
    layout: round,
    filter: kindIn(ROADS),
    paint: { "line-color": color.roadEdge, "line-width": roadWidth(1.5) },
  },
  {
    id: "roads",
    ...from("roads"),
    type: "line",
    layout: round,
    filter: kindIn(ROADS),
    paint: { "line-color": color.road, "line-width": roadWidth(0) },
  },
];

const nameLayers = (color: Colors): LayerSpecification[] => [
  {
    id: "road-names",
    ...from("roads"),
    type: "symbol",
    minzoom: 14,
    filter: kindIn(ROADS),
    layout: {
      "symbol-placement": "line",
      "text-field": ["get", "name"],
      "text-font": FONT,
      "text-size": 12,
    },
    paint: {
      "text-color": color.roadText,
      "text-halo-color": color.halo,
      "text-halo-width": 1.5,
    },
  },
  {
    id: "place-names",
    ...from("places"),
    type: "symbol",
    filter: kindIn(["locality", "neighbourhood"]),
    layout: {
      "text-field": ["get", "name"],
      "text-font": FONT,
      "text-size": width(9, 11, 15, 16),
      "text-padding": 6,
    },
    paint: { "text-color": color.text, "text-halo-color": color.halo, "text-halo-width": 2 },
  },
];

/** The tiles come through the protocol that team-map.ts registers. */
export function mapStyle(dark: boolean): StyleSpecification {
  const color = dark ? DARK : LIGHT;
  return {
    version: 8,
    sources: {
      base: {
        type: "vector",
        tiles: ["map://{z}/{x}/{y}"],
        maxzoom: 15,
        attribution: "© OpenStreetMap contributors, Protomaps",
      },
    },
    layers: [areaLayers, roadLayers, nameLayers].flatMap((make) => make(color)),
  };
}
