import type { ComponentChildren } from "preact";
import { TeamList } from "../shared/TeamList.tsx";
import { AIRTIME_ALLOWED_SECONDS, settings } from "../sim/team.ts";
import type { Snapshot } from "../sim/walk.ts";

/** What the radio of the visitor's tracker has heard. */
export function Team({ state }: { state: Snapshot }): ComponentChildren {
  const { team, powered, matesWithRoute } = state;
  const all = { direct: 0, repaired: 0, missing: 0 };
  for (const { positions } of team.mates) {
    all.direct += positions.direct;
    all.repaired += positions.repaired;
    all.missing += positions.missing;
  }
  return (
    <section className="panel stack" aria-labelledby="team-title">
      <h2 id="team-title">What the tracker knows about the others</h2>
      {powered ? <TeamList mates={team.mates} /> : <p>The tracker has no power.</p>}
      <dl className="numbers">
        <div>
          <dt>Radio setting</dt>
          <dd>{settings[team.setting]?.name}</dd>
        </div>
        <div>
          <dt>Positions heard directly</dt>
          <dd>{all.direct}</dd>
        </div>
        <div>
          <dt>Positions received late</dt>
          <dd>{all.repaired}</dd>
        </div>
        <div>
          <dt>Never arrived</dt>
          <dd>{all.missing}</dd>
        </div>
        <div>
          <dt>Teammates with this route</dt>
          <dd>{matesWithRoute}</dd>
        </div>
      </dl>
      <p>
        Everyone has a second of their own in every ten, so that two trackers don't talk at the
        same time. GPS gives them all the same clock. Someone who walks sends a message every 50
        seconds or sooner, and someone who sits still at least every 280. The two positions
        before it go along, so one or two lost messages in a row leave no gap.
      </p>
      <p>
        When a tracker misses four of the last ten messages of a teammate, it proposes a radio
        setting that reaches further. Every four minutes there are twenty seconds in which the
        whole team uses the setting with the most reach. Everyone hears the proposal there and
        then changes together. A tracker that missed it finds the others in the next twenty
        seconds of that kind.
      </p>
      <p>
        A route goes out in the tenth second, which belongs to nobody. It is cut into pieces of
        160 bytes, and some spare pieces are calculated from them. It doesn't matter which
        pieces arrive, as long as there are as many as the route was cut into.
      </p>
      <p>
        Holding the SOS button for three seconds sends the last position, and repeats it until
        the tracker of a teammate confirms. Part of the radio time is kept for that. The
        confirmation comes from the other tracker, so the person wearing it may not have looked
        yet. Holding the button again ends the call.
      </p>
      <p className="muted small">
        The seven teammates are invented and run the same code as the tracker. The simulated
        radio reaches 3 km, or 450 m when you weaken the signals, and how much further the other
        settings get is calculated. The driver for the real radio chip has only been tried with
        a simulated chip, and real hills, houses and bodies still have to be tried.
      </p>
    </section>
  );
}

/** The settings that the team can use, and the radio time in each band. */
export function RadioSettings({ state }: { state: Snapshot }): ComponentChildren {
  const { team, airtimeUsed } = state;
  return (
    <section className="panel stack">
      <table>
        <thead>
          <tr>
            <th scope="col">Setting</th>
            <th scope="col">Frequency</th>
            <th scope="col">Power</th>
            <th scope="col">Factor</th>
          </tr>
        </thead>
        <tbody>
          {settings.map(({ name, megahertz, milliwatts, factor }, i) => (
            <tr key={name}>
              <th scope="row">
                {name}
                {i === team.setting && ", in use"}
              </th>
              <td>{megahertz} MHz</td>
              <td>{milliwatts} mW</td>
              <td>{factor}</td>
            </tr>
          ))}
        </tbody>
      </table>
      <dl className="numbers">
        {(["868.0 to 868.6 MHz", "869.4 to 869.65 MHz"] as const).map((band, i) => (
          <div key={band}>
            <dt>Sent in the last hour, {band}</dt>
            <dd>
              {(airtimeUsed[i] ?? 0).toFixed(1)} of {AIRTIME_ALLOWED_SECONDS[i]} s
            </dd>
          </div>
        ))}
      </dl>
      <p>
        A higher spreading factor (the last column) sends each bit for longer, so that a weaker
        signal can still be read. European rules allow this tracker 1% of the time in the first
        band and 10% in the second, with more power. One message takes 0.33 seconds with factor
        9 and 0.62 with factor 10.
      </p>
    </section>
  );
}

const fields: [bytes: string, text: string][] = [
  ["0", "The kind of message, and the number of the sender in the team"],
  ["1 to 3", "A part of the device number"],
  ["4 to 8", "The number of the message, which is never used twice"],
  [
    "9 to 18",
    "Latitude, longitude and the age of the position, or the radius of the circle when it is an estimate (encrypted)",
  ],
  ["19 to 20", "A call for help, and how exact the clock is (encrypted)"],
  ["21 to 22", "Whose call this confirms (encrypted)"],
  ["23", "A count of the messages, which shows how many were missed (encrypted)"],
  [
    "24 to 25",
    "The agreed radio setting, and whether this tracker misses messages (encrypted)",
  ],
  ["26 to 33", "The two positions before this one, in four bytes each (encrypted)"],
  ["34 to 49", "The seal, which shows that nobody changed the message"],
];

export function TeamMessage(): ComponentChildren {
  return (
    <section className="panel stack">
      <table>
        <thead>
          <tr>
            <th scope="col">Bytes</th>
            <th scope="col">Contents</th>
          </tr>
        </thead>
        <tbody>
          {fields.map(([bytes, text]) => (
            <tr key={bytes}>
              <td className="bytes">{bytes}</td>
              <td>{text}</td>
            </tr>
          ))}
        </tbody>
      </table>
      <p>
        The team shares one key, which comes over the USB cable. The encryption is AES-256-GCM.
        A tracker remembers the last message number of every teammate, also when the power
        fails, and refuses anything that isn't higher. Who sends, and when, can be seen without
        the key.
      </p>
    </section>
  );
}
