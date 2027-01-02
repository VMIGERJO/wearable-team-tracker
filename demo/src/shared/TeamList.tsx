import type { ComponentChildren } from "preact";
import { ago, walking, wind } from "./format.ts";
import type { Teammate } from "./teammate.ts";

const calls: Record<Teammate["sos"], string> = {
  none: "",
  calling: "Calls for help",
  confirmed: "Needs help, and someone knows",
  ended: "",
};

function Row({ mate }: { mate: Teammate }): ComponentChildren {
  const { name, wasHeard, age, radius, distance, direction, sos } = mate;
  const hasPlace = mate.hasPlace && distance !== undefined;
  return (
    <tr className={calls[sos] && "calls"}>
      <th scope="row">
        {name}
        {calls[sos] && <strong>{calls[sos]}</strong>}
      </th>
      <td>{hasPlace ? walking(distance) : "unknown"}</td>
      <td>
        {hasPlace && (
          <>
            <svg viewBox="-12 -12 24 24" aria-hidden="true">
              <path d="M0 -10L7 8L0 4L-7 8z" transform={`rotate(${direction.toFixed(0)})`} />
            </svg>
            {wind(direction)}
          </>
        )}
      </td>
      <td>
        {mate.hasPlace ? ago(age) : wasHeard ? "no position yet" : "not heard yet"}
        {mate.hasPlace && radius !== undefined && `, estimated within ${walking(radius)}`}
      </td>
    </tr>
  );
}

/** What the tracker knows about the others. Up is north, as on the map. */
export function TeamList({ mates }: { mates: readonly Teammate[] }): ComponentChildren {
  return (
    <table className="team">
      <thead>
        <tr>
          <th scope="col">Name</th>
          <th scope="col">Distance</th>
          <th scope="col">Direction</th>
          <th scope="col">Was there</th>
        </tr>
      </thead>
      <tbody>
        {mates.map((mate) => (
          <Row key={mate.number} mate={mate} />
        ))}
      </tbody>
    </table>
  );
}
