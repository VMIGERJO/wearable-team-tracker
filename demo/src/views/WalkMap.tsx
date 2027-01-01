import type { ComponentChildren } from "preact";
import { useMemo } from "preact/hooks";
import { type Place, SECONDS_PER_POINT, type TrackPart } from "../sim/types.ts";
import { needsHelp } from "../shared/teammate.ts";
import type { Mate } from "../sim/team.ts";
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

/** The stored track as lines. A line ends where the position or the power was missing. */
export function trackLines(parts: readonly TrackPart[]): Place[][] {
  const lines: Place[][] = [];
  let expected = 0;
  let goesOn = false;
  for (const part of parts) {
    goesOn &&= part.time === expected;
    expected = part.time + part.points.length * SECONDS_PER_POINT;
    for (const point of part.points) {
      if (point && goesOn) lines.at(-1)?.push(point);
      else if (point) lines.push([point]);
      goesOn = point !== undefined;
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

/** Where the others were last heard. A square, because the walker is round. */
function Mates({ mates }: { mates: readonly Mate[] }): ComponentChildren {
  return (
    <>
      {mates.map(({ number, name, place, sos }) =>
        place ? (
          <g
            key={number}
            className={needsHelp({ sos }) ? "mate calls" : "mate"}
            transform={`translate(${at(place)})`}
          >
            {needsHelp({ sos }) && <circle r="26" />}
            <path d="M-8 -8h16v16h-16z" />
            <text y="-20" text-anchor="middle">
              {name}
            </text>
          </g>
        ) : null,
      )}
    </>
  );
}

function Legend({ close, state }: { close: boolean; state: Snapshot }): ComponentChildren {
  const { line: followed, mode, saved } = state;
  return (
    <ul className="legend">
      <li className="place">Real place, unknown to the tracker</li>
      <li className="fix">GPS, one dot per second</li>
      <li className="refused">GPS, refused</li>
      <li className="track">Stored track</li>
      {followed.length > 0 && (
        <li className="followed">{mode === "route" ? "Route" : "Way back"}</li>
      )}
      {saved.length > 0 && <li className="flag">Saved place</li>}
      {!close && state.team.mates.length > 0 && <li className="mate">Teammate, last heard</li>}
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

/** `close` follows the walker, to show the errors of GPS. */
export function WalkMap(props: {
  state: Snapshot;
  world: World;
  close?: boolean;
}): ComponentChildren {
  const { state, world, close = false } = props;
  const { fixes, parts, waiting, real, line: followed, mode, here, saved } = state;
  const track = useMemo(() => trackLines(parts).map(line).join(""), [parts]);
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
        <Mates mates={close ? [] : state.team.mates} />
        <Walker state={state} scale={scale} />
        {!close && <MapText world={world} />}
      </svg>
      <Legend close={close} state={state} />
    </section>
  );
}
