import type { ComponentChildren } from "preact";
import { useMemo } from "preact/hooks";
import { type Place, SECONDS_PER_POINT, type TrackPart } from "../sim/types.ts";
import { Mark } from "../shared/Mark.tsx";
import type { GpsFix, Snapshot, World } from "../sim/walk.ts";
import { timeOfDay } from "./format.ts";

const WIDTH = 1000;
const HEIGHT = 620;
/** Metres from side to side of the close-up. */
const CLOSE = 160;

const at = ({ east, north }: Place): string =>
  `${east.toFixed(1)} ${(HEIGHT - north).toFixed(1)}`;
const line = (places: readonly Place[]): string =>
  places.length > 0 ? `M${places.map(at).join("L")}` : "";

export interface TrackLine {
  isEstimated: boolean;
  places: Place[];
}

/** One point further. `before` is the line that it can go on with. */
function extend(
  before: TrackLine | undefined,
  point: Place,
  isEstimated: boolean,
): TrackLine | undefined {
  // The step between GPS and an estimate belongs to the estimate.
  if (before && (before.isEstimated || !isEstimated)) before.places.push(point);
  if (before?.isEstimated === isEstimated) return undefined;
  const last = isEstimated ? before?.places.at(-1) : undefined;
  return { isEstimated, places: last ? [last, point] : [point] };
}

/**
 * The stored track as lines. A line ends where the position or the power was missing, and where
 * GPS and estimates take over from each other.
 */
export function trackLines(parts: readonly TrackPart[]): TrackLine[] {
  const lines: TrackLine[] = [];
  let expected = 0;
  let goesOn = false;
  for (const part of parts) {
    goesOn &&= part.time === expected;
    expected = part.time + part.points.length * SECONDS_PER_POINT;
    for (const point of part.points) {
      const before = goesOn ? lines.at(-1) : undefined;
      goesOn = point !== undefined;
      const added = point && extend(before, point, part.radius !== undefined);
      if (added) lines.push(added);
    }
  }
  return lines;
}

const dot = (place: Place, size: number): string =>
  `M${at({ east: place.east - size, north: place.north })}a${size} ${size} 0 1 0 ${2 * size} 0a${size} ${size} 0 1 0 ${-2 * size} 0`;
const cross = ({ east, north }: Place, size: number): string =>
  `M${at({ east: east - size, north: north - size })}l${2 * size} ${-2 * size}m0 ${2 * size}l${-2 * size} ${-2 * size}`;

const fixPath = (
  fixes: readonly GpsFix[],
  refused: boolean,
  shape: (place: Place) => string,
): string =>
  fixes
    .filter((fix) => fix.refused === refused)
    .map((fix) => shape(fix.place))
    .join("");

/** A flag on its pole. */
const flag = (place: Place): string => `M${at(place)}v-30l20 8l-20 8`;

/** What never changes: the ground, the trees, the water and the footpath. */
function Ground({ world, scale }: { world: World; scale: number }): ComponentChildren {
  return (
    <>
      <rect className="ground" width={WIDTH} height={HEIGHT} />
      {world.woods.map(({ middle, radius }) => (
        <circle
          key={middle.east}
          className="wood"
          cx={middle.east}
          cy={HEIGHT - middle.north}
          r={radius}
        />
      ))}
      <path className="water" d="M400 330q30-50 95-35t70 45-40 70-90 5-35-85z" />
      <path className="way" d={`${line(world.path)}z`} stroke-width={14 * scale} />
    </>
  );
}

/** Where the tracker thinks it is without GPS, and the circle that the walker should be in. */
function Doubt({ state, scale }: { state: Snapshot; scale: number }): ComponentChildren {
  const { here, radius } = state;
  if (!here || radius === undefined) return null;
  return (
    <>
      <circle className="doubt" cx={here.east} cy={HEIGHT - here.north} r={radius} />
      <path className="estimate" d={dot(here, 7 * scale)} />
    </>
  );
}

function Walker({ state, scale }: { state: Snapshot; scale: number }): ComponentChildren {
  const { place, direction } = state.real;
  return (
    <g
      className="walker"
      transform={`translate(${at(place)}) rotate(${direction}) scale(${scale})`}
    >
      <path d="M0 -24l9 13h-18z" />
      <circle r="9" />
    </g>
  );
}

/** Where the teammates were before. */
function Trails({ state }: { state: Snapshot }): ComponentChildren {
  const points = state.team.mates.flatMap(({ trail }) => trail);
  const dots = (wanted: boolean): string =>
    points
      .filter(({ repaired }) => repaired === wanted)
      .map(({ place }) => dot(place, wanted ? 7 : 4))
      .join("");
  return (
    <>
      <path className="trail" d={dots(false)} />
      <path className="repaired" d={dots(true)} />
    </>
  );
}

