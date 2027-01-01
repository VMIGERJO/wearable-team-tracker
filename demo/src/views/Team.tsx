import type { ComponentChildren } from "preact";
import { TeamList } from "../shared/TeamList.tsx";
import { AIRTIME_ALLOWED_SECONDS } from "../sim/team.ts";
import type { Snapshot } from "../sim/walk.ts";

/** What the radio of the visitor's tracker has heard. */
export function Team({ state }: { state: Snapshot }): ComponentChildren {
  const { team, airtimeUsed, powered } = state;
  return (
    <section className="panel stack" aria-labelledby="team-title">
      <h2 id="team-title">What the tracker knows about the others</h2>
      {powered ? <TeamList mates={team.mates} /> : <p>The tracker has no power.</p>}
      <dl className="numbers">
        <div>
          <dt>Messages sent since power-on</dt>
          <dd>{team.sent}</dd>
        </div>
        <div>
          <dt>Radio time in the last hour</dt>
          <dd>
            {airtimeUsed.toFixed(1)} of {AIRTIME_ALLOWED_SECONDS} s
          </dd>
        </div>
        <div>
          <dt>Repeated messages refused</dt>
          <dd>{team.repeated}</dd>
        </div>
      </dl>
      <p>
        Everyone has a second of their own in every ten, so that two trackers don't talk at the
        same time. GPS gives them all the same clock. Someone who walks sends a message every 50
        seconds, and someone who sits still every 280. European rules give this radio band 1% of
        the time, which is 36 seconds in an hour, and one message takes 0.27.
      </p>
      <p>
        Holding the SOS button for three seconds sends the last position, and repeats it until
        the tracker of a teammate confirms. Part of the radio time is kept for that. The
        confirmation comes from the other tracker, so the person wearing it may not have looked
        yet. Holding the button again ends the call.
      </p>
      <p className="muted small">
        The seven teammates are invented and run the same code as the tracker. The simulated
        radio reaches 3 km. Real hills, houses and bodies still have to be tried, and there is
        no code for a real radio or screen yet.
      </p>
    </section>
  );
}

const fields: [bytes: string, text: string][] = [
  ["0", "The version, and the number of the sender in the team"],
  ["1 to 3", "A part of the device number"],
  ["4 to 8", "The number of the message, which is never used twice"],
  ["9 to 18", "Latitude, longitude and the age of the position (encrypted)"],
  ["19 to 20", "A call for help, and how exact the clock is (encrypted)"],
  ["21 to 22", "Whose call this confirms (encrypted)"],
  ["23 to 38", "The seal, which shows that nobody changed the message"],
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
