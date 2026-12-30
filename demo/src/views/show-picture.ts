/** On a phone the button is in the bar at the bottom, so the page can move without it. */
export function showPicture(button: HTMLElement): void {
  if (getComputedStyle(button).position !== "fixed") return;
  button.closest(".beside")?.scrollIntoView();
}
