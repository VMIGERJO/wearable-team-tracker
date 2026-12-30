import type { ComponentChildren } from "preact";
import type { Modules } from "../sim/hardware.ts";
import { Boards } from "./Boards.tsx";
import { Folded } from "./Folded.tsx";
import { Gps } from "./Gps.tsx";
import { HundredCuts } from "./HundredCuts.tsx";
import { Layout, Memory } from "./Memory.tsx";
import { Motion } from "./Motion.tsx";
import { Planned } from "./Planned.tsx";
import { Try } from "./Try.tsx";
import type { WalkControl } from "./use-walk.ts";
import type { Part } from "./views.ts";
import { WalkMap } from "./WalkMap.tsx";

/** What opens below the drawing for each part. */
export function Details({
  view,
  control,
  modules,
}: {
  view: Part;
  control: WalkControl;
  modules: Modules;
}): ComponentChildren {
  const { state, world } = control;
  switch (view) {
    case "gps":
      return (
        <>
          <div className="beside">
            <Try control={control} />
            <WalkMap state={state} world={world} close />
          </div>
          <Gps state={state} />
        </>
      );
    case "motion":
      return <Motion state={state} />;
    case "tracker":
      return <Boards />;
    case "track":
      return (
        <>
          <Memory state={state} />
          <HundredCuts modules={modules} />
          <Folded title="What is in a square">
            <Layout />
          </Folded>
        </>
      );
    case "routes":
      return (
        <Planned title="Swapping routes and walks with my routes app">
          <p>
            A route planned in my routes app will go to the tracker over a USB cable, and
            recorded walks will go back. Following a route and finding the way back come first,
            in milestone 2. The exchange with the app is milestone 3.
          </p>
        </Planned>
      );
    case "team":
      return (
        <Planned title="Where the others are">
          <p>
            Trackers will send each other their position in short encrypted radio messages,
            without a phone network. Holding a button for three seconds will ask the others for
            help. This is milestone 4.
          </p>
        </Planned>
      );
  }
}
