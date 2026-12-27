# 0022: Hide the taskbar when maximised, or completely, per display

Status: Accepted, 2026-12-26. Tested in a virtual machine only.

## Context

Windows can't hide one display's taskbar and keep the others, or hide a taskbar only while a window is maximised.

## Decision

**When maximised** is a third auto-hide choice from [0018](0018-auto-hide-per-display.md). The app already lists the displays with a maximised window; it waits 500 ms before acting on a change, so switching windows quickly doesn't move the bar. A borderless window that covers the whole screen is treated as full screen: that display keeps its previous state until the window goes.

A hidden taskbar is one that auto-hides and whose window has an empty region, so it takes no space and can't slide out. Explorer resets the region of a taskbar on another display while moving it, so the DLL empties it again after each move. One connected display always keeps its taskbar. The settings are saved as `"autoHide": "maximised"` and `"hideTaskbar": true` for a display.

Where the main display's taskbar is hidden this way or only while maximised, Windows' own auto-hide setting changes while Sashbar runs. The app tells the DLL what to put back, so it is restored when Sashbar exits, crashes or is killed.

## Consequences

- With the main taskbar hidden, the tray is hidden too. Starting Sashbar again opens its settings.
- Start and quick settings open on the main display.
- A flashing taskbar button brings up a hidden taskbar, as it does with Windows' auto-hide.
- Each change of the maximised state resizes the work area, so maximised windows resize once.
