import type { ComponentChildren } from "preact";
import { useState } from "preact/hooks";

/** Content that is drawn only once someone opens it. */
export function Folded({
  title,
  children,
}: {
  title: string;
  children: ComponentChildren;
}): ComponentChildren {
  const [open, setOpen] = useState(false);
  return (
    <details className="folded" onToggle={(event) => setOpen(event.currentTarget.open)}>
      <summary>{title}</summary>
      {open && children}
    </details>
  );
}
