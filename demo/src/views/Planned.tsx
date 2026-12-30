import type { ComponentChildren } from "preact";

/** For a part that has no code yet. */
export function Planned({
  title,
  children,
}: {
  title: string;
  children: ComponentChildren;
}): ComponentChildren {
  return (
    <section className="panel stack">
      <h2>{title}</h2>
      <p className="tag">Not built yet</p>
      {children}
    </section>
  );
}
