import { Folded } from "@vmigerjo/ui-kit";
import type { ComponentChildren } from "preact";
import type { Modules } from "../sim/hardware.ts";
import { Boards } from "./Boards.tsx";
import { Gps } from "./Gps.tsx";
import { Guide } from "./Guide.tsx";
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
            <Try control={control} things={["gps", "jump"]} />
            <WalkMap state={state} world={world} close />
          </div>
          <Gps state={state} />
        </>
      );
    case "motion":
      return (
        <>
          <Motion state={state} />
          <Try control={control} things={["stand"]} />
        </>
      );
    case "tracker":
      return (
        <>
          <div className="beside">
            <Try control={control} things={["wrong-turn", "back", "save", "straight"]} />
            <WalkMap state={state} world={world} />
          </div>
          <Guide state={state} />
          <Folded title="The same program on several boards">
            <Boards />
          </Folded>
        </>
      );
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
            recorded walks will go back. This is milestone 3. The tracker can already read the
            route files of the app: the route on the map is one, and this page hands it over.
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
