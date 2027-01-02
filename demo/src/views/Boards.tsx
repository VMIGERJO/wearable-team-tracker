import type { ComponentChildren } from "preact";
import { boards, partRows } from "./boards.ts";

const yesNo = (has: boolean | undefined): string => (has ? "Yes" : "No");

function Row({ title, cells }: { title: string; cells: readonly string[] }): ComponentChildren {
  return (
    <tr>
      <th scope="row">{title}</th>
      {boards.map(({ folder }, i) => (
        <td key={folder}>{cells[i]}</td>
      ))}
    </tr>
  );
}

export function Boards(): ComponentChildren {
  return (
    <section className="panel stack" aria-labelledby="boards-title">
      <h2 id="boards-title">One program, several boards</h2>
      <p>
        The code never calls a chip directly. It asks for a position, an acceleration or a place
        to store something, and each board has a folder that answers. This page is one more
        board, with simulated parts. A board also lists what is on it, and its functions follow
        from that list.
      </p>
      <table>
        <thead>
          <tr>
            <th scope="col">Part</th>
            {boards.map(({ folder, name }) => (
              <th key={folder} scope="col">
                {name}
              </th>
            ))}
          </tr>
        </thead>
        <tbody>
          {partRows.map((part, i) => (
            <Row key={part} title={part} cells={boards.map(({ parts }) => yesNo(parts[i]))} />
          ))}
          <Row title="Records a track" cells={boards.map(({ records }) => records)} />
          <Row title="Shows the way" cells={boards.map(({ guides }) => guides)} />
          <Row title="Without GPS" cells={boards.map(({ withoutGps }) => withoutGps)} />
          <Row
            title="Tells walking from running"
            cells={boards.map(({ activity }) => activity)}
          />
        </tbody>
      </table>
      <p className="muted small">
        The same tests run on a laptop for each of these lists. The programs for the T-Beam
        Supreme and the T-Echo Lite are built at every change, and the one for the T-Beam
        Supreme also runs in an emulator of its processor. Neither has run on a real board.
      </p>
    </section>
  );
}
