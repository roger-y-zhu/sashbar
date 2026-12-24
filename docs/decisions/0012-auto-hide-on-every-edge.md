# 0012: Lift Windows' bottom-only limit on auto-hide

Status: Proposed, 2026-12-24. Not yet run on Windows.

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

## Testing needed

In the virtual machine: hide and reveal on each edge of both displays, maximised windows before and after, Start and the tray while hidden, turning it off while hidden, exiting and killing the app while hidden, restarting and signing in again, and widths combined with hiding. Also: opening Settings while Windows' own auto-hide is already on changes nothing; Restore, then Undo, puts the values back; and uninstall and reinstall while hiding. With displays side by side and stacked, put a hidden taskbar on the shared edge: it keeps its own width and see-through, and the settings window never reports that Windows cannot move it. With see-through and **Solid when a window is maximised** on for one display, maximise and restore a window while the taskbars are hidden, then reveal them.