function Marks(props: { state: Snapshot; trails: boolean | undefined }): ComponentChildren {
  const { state, trails } = props;
  return (
    <>
      {trails && <Trails state={state} />}
      {state.team.mates.map(
        ({ number, name, place, sos }) =>
          place && (
            <Mark key={number} x={place.east} y={HEIGHT - place.north} name={name} sos={sos} />
          ),
      )}
    </>
  );
}

function DoubtLegend({ radius, parts }: Snapshot): ComponentChildren {
  return (
    <>
      {parts.some((part) => part.radius !== undefined) && (
        <li className="guess">Estimated track</li>
      )}
      {radius !== undefined && (
        <li className="doubt">Estimated place, and the circle around it</li>
      )}
    </>
  );
}

function Legend(props: {
  close: boolean;
  trails: boolean | undefined;
  state: Snapshot;
}): ComponentChildren {
  const { close, trails, state } = props;
  const { line: followed, mode, saved } = state;
  return (
    <ul className="legend">
      <li className="place">Real place, unknown to the tracker</li>
      <li className="fix">GPS, one dot per second</li>
      <li className="refused">GPS, refused</li>
      <li className="track">Stored track</li>
      <DoubtLegend {...state} />
      {followed.length > 0 && (
        <li className="followed">{mode === "route" ? "Route" : "Way back"}</li>
      )}
      {saved.length > 0 && <li className="flag">Saved place</li>}
      {!close && state.team.mates.length > 0 && <li className="mate">Teammate, last heard</li>}
      {trails && <li className="trail">Where teammates were</li>}
      {trails && <li className="repaired">The same, from a later message</li>}
      {close && <li className="waiting">Only in memory</li>}
    </ul>
  );
}

function MapText({ world }: { world: World }): ComponentChildren {
  return (
    <g className="map-text">
      <text x={world.woods[0]?.middle.east} y={HEIGHT - 290} text-anchor="middle">
        trees
      </text>
      <path className="scale" d="M40 575v12h100v-12" />
      <text x="150" y="589">
        100 m
      </text>
    </g>
  );
}

/** `close` follows the walker, to show the errors of GPS. `trails` shows where teammates were. */
export function WalkMap(props: {
  state: Snapshot;
  world: World;
  close?: boolean;
  trails?: boolean;
}): ComponentChildren {
  const { state, world, close = false, trails } = props;
  const { fixes, parts, waiting, real, line: followed, mode, here, saved } = state;
  const [track, guess] = useMemo(() => {
    const lines = trackLines(parts);
    return [false, true].map((wanted) =>
      lines
        .filter(({ isEstimated }) => isEstimated === wanted)
        .map(({ places }) => line(places))
        .join(""),
    );
  }, [parts]);
  const target = followed.at(-1);
  const way = useMemo(() => line(followed), [followed]);
  const shown =
    mode === "straight" ? line([here, target].filter((spot) => spot !== undefined)) : way;
  const height = (CLOSE * HEIGHT) / WIDTH;
  const view = close
    ? [real.place.east - CLOSE / 2, HEIGHT - real.place.north - height / 2, CLOSE, height]
    : [0, 0, WIDTH, HEIGHT];
  const scale = close ? CLOSE / WIDTH : 1;
  return (
    <section className="panel walk-map" aria-labelledby="map-title">
      <div className="map-head">
        <h2 id="map-title">{close ? "Close-up" : "Map"}</h2>
        <span className="muted small">
          Invented place, 4 January 2027, {timeOfDay(state.seconds)}
        </span>
      </div>
      <svg
        viewBox={view.map((n) => n.toFixed(1)).join(" ")}
        role="img"
        aria-label="Map with the footpath, the GPS positions and the stored track"
      >
        <Ground world={world} scale={close ? 0.3 : 1} />
        <path className="track" d={track} />
        <path className="guess" d={guess} />
        <path className="followed" d={shown} />
        <path className="fix" d={fixPath(fixes, false, (place) => dot(place, 4 * scale))} />
        <path
          className="refused"
          d={fixPath(fixes, true, (place) => cross(place, 7 * scale))}
        />
        {close && (
          <path
            className="waiting"
            d={waiting.flatMap((point) => (point ? [dot(point, 8 * scale)] : [])).join("")}
          />
        )}
        <path className="flag" d={saved.map(({ place }) => flag(place)).join("")} />
        {!close && <Marks state={state} trails={trails} />}
        <Doubt state={state} scale={scale} />
        <Walker state={state} scale={scale} />
        {!close && <MapText world={world} />}
      </svg>
      <Legend close={close} trails={trails} state={state} />
    </section>
  );
}
