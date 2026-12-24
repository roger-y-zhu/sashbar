# 0007: Change Windows' own settings where they exist

Status: Accepted, 2026-12-24

## Context

Windows already has settings for the main taskbar's position, combining buttons, and which taskbars show a window. Overriding the main bar's position inside Explorer would add more dependence on private details for something Windows does itself.

## Decision

The settings window changes these Windows settings directly. Before the first change to each one, the app saves the original value under `HKCU\Software\Sashbar\Original`, including whether it was absent. "Restore original taskbar", `sashbar restore` and uninstalling put the originals back.

The DLL handles only what Windows cannot do: another edge for the other monitors, the side bar's width, and separate combining for each of the other monitors.

## Consequences

- These settings work on any Windows 11 build that has them, even where the DLL stays inactive.
- They remain in place when the app exits, because they belong to Windows. Restoring is a separate step.
- Changing one of them in Windows Settings while using Sashbar is allowed. Restoring still returns to the value from before Sashbar.
