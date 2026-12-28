# 0015: Float the taskbar by insetting its background

Status: Accepted, 2026-12-25.

## Context

Users want a taskbar that floats with a small gap and rounded corners, on any edge. Each taskbar draws its background as two rectangles, `BackgroundFill` and `BackgroundStroke`, under `Taskbar.TaskbarBackground`, which the DLL already reaches for [0014](0014-see-through-taskbars.md).

## Options

| Option | Verdict |
| --- | --- |
| Give the background rectangle a margin and corner radius, and hide the line | Chosen. The gap shows the wallpaper, and clicks and reserved space stay as Windows has them |
| Also inset the taskbar's content | Rejected. Clicks in the gap and corners stopped working |
| Also cut the window to a rounded region | Rejected. It did not take on a secondary taskbar, adds nothing to the look, and Explorer and auto-hide use window regions too |

## Decision

One choice per display, off by default. The gap is 4 and the corner radius 8 unless changed (0 to 20 per display), in XAML units, so both follow display scaling. By default the bar returns to its normal shape while a window is maximised on its display. A gap of 4 matches the inset of the Windows button highlight.

## Consequences

- The window and the space reserved for it keep their size.
- The open-app marker is moved so that it sits 3 units inside the floating background, on any edge and at any bar size. On bars under 44 it sits closer to the edge so it stays clear of the icon.
- A hidden taskbar leaves its sliver at the screen edge, inside the gap, so nothing should show there while it is hidden.
- The element names are private to Windows. If they change, the taskbar stays as Windows draws it.
