# Sashbar

Sashbar is a Windows 11 taskbar mod allowing you to customise extra taskbar settings per monitor.

<p align="center">
  <img src="docs/images/narrower.png" alt="Before and after. Before: the Windows side taskbar with labels, 160 px wide. After: the Sashbar taskbar with labels, 100 px wide, leaving more room for the desktop." width="720">
</p>

**[Download Sashbar](https://github.com/roger-y-zhu/sashbar/releases)** for Windows 11. Extract the zip to a folder, run `sashbar.exe` and pick your settings. Changes apply straight away.

Sashbar needs very little to run. It uses about 2 to 3 MB of memory itself and about 0% CPU when idle ([resource usage](docs/RESOURCE-USAGE.md)).

## What you can change

You can set up each monitor differently, such as a vertical taskbar with labels on your main one and a compact, icons-only horizontal one on your second.

- Put the taskbar on the left, top, right or bottom of each monitor.
- Make a side taskbar narrower or wider than Windows allows. With labels on, Windows keeps it at 160. At 100 it takes 37.5% less room and you can still read the start of each name.
- Combine buttons into icons always, only when the taskbar is full, or never, so each window shows its title.
- Make the taskbar background see-through, as much as you like on each monitor. It can turn solid when a window is maximised.
- Pick one of four layouts with a click. Sashbar can remember a different one for when you dock or undock.

Auto-hide works on any edge, including the top and sides. It applies to every monitor at once, and so do the extras, which are off until you turn them on: scroll to change the volume, middle-click to close a window, shrink the clock or change its date format, tighten the tray icons, or hide the Start button.

It's still the normal Windows taskbar underneath, and **Restore original taskbar** in the settings window undoes your changes. Sashbar can also start when you sign in.

<img src="docs/images/settings.png" alt="The Sashbar settings window" width="464">

## Good to know

- Custom widths, separate positions, see-through and some other features only work on [Windows builds Sashbar has been tested with](docs/USER-GUIDE.md#compatibility).
- To move the taskbar off the bottom you need a [recent Windows 11 update](docs/USER-GUIDE.md#moving-the-taskbar) that hasn't reached every PC. If you don't have it yet, run Windows Update.

## More

- [User guide](docs/USER-GUIDE.md): installing, removing, compatibility and known limitations
- [How Sashbar compares](docs/COMPARISON.md) with other taskbar tools
- [Contributing](CONTRIBUTING.md) and [development](docs/DEVELOPMENT.md)

Sashbar is free for personal use and the source code is public. You can't sell it, and business use isn't covered; see the [PolyForm Noncommercial licence](LICENSE).

This project is not affiliated with or endorsed by Microsoft.
