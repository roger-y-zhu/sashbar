# 0004: Configuration format

Status: Accepted, 2026-12-23

## Context

Settings must be independent per monitor, survive a monitor being unplugged, and be easy to back up and restore. Users should not need to edit them by hand.

## Decision

Store one JSON file and read it with the JSON support built into Windows:

```json
{
  "version": 1,
  "enabled": true,
  "monitors": [
    { "id": "ABC1234#5&1&0&UID1", "edge": "left", "sideBarWidth": 96 },
    { "id": "XYZ5678#5&1&0&UID2", "edge": "bottom", "combine": "never" }
  ]
}
```

- `id` is the monitor part of its Windows device path, the same form Explorer uses. It tells identical monitors apart, but changes if a monitor moves to another port.
- `edge` is `left`, `top`, `right` or `bottom`. `sideBarWidth` is a whole number from 48 to 400, before display scaling.
- `combine` is `always`, `whenFull` or `never`. It applies to displays other than the main one.
- Leaving out `edge`, `sideBarWidth` or `combine` leaves that part to Windows.
- The optional top-level `extras` object holds `compactClock`, `weekday`, `tighterTray`, `hideStart` and `dateFormat`, a Windows date format of up to 63 characters. Absent means off.
- An optional `mouse` object holds the mouse shortcuts: `scrollVolume`, `middleClickClose`, `cycleGroup` and `scrollSwitch` are true or false, and `doubleClick` is `none`, `showDesktop` or `taskManager`. Anything left out is off.
- An invalid file or unknown `version` is rejected as a whole, with a message. Nothing is guessed.
- Saving replaces the file atomically and keeps the previous version as `.bak`.
- Settings that Windows already stores, such as the main display's combining, are not copied here. The one exception is the main taskbar position inside a remembered setup ([decision 0010](0010-layouts-per-display-setup.md)).

## Consequences

- Entries for disconnected monitors are kept and apply again when they return.
- Changing the format in an incompatible way needs a new `version` and a migration.
- The file's final location waits for the project name.
