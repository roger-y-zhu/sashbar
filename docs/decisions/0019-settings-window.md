# 0019: List the displays in the settings window

Status: Accepted, 2026-12-25. Not yet tested on Windows.

## Context

The settings window was one long page. Each display's options sat on it, and the extras and see-through options opened in sub-dialogs. The page had to stay short enough for small screens, so settings were hard to find.

## Options

| Option | Verdict |
| --- | --- |
| One long window with sub-dialogs for extras and see-through | Replaced. Settings were hard to find, and the window had to stay short for small screens |
| A list of displays on the left, with one page for each display and one for all displays on the right | Chosen |

## Decision

- The window has a **Use custom taskbar** box above a list. The list has one entry for each display, "Display 1 (main)", "Display 2" and so on, then **All displays**. The right side shows the chosen page.
- A display page has **Position**, **Width** and **Combine buttons**, with **Auto-hide** under Taskbar. It also has **Floating**, **See-through** and **Solid when a window is maximised** under Look.
- **All displays** has Clock, Tray and Start, Mouse, and Windows and sign-in.
- The Extras and See-through dialogs are removed.
- **Reset to default** replaces **Restore original taskbar** and **Undo restore**. It asks for confirmation once. It clears Sashbar's settings on every display, puts Windows' taskbar settings back to how they were before Sashbar, and stops starting at sign-in. It has no undo. This supersedes that part of [0007](0007-change-windows-own-settings.md) and [0009](0009-apply-settings-straight-away.md).
- The window uses plain Win32 controls. No new UI framework is added.
- The window follows Windows light and dark mode, high contrast and the Windows text size. The dark theme uses `SetWindowTheme` class names, such as `DarkMode_Explorer` and `DarkMode_CFD`, that Microsoft does not document. Check the dark theme after each Windows update.
- The confirmation is the standard Windows task dialog, which stays light in dark mode.
- While **Use custom taskbar** is off, the settings that only work with it on are greyed. The old Extras dialog left them editable.
- The config format does not change.

## Consequences

- Each page is shorter than the old window. When the screen is too small, the area above the status line and buttons scrolls, so **Reset to default** and **Close** stay visible.
- Changes still apply straight away. Every new setting must apply at once and be covered by **Reset to default**.
- The only way to undo all changes is **Reset to default**, so one mistake cannot be undone on its own.
- Since the dark theme depends on undocumented names, it may stop working after a Windows update.
- `sashbar restore` is unchanged.
