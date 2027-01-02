import { Banner, Title } from "@vmigerjo/ui-kit";
import { IconButton } from "@vmigerjo/ui-kit/app";
import type { ComponentChildren } from "preact";
import { useEffect, useState } from "preact/hooks";
import { ago, walking, wind } from "../shared/format.ts";
import { needsHelp, type Teammate } from "../shared/teammate.ts";
import { TeamList } from "../shared/TeamList.tsx";
import { othersOf, ownOf } from "./geometry.ts";
import { Live, type LiveState } from "./live.ts";
import type { Team } from "./messages.ts";
import { canConnect } from "./serial.ts";
import { type Run, Setup } from "./Setup.tsx";
import { TeamMap } from "./TeamMap.tsx";

const TOOL = "https://github.com/VMIGERJO/wearable-team-tracker/blob/main/docs/usb.md";

function Calls({ mate }: { mate: Teammate }): ComponentChildren {
  const { name, distance, direction, age, radius, hasPlace } = mate;
  const where =
    distance === undefined ? "" : `${walking(distance)} to the ${wind(direction)}, `;
  const doubt = radius === undefined ? "" : `, estimated within ${walking(radius)}`;
  return (
    <Banner
      title={`${name} calls for help`}
      text={hasPlace ? `${where}${ago(age)}${doubt}.` : "The position is unknown."}
      attention
      live
    />
  );
}

function OwnCall({ team }: { team: Team }): ComponentChildren {
  const sos = ownOf(team)?.sos ?? "none";
  if (!needsHelp({ sos })) return null;
  const isConfirmed = sos === "confirmed";
  return (
    <Banner
      title={isConfirmed ? "The call for help has arrived" : "This tracker calls for help"}
      text={
        isConfirmed
          ? `The tracker of ${team.confirmedBy ?? "a teammate"} confirmed it.`
          : "Nobody has confirmed the call yet."
      }
      attention={!isConfirmed}
      live
    />
  );
}

function LiveTeam({ state, team }: { state: LiveState; team: Team }): ComponentChildren {
  const mates = othersOf(team, Math.round((performance.now() - state.toldAt) / 1000));
  return (
    <>
      {mates.filter(needsHelp).map((mate) => (
        <Calls key={mate.number} mate={mate} />
      ))}
      <OwnCall team={team} />
      <TeamMap team={team} />
      <section className="panel stack" aria-labelledby="team-title">
        <h2 id="team-title">Team</h2>
        <TeamList mates={mates} />
      </section>
    </>
  );
}

function NotConnected({ connect }: { connect: () => void }): ComponentChildren {
  return (
    <section className="panel stack" aria-labelledby="connect-title">
      <h2 id="connect-title">Connect a tracker</h2>
      {canConnect() ? (
        <>
          <p>
            Connect your team tracker to this computer with a USB cable and choose{" "}
            <b>Connect</b>. The browser shows a list of ports. Pick the tracker.
          </p>
          <div className="buttons">
            <IconButton icon="plug" label="Connect" look="primary" onClick={connect} />
          </div>
        </>
      ) : (
        <p>
          This browser can't use a USB port. Chrome, Edge and Firefox on a computer can. For
          other browsers there is <a href={TOOL}>a Python program</a>.
        </p>
      )}
      <p>
        No tracker? <a href="/demo/">Try the demo</a>, with an invented team.
      </p>
      <p className="muted small">
        The firmware for a real board is not ready yet, so this page has only been tested with
        simulated trackers.
      </p>
    </section>
  );
}

function Connection({ state, live }: { state: LiveState; live: Live }): ComponentChildren {
  const { team, isCableIn, isTaken } = state;
  const name = team && ownOf(team)?.name;
  return (
    <section className="panel connection" aria-label="Connection">
      <output>
        <strong>
          {isCableIn ? "Connected" : isTaken ? "The tracker is in use" : "The cable is out"}
        </strong>{" "}
        {isCableIn
          ? name && `to the tracker of ${name}`
          : isTaken
            ? "Close other pages that are connected to it, such as the routes app."
            : "Plug it in again to go on."}
      </output>
      <IconButton
        icon="close"
        label="Disconnect"
        look="plain"
        onClick={() => void live.disconnect()}
      />
    </section>
  );
}

function useLive(): [LiveState | undefined, Live] {
  const [state, setState] = useState<LiveState>();
  const [live] = useState(() => new Live(setState));
  useEffect(() => () => void live.disconnect(), [live]);
  return [state, live];
}

export function App(): ComponentChildren {
  const [state, live] = useLive();
  const [problem, setProblem] = useState<string>();
  const [busy, setBusy] = useState(false);
  const run: Run = (work) => {
    setProblem(undefined);
    setBusy(true);
    work()
      .catch((error: unknown) => setProblem(error instanceof Error ? error.message : "Failed."))
      .finally(() => setBusy(false));
  };
  return (
    <div className="stack">
      <Title title="Team tracker">
        Shows where your team is, from the tracker on your USB cable. The positions stay in this
        browser.
      </Title>
      {problem && <Banner title="That didn't work" text={problem} attention live />}
      {state?.isConnected ? (
        <>
          <Connection state={state} live={live} />
          {state.team ? (
            <LiveTeam state={state} team={state.team} />
          ) : (
            <section className="panel stack">
              <h2>No team yet</h2>
              <p>
                This tracker is in no team. Disconnect it, and then set up a team with all
                trackers.
              </p>
            </section>
          )}
        </>
      ) : (
        <>
          <NotConnected connect={() => run(() => live.connect())} />
          {canConnect() && <Setup run={run} busy={busy} />}
        </>
      )}
    </div>
  );
}
