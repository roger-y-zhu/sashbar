# 0012: Lift Windows' bottom-only limit on auto-hide

Status: Accepted, 2026-12-24. Tested in a virtual machine.

## Context

Windows 11 26H2 hides a taskbar automatically only when the main taskbar is at the bottom. Inspecting the tested `Taskbar.dll` showed that two feature switches cause this. Switch 61970341 is read in `TrayUI::GetAutoHideFlags` and `TrayUI::_Hide`. Switch 61966208 is read in `TaskbarSettings::DisplayMode`, which tells the XAML taskbar whether it is auto-hiding. The code that works out where a hidden taskbar goes still handles all four edges, for the main taskbar and for the others.

## Options

| Option | Verdict |
| --- | --- |
| Turn both switches off inside Explorer and let Windows do the hiding | Chosen. Two values in memory, and Windows keeps handling the pointer, animation, keyboard and maximised windows |
| Hide and show the taskbar windows from the app | Rejected. Sashbar would have to reproduce every reveal rule and fight Explorer over the work area |
| Override the switches in the Windows feature store | Rejected. It needs administrator rights, a restart, and stays after uninstalling |

## Decision

While **Hide the taskbar automatically on every display** and custom widths and positions are on, the DLL writes both switches' cached values as off and re-registers auto-hide if Windows has it on. It puts the values back when either option is cleared, Sashbar exits or the app ends. Only the app changes Windows' auto-hide preference, always saving the original first. The app also turns auto-hide on once after attaching to a new Explorer. The rule in [0003](0003-language-and-architecture.md) still applies: an untested `Taskbar.dll` is left alone.

A hidden taskbar sits mostly off its own display, so Sashbar asks each taskbar which display it belongs to, through the `TaskbarMonitor` window property that Explorer sets, and does not judge by where the window is.

## Consequences

- The choice covers every display, as Windows' own setting does.
- The addresses are tied to one `Taskbar.dll` build, like the other offsets.
- Remove this when Windows hides side taskbars itself, which Microsoft has said it plans to.

## Testing

Windows 11 build 26300.10251 in a virtual machine at 125% scaling, with three displays side by side and two stacked.

Passed: hiding and revealing on all four edges with custom widths and see-through, including a hidden taskbar on a shared edge; a maximised window made and restored while hidden; Start and the tray; clearing either option while hidden; exiting and killing the app; restarting Explorer; restarting Windows and signing in; Restore and Undo; uninstalling while hiding, then reinstalling; and opening Settings while Windows was already hiding the taskbar.

Not tested: 200% scaling. With a side taskbar hidden, Windows key + A opens quick settings at the bottom of the screen.
