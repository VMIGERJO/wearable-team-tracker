import type { ComponentChildren } from "preact";
import { needsHelp, type SosState } from "./teammate.ts";

/** Where a teammate was last heard. A square, because the wearer of the tracker is round. */
export function Mark(props: {
  x: number;
  y: number;
  name: string;
  sos: SosState;
}): ComponentChildren {
  const { x, y, name, sos } = props;
  const calls = needsHelp({ sos });
  return (
    <g className={calls ? "mate calls" : "mate"} transform={`translate(${x} ${y})`}>
      {calls && <circle r="26" />}
      <path d="M-8 -8h16v16h-16z" />
      <text y="-20" text-anchor="middle">
        {name}
      </text>
    </g>
  );
}
