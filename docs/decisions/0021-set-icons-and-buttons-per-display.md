# 0021: Set icons and buttons per display

Status: Accepted, 2026-12-26.

## Context

Users want the icons on one taskbar moved left or centred, and the Search, Task View and Widgets buttons hidden, without changing the other displays. Windows keeps these as settings for each taskbar, and some of them are global.

## Options

| Option | Verdict |
| --- | --- |
| Swap Windows' per-taskbar settings (Alignment, SearchMode, ShowTaskView, ShowDashboard) for the one bar, through the hook DLL | Chosen. Windows already reads a value for each bar, so the bar's own drawing and behaviour follow it |
| Hide the XAML elements for Search, Task View and Widgets | Rejected. In a VM test, hiding Search's element on the second display left the main bar's Search box missing, with a gap, in 2 of 3 fresh starts. The cause is not proven |
| Write Windows' global settings | Rejected. They apply to every display |

## Decision

Each display's page has an alignment (Left or Centre, Top or Centre on a side taskbar, or Same as main display on other displays) and three hide switches. Sashbar overrides the matching values on that taskbar's settings object only. The main display's icon position is still Windows' own setting, as before. All are off by default, and **Reset to default** clears them.

## Consequences

- The offsets for these settings are private to each Taskbar.dll build. They are listed in `src/core/taskbar_layout.cpp`, and `tools/taskbar_build.py` derives them. Only tested builds get the feature, as with the other taskbar changes.
- Alignment is offered on every edge, because Windows applies it to side taskbars too.
- Start and Search do not follow a bar's own icon position; in a VM test they opened centred on a second display whose icons were on the left. The user guide says so.
