# 0012: Lift Windows' bottom-only limit on auto-hide

Status: Proposed, 2026-12-24. Not yet run on Windows.

## Context

Windows 11 26H2 hides a taskbar automatically only when the main taskbar is at the bottom. Inspecting the tested `Taskbar.dll` showed that one feature switch (61970341) causes this, read in `TrayUI::GetAutoHideFlags` and `TrayUI::_Hide`. The code that works out where a hidden taskbar goes still handles all four edges, for the main taskbar and for the others.

## Options

| Option | Verdict |
| --- | --- |
| Turn that switch off inside Explorer and let Windows do the hiding | Chosen. One value in memory, and Windows keeps handling the pointer, animation, keyboard and maximised windows |
| Hide and show the taskbar windows from the app | Rejected. Sashbar would have to reproduce every reveal rule and fight Explorer over the work area |
| Override the switch in the Windows feature store | Rejected. It needs administrator rights, a restart, and stays after uninstalling |

## Decision

While **Hide the taskbar automatically on every display** and custom widths and positions are on, the DLL writes the switch's cached value as off and turns Windows' auto-hide on. It puts the value back when the option is cleared, Sashbar exits or the app ends. The rule in [0003](0003-language-and-architecture.md) still applies: an untested `Taskbar.dll` is left alone.

## Consequences

- The choice covers every display, as Windows' own setting does.
- The address is tied to one `Taskbar.dll` build, like the other offsets.
- If Windows refreshes its feature cache, side taskbars stay visible until Sashbar next applies its settings.
- Remove this when Windows hides side taskbars itself, which Microsoft has said it plans to.

## Testing needed

In the virtual machine: hide and reveal on each edge of both displays, maximised windows before and after, Start and the tray while hidden, turning it off while hidden, exiting and killing the app while hidden, restarting and signing in again, and widths combined with hiding.
