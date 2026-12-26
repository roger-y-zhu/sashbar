# 0020: Fit the taskbar to its items

Status: Proposed, 2026-12-26.

## Context

Users want a taskbar that is only as long as what is on it, growing and shrinking as apps open and close. Windows 11 draws each taskbar the full length of its edge, with the icons and the tray far apart.

## Options

| Option | Verdict |
| --- | --- |
| Move the items and tray together, and draw the background around them | Chosen. One bar. The emptied space stays part of the taskbar |
| The same, and cut the window to that length | Rejected. Cutting the window did not let clicks through in testing, and it would compete with auto-hide for the window shape |
| Keep the tray at the far end and give the icons their own short bar | Not chosen. Two bars to draw, and the background is a single rectangle |
| Resize the taskbar window | Rejected. Windows owns its size, work area and auto-hide, and would put it back |

## Decision

One choice per display, off by default, on every edge, with or without floating. Icons are moved with a render transform, which clicks follow. The window keeps its full size and shape. The bar is centred when Windows' icon alignment is centred, and starts at the near end otherwise. While a window is maximised on that display the bar is full length, using the same detection as see-through.

## Consequences

- The space beside the short bar shows the wallpaper but still belongs to the taskbar: right-clicking it opens the taskbar menu. The user guide must say so.
- The space reserved for the taskbar stays the full length of the edge, because Windows reserves whole edges.
- The element names are private to Windows. If they change, the taskbar stays as Windows draws it.
