# 0010: Layouts for each set of displays

Removed because it was not useful.

Status: Withdrawn, 2026-12-25 (accepted 2026-12-24)

## Context

Someone who docks a laptop may want a different layout at the desk and away from it. Settings are stored per monitor, so a monitor that appears in both places has only one layout. The main taskbar's position is also a single Windows setting, whichever display is the main one.

## Decision

Add an option, off by default, to remember a layout for each set of connected displays.

```json
{
  "version": 1,
  "enabled": true,
  "monitors": [ { "id": "LAPTOP", "sideBarWidth": 96 } ],
  "layoutPerSetup": true,
  "setups": [
    { "displays": ["LAPTOP", "SCREEN"], "mainEdge": "left", "monitors": [ { "id": "LAPTOP", "sideBarWidth": 96 } ] }
  ]
}
```

- A setup is identified by the monitor ids connected together. Which one is the main display does not matter.
- Turning the option on, or changing a position, width or display combining while it is on, or picking a one-click layout, records the current setup: each display's edge, width and combining, and the main taskbar's position.
- A set of displays that has not been recorded uses the top-level `monitors`, as before, and keeps the current main taskbar position.
- Sashbar switches two seconds after the last display change, and when it starts. It changes the main position only when a recorded setup applies and the positions are turned on.
- With the option off, behaviour and the saved file are the same as before. Turning it off keeps the saved setups.
- `sashbar restore` turns the positions off while this option is on, in a running app and in the default settings file, as **Restore original taskbar** does.

## Consequences

- The main position changed in Windows Settings is replaced by the recorded one the next time that setup is connected.
- The original position is saved before the first change, so restore and uninstall undo it.
- The main display's combining, the shared combining of other displays, button alignment and "Show windows on" are Windows settings and stay the same in every setup.
- A dock or port that gives a monitor a new id makes a new setup.
- Version 0.1.0 ignores the new keys and drops them if it saves.
