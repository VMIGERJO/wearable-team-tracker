import { Title } from "@vmigerjo/ui-kit";
import type { ComponentChildren } from "preact";
import { useEffect, useRef, useState } from "preact/hooks";
import type { Modules } from "../sim/hardware.ts";
import { Details } from "./Details.tsx";
import { Folded } from "./Folded.tsx";
import { Parts } from "./Parts.tsx";
import { Stage } from "./Stage.tsx";
import { Try } from "./Try.tsx";
import { useWalk } from "./use-walk.ts";
import { order, type Part, partNames, type View, viewOf } from "./views.ts";
import { WalkMap } from "./WalkMap.tsx";

/** From one part to the next, for someone who wants to see them all. */
function Path({ view, open }: { view: Part; open: (view: View) => void }): ComponentChildren {
  const next = order[order.indexOf(view) + 1];
  return (
    <nav className="path" aria-label="Parts">
      <button type="button" className="quiet" onClick={() => open("overview")}>
        ← Overview
      </button>
      {next && (
        <button type="button" className="quiet" onClick={() => open(next)}>
          Next: {partNames[next]} →
        </button>
      )}
    </nav>
  );
}

export function App({ modules }: { modules: Modules }): ComponentChildren {
  const control = useWalk(modules);
  const [view, setView] = useState<View>(() => viewOf(location.hash));
  const top = useRef<HTMLDivElement>(null);

  useEffect(() => {
    const follow = (): void => {
      setView(viewOf(location.hash));
    };
    addEventListener("hashchange", follow);
    return () => removeEventListener("hashchange", follow);
  }, []);

  const open = (next: View): void => {
    setView(next);
    location.hash = next;
    top.current?.scrollIntoView();
  };

  return (
    <>
      <Title title="Wearable team tracker">
        A small device on a vest records where you walk, and shows the way along a route and
        back. Its C++ code runs here in your browser, compiled to{" "}
        <a href="https://developer.mozilla.org/en-US/docs/WebAssembly">WebAssembly</a>. The
        walker and the hardware are simulated, and a minute takes 3 seconds.
      </Title>
      <div ref={top} className="top-of-stage" />
      <Stage control={control} view={view} open={open} />
      <div className="opened">
        {view === "overview" ? (
          <>
            <div className="beside">
              <Try control={control} things={["wrong-turn", "back", "gps", "power"]} />
              <WalkMap state={control.state} world={control.world} />
            </div>
            <Folded title="What is built so far, and what is simulated">
              <Parts />
            </Folded>
          </>
        ) : (
          <>
            <Path view={view} open={open} />
            <Details view={view} control={control} modules={modules} />
          </>
        )}
      </div>
    </>
  );
}
