import { IconButton } from "@vmigerjo/ui-kit/app";
import type { ComponentChildren } from "preact";
import { useState } from "preact/hooks";
import { TeamSetup } from "./live.ts";
import { problemWith } from "./messages.ts";

/** Runs something that can fail, and shows why it did. */
export type Run = (work: () => Promise<unknown>) => void;

function Names({ start }: { start: (names: string[]) => void }): ComponentChildren {
  const [text, setText] = useState("");
  const names = text
    .split("\n")
    .map((name) => name.trim())
    .filter(Boolean);
  const problem = problemWith(names);
  return (
    <form
      className="stack"
      onSubmit={(event) => {
        event.preventDefault();
        if (!problem) start(names);
      }}
    >
      <p>
        Everyone in a team needs the same names and a new key. Have all trackers and a USB cable
        at hand, because a team that changes is set up again as a whole.
      </p>
      <label className="field">
        <span>Names, one on each line</span>
        <textarea
          rows={6}
          value={text}
          onInput={(event) => setText(event.currentTarget.value)}
          aria-describedby="names-problem"
        />
      </label>
      <p id="names-problem" className="muted small">
        {names.length > 0 ? problem : "Two to nine names of at most 12 letters."}
      </p>
      <div className="buttons">
        <IconButton icon="next" label="Next" look="primary" submit disabled={!!problem} />
      </div>
    </form>
  );
}

function Trackers(props: {
  setup: TeamSetup;
  run: Run;
  busy: boolean;
  finish: () => void;
}): ComponentChildren {
  const { setup, run, busy, finish } = props;
  const isDone = setup.names.every((_, i) => setup.isDone(i + 1));
  return (
    <div className="stack">
      <p>
        {isDone
          ? "All trackers are in the team. Nobody needs this page for it any more."
          : "Connect the trackers one after another. Keep this page open until all are done, because only this page has the key."}
      </p>
      <ol className="trackers">
        {setup.names.map((name, i) => (
          <li key={name}>
            <strong>{name}</strong>
            {setup.isDone(i + 1) ? (
              <span>Done</span>
            ) : (
              <IconButton
                icon="plug"
                label="Connect and set up"
                subject={name}
                disabled={busy}
                onClick={() => run(() => setup.setUp(i + 1))}
              />
            )}
          </li>
        ))}
      </ol>
      <div className="buttons">
        {isDone ? (
          <IconButton icon="saved" label="Close" look="primary" onClick={finish} />
        ) : (
          <IconButton icon="stop" label="Stop" look="plain" disabled={busy} onClick={finish} />
        )}
      </div>
    </div>
  );
}

/** Gives every tracker the names and one new key. */
export function Setup({ run, busy }: { run: Run; busy: boolean }): ComponentChildren {
  const [setup, setSetup] = useState<TeamSetup>();
  return (
    <section className="panel stack" aria-labelledby="setup-title">
      <h2 id="setup-title">Set up a team</h2>
      {setup ? (
        <Trackers setup={setup} run={run} busy={busy} finish={() => setSetup(undefined)} />
      ) : (
        <Names start={(names) => setSetup(new TeamSetup(names))} />
      )}
    </section>
  );
}
