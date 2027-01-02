import type { ComponentChildren } from "preact";
import { needsHelp, type SosState } from "./teammate.ts";

/** Where a teammate was last heard. A square, because the wearer of the tracker is round. */
export function Mark(props: {
  x: number;
  y: number;
  name: string;
  sos: SosState;
  /** For a second name in the same spot. */
  nameBelow?: boolean;
}): ComponentChildren {
  const { x, y, name, sos, nameBelow = false } = props;
  const calls = needsHelp({ sos });
  return (
    <g className={calls ? "mate calls" : "mate"} transform={`translate(${x} ${y})`}>
      {calls && <circle r="26" />}
      <path d="M-8 -8h16v16h-16z" />
      <text y={nameBelow ? 48 : -24} text-anchor="middle">
        {name}
      </text>
    </g>
  );
}
