# 0018: Choose auto-hide for each display

Status: Proposed, 2026-12-25. Not yet tested on a real taskbar.

## Context

Windows has one auto-hide setting for all taskbars. Inside Explorer, each taskbar on another display keeps its own copy of the flags and reads them from the main taskbar through `GetAutoHideFlags`. It does so when it loads its settings and in `CheckSize`. The XAML taskbar asks the same function through `TaskbarSettings::DisplayMode`.

## Options

| Option | Verdict |
| --- | --- |
| Answer `GetAutoHideFlags` differently for each taskbar on another display | Chosen. Explorer keeps doing the hiding, the work area and full screen handling |
| Hide and show windows from the app | Rejected, as in [0012](0012-auto-hide-on-every-edge.md) |
| Write each taskbar's stored flags | Rejected. Explorer overwrites them from the main taskbar |

## Decision

Windows' own setting follows the main display's choice, and the app sets it after saving the original. For each other display whose choice differs from the main one, the DLL replaces the `GetAutoHideFlags` slot in the `TrayUI` host table and changes only the hiding bit, only when the caller is that display's taskbar. It puts the slot back when no display needs it, when Sashbar exits and when the app ends.

The config stores an optional choice per display, `"never"` or `"always"`, so another choice can be added without changing saved settings. A display without one follows the main display, and a main display without one follows the old single choice, so nothing changes on update.

While Windows' own setting is on, Explorer leaves every taskbar out of every work area, including one the DLL keeps visible. For each other display set to stay visible, the app registers its own app bar along the same edge, and removes it when that display no longer needs it. The app bar is one pixel thicker than the taskbar. Explorer takes the taskbar's own app bar out of the request, and without the extra pixel an empty rectangle would be left, which some builds ignore.

While Windows' own setting is off, Explorer works out the work area of another display only if it finds an app bar there that is marked as a taskbar's (`lParam` 0x42) and has a rectangle. A taskbar that hides removes its app bar, so Explorer leaves the old work area, with its empty strip, in place. After each apply or taskbar settings change, and for a few seconds more, the DLL registers a marked app bar one pixel square for every hidden taskbar on another display, then removes it. Explorer works out the work area while it exists, and a single pixel takes nothing from it. Read from `explorer.exe` 10.0.26100 in `CTray::RecomputeWorkArea`.

## Consequences

- While Windows' own setting is off, another program's app bar that appears on a display with a hidden taskbar isn't taken out of its work area until the next apply or taskbar settings change.
- A maximised window on such a display stops one pixel short of its taskbar.
- Displays other than the main one need custom widths, positions and extras turned on and a tested taskbar version.
- The caller is recognised by register values specific to one `Taskbar.dll` build, checked by `tools/taskbar_build.py`.
