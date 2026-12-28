# 0023: Set the height of top and bottom taskbars

Status: Proposed, 2026-12-28. The approach passed a test build in a virtual machine at 100% scaling.

## Context

Windows gives no way to change the height of a taskbar.

## Decision

Each display can have a height from 40 to 96, saved as `"barHeight"` and off by default. The DLL holds the height of the XAML taskbar frame, as it holds the width of a side taskbar, and Explorer resizes the window and work area to match. The app sends a height only for a taskbar on the top or bottom.

Above 48, app, Start, Search and Task View icons grow by half the extra height, up to 32. Buttons don't get wider, so larger icons would be cut off. The icon beside the word "Search" keeps its size. Tray icons and the clock keep their size and stay centred. The tray buttons and the show desktop strip fill the full height.

## Consequences

- Like other custom sizes, it needs a tested taskbar version.
- At 40 the icons keep Windows' size.
