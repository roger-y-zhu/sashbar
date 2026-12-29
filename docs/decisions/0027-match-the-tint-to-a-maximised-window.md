# 0027: Match the tint to a maximised window

Status: Proposed, 2026-12-29.

## Context

A fixed tint can clash with a large window of another colour, such as a green bar under a grey chat app.

## Decision

Each display has **Adjust tint to a maximised window**, off by default and saved as `"matchWindow":true`. It is a tick box beside **Tint colour**, so the chosen tint stays saved and returns when no window is maximised.

The app copies a strip four pixels deep along the edge of the topmost maximised window that meets the bar, keeps up to 64 points that belong to that window, and takes the most common colour. It darkens it on a dark taskbar, or lightens it on a light one, until the icons stay readable. Where the bar lies over the window, as a hidden bar does when shown, this allows for the window showing through. The DLL receives it like any chosen colour.

It samples about a quarter of a second after a window change, 300 ms after a setting change, every two seconds while a window is maximised, and every five seconds otherwise in case an event is missed. A new colour must be seen twice, 100 ms apart, before the bar changes. If readings keep differing, as during a window animation, it rechecks up to four times at that pace, keeping the previous colour meanwhile, and then waits for the next regular sample. It reads once more half a second after the colour changes. A colour close to the one shown replaces it only when both readings are identical, so noise does not move the bar. If a revealed auto-hide bar covers the edge of a window with no colour yet, the strip just past the bar is read instead.

## Consequences

- The DLL is unchanged.
- The copy is an ordinary GDI read, so Windows shows no capture border. Pixels stay in memory and are never saved or logged.
- Windows that block capture keep the chosen tint.
- A window edge that keeps changing, such as video, keeps the previous colour.
- Snapped windows are not followed. When they cover the maximised window's edge, the chosen tint returns.
- Very high see-through over a white window still leaves white icons faint.
- A window behind its own open dialog keeps the colour it had, or the chosen tint.
- A click-through overlay, such as a screen dimmer, can be included in the colour.
- Nothing is read while the colour would not show.
- High contrast and TranslucentTB still override the look.
- HDR and protected video are untested.
