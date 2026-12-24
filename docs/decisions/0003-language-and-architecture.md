# 0003: Language and architecture

Status: Accepted, 2026-12-23. The prototype gates in the [tracker](../TRACKER.md) can still overturn it.

## Context

Windows 11 now has a native side taskbar with labels and uncombined buttons. Two gaps remain for the target setup: every monitor shares one taskbar position, and the side bar's width is fixed.

Four ways to close them were compared:

| Approach | Closes both gaps | Update risk | If it fails |
| --- | --- | --- | --- |
| Windows settings and public APIs only | Not shown so far | Low | Settings stay as they were |
| Small DLL in Explorer, native taskbar kept | Expected, not yet proven | High | Explorer can crash and restart |
| Separate taskbar beside or instead of the native one | Yes | Low to medium | Only this app crashes |
| Restore an older Windows taskbar | Partly | High | Explorer can crash |

C++, Rust, C# and a C++ and C# hybrid were compared for the technology. All face the same risk from Windows updates. C++ has the most direct access to the interfaces used inside Explorer and the closest existing examples. Rust would need self-maintained bindings for the taskbar's interface framework. C# would load a runtime into Explorer. A hybrid adds a second toolchain for a small settings window.

## Decision

- Use C++20 for everything, with one app and one small DLL loaded into Explorer.
- Keep the native taskbar. Use Windows' own settings wherever they are enough.
- Limit the DLL to the taskbar edge per monitor and the side bar's width.
- Handle mouse shortcuts in the app, using a mouse hook and the accessibility interface, so that they add nothing to Explorer.
- Do nothing unless the installed `Taskbar.dll` is an exact build that has been tested.

## How the prototype applies this

- **Build check:** the DLL is matched by the debug signature of `Taskbar.dll`. The version number is not enough, because the copy inspected on Windows build 26300 reports the unrelated version 10.0.10011.16384. The DLL does nothing on a build that is not in the list.
- **Loading:** a standard Windows hook loads the DLL and is removed straight away. No service or administrator rights are needed.
- **Width:** Windows draws a labelled side bar at a fixed 160. The DLL sets the public XAML `Width` of that bar's frame and sets it again whenever Windows changes it. Windows then resizes the window and work area itself. Finding the frame uses private offsets.
- **Waiting for Explorer:** a bar is left alone until its frame has content. Changing the edge sooner crashed Explorer after every restart. The app retries for at least two minutes.
- **Pinning:** once active, the DLL stays loaded until Explorer restarts, because unloading code that Explorer may still call would crash it.
- **Undo:** the DLL restores the original edge and width when the app asks, or when the app's process ends for any reason.
- **Crash protection:** if Explorer stops twice in a row, each time within a minute of attaching, the app stays detached.

## Setting the edge per monitor

Windows keeps one position, `TaskbarLocation`, for all monitors. The main bar follows it. For each other bar with its own edge, the DLL overrides two things:

1. **The window's edge.** `Taskbar.dll` reads the position from the registry through one imported function. The DLL replaces that import and answers with the bar's own edge when the read is for that bar.
2. **The drawn layout.** The bar's settings object holds an item for the position. The DLL swaps it for one that returns the bar's own edge, then raises Windows' own change events.

Both depend on private details of each tested build. Two simpler routes did not work alone: editing the stored positions under `MMStuckRects3`, and calling the secondary taskbar functions such as `CSecondaryTray::SetStuckPlace`.

## Setting the width per monitor

Explorer keeps one thickness for all bars other than the main one. The DLL replaces two entries in the taskbar's function table so that each monitor has its own, and removes them after it detaches.

## Consequences

- Each new `Taskbar.dll` build needs testing before the app works on it. Until then users get the normal taskbar.
- Only x64 Windows 11 builds with the native side taskbar are in scope.
- If width control fails its gate, ship position control first. If position control also fails, switch to a separate taskbar.
- Microsoft may add per-monitor positions, so width control, safety and ease of use must be worthwhile without that gap.
