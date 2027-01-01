import { IconButton } from "@vmigerjo/ui-kit/app";
import type { ComponentChildren } from "preact";
import { useEffect, useRef, useState } from "preact/hooks";
import { Mark } from "../shared/Mark.tsx";
import type { Member, Team } from "./messages.ts";
import type { TeamMapView } from "./team-map.ts";

/** In a place of its own, because MapLibre moves the element and Preact draws what is in it. */
function MarkOnMap({ member, isOwn }: { member: Member; isOwn: boolean }): ComponentChildren {
  return (
    <svg className="mark" viewBox="-80 -44 160 88" aria-hidden="true">
      {isOwn ? (
        <circle className="own" r="11" />
      ) : (
        <Mark x={0} y={0} name={member.name} sos={member.sos} />
      )}
    </svg>
  );
}

export function TeamMap({ team }: { team: Team }): ComponentChildren {
  const box = useRef<HTMLDivElement>(null);
  const marks = useRef(new Map<number, HTMLElement>());
  const [view, setView] = useState<TeamMapView>();
  const [hasFailed, setFailed] = useState(false);

  useEffect(() => {
    let opened: TeamMapView | undefined;
    let isGone = false;
    // Loaded with the first map, because the drawing code is large.
    import("./team-map.ts")
      .then(({ TeamMapView: View }) => {
        if (isGone || !box.current) return;
        opened = new View(box.current);
        setView(opened);
      })
      .catch((error: unknown) => {
        console.warn("Map", error);
        setFailed(true);
      });
    return () => {
      isGone = true;
      opened?.destroy();
    };
  }, []);

  useEffect(() => {
    view?.show(team.members, (number) => marks.current.get(number));
  }, [view, team]);

  const hasPlaces = team.members.some(({ spot }) => spot);
  return (
    <section className="panel stack" aria-labelledby="map-title">
      <div className="heading">
        <h2 id="map-title">Map</h2>
        {view && hasPlaces && (
          <IconButton
            icon="update"
            label="Show everyone"
            look="plain"
            onClick={() => view.showAll(team.members)}
          />
        )}
      </div>
      {hasFailed && (
        <p>This browser can't show the map. The list below has the same positions.</p>
      )}
      {!hasPlaces && (
        <p>Nobody has a position yet. The first one can take a few minutes after power-on.</p>
      )}
      <div className="map" ref={box} hidden={hasFailed || !hasPlaces} />
      <div hidden>
        {team.members.map((member) => (
          <div key={member.number}>
            <div
              ref={(element) => {
                if (element) marks.current.set(member.number, element);
              }}
            >
              <MarkOnMap member={member} isOwn={member.number === team.own} />
            </div>
          </div>
        ))}
      </div>
      <ul className="legend">
        <li className="own">This tracker</li>
        <li className="mate">Teammate, last heard</li>
      </ul>
      <p className="muted small">
        The background covers East Flanders. Elsewhere only the team and the scale show. This
        site sends the background, so it can see which part of the map you look at.
      </p>
    </section>
  );
}
