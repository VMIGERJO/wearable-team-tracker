import type { ComponentChildren } from "preact";
import type { Snapshot } from "../sim/walk.ts";

/** What crossed the cable. */
export function Exchange({ state }: { state: Snapshot }): ComponentChildren {
  const { connected, routeBytes, walks } = state.usb;
  return (
    <section className="panel stack" aria-labelledby="exchange-title">
      <h2 id="exchange-title">Over the USB cable</h2>
      <dl className="numbers">
        <div>
          <dt>Cable</dt>
          <dd>{connected ? "in" : "out"}</dd>
        </div>
        <div>
          <dt>Route on the tracker</dt>
          <dd>{routeBytes} bytes</dd>
        </div>
        {walks.map(({ number, slots, received }) => (
          <div key={number}>
            <dt>Walk {number} in the app</dt>
            <dd>
              {received} of {slots} parts
            </dd>
          </div>
        ))}
      </dl>
      <p>
        In my routes app a page sends a planned route to the tracker, and shows the walks that
        come back on the map. Chrome, Edge and Firefox on a computer can use a USB port. For
        other browsers there is a small Python program. Here this page does what the app does,
        with the same messages.
      </p>
      <p>
        The computer asks for one piece at a time, and every piece has a checksum. When the
        cable is pulled, it asks again for the first piece it misses. The tracker erases nothing
        by itself, and refuses to erase when something was recorded after the copy.
      </p>
      <p>
        The tracker keeps its route in two halves of memory. A new route goes into the half that
        is not in use, so a power cut during the transfer leaves the old one. Cut the power here
        and the arrow comes back with the same route.
      </p>
      <p className="muted small">The cable is simulated. No real port has been tried yet.</p>
    </section>
  );
}
