import type { ComponentChildren } from "preact";
import { needsHelp, type SosState } from "./teammate.ts";

const textAt = {
  above: { x: 0, y: -24, "text-anchor": "middle" },
  below: { x: 0, y: 48, "text-anchor": "middle" },
  right: { x: 24, y: 12, "text-anchor": "start" },
  left: { x: -24, y: 12, "text-anchor": "end" },
} as const;

/** Where a teammate was last heard. A square, because the wearer of the tracker is round. */
export function Mark(props: {
  x: number;
  y: number;
  name: string;
  sos: SosState;
  /** Where the name goes. */
  side?: keyof typeof textAt | undefined;
}): ComponentChildren {
  const { x, y, name, sos, side = "above" } = props;
  const calls = needsHelp({ sos });
  return (
    <g className={calls ? "mate calls" : "mate"} transform={`translate(${x} ${y})`}>
      {calls && <circle r="26" />}
      <path d="M-8 -8h16v16h-16z" />
      <text {...textAt[side]}>{name}</text>
    </g>
  );
}
