# Sashbar

Sashbar is a free, open-source Windows 11 taskbar mod for multiple monitors. Put a vertical taskbar on one screen and a horizontal one on another, and give each side taskbar its own width.

![Two displays side by side. The first has a narrow taskbar on the left with the Sashbar settings window open, and the second has a taskbar along the bottom.](docs/images/taskbars.png)

**[Download Sashbar](https://github.com/roger-y-zhu/sashbar/releases)** for Windows 11. Run the installer, choose your settings and select **Save**.

## What it does

- Puts each monitor's taskbar on its own edge: left, top, right or bottom.
- Sets the width of a taskbar on the left or right, for each monitor.
- Combines taskbar buttons always, when the taskbar is full, or never. Uncombined buttons show window titles. The main display has its own setting, and all other displays share one.
- Shows windows on all taskbars, on the main one and the one where the window is open, or only where it is open.
- Saves your original Windows taskbar settings and puts them back with one button.
- Can start when you sign in.

It keeps the normal Windows taskbar and adjusts it. When idle in testing, it used no measurable processor time and about 2 MB of private memory.

![The Sashbar settings window](docs/images/settings.png)

## How it compares

As of December 2026, to the best of our knowledge. Please open an issue if something here is wrong or out of date.

| Tool | Taskbar position on each monitor | Side taskbar width |
| --- | --- | --- |
| Sashbar | Left, top, right or bottom, chosen for each monitor | Custom, chosen for each monitor |
| Windows 11 settings | One position for all monitors | Fixed |
| [Windhawk Vertical Taskbar](https://windhawk.net/mods/taskbar-vertical) mod | Left or right. Top or bottom on other monitors relies on Windows' own taskbar positions | Custom, one setting |
| [DisplayFusion](https://www.displayfusion.com/Features/Taskbar/) (commercial) | Any edge, for the extra taskbars it adds to Windows | Custom, for the taskbars it adds |

## Good to know

- Custom widths, and separate positions for other monitors, work only on [Windows builds Sashbar has been tested with](docs/USER-GUIDE.md#compatibility).
- You can undo every change with **Restore original taskbar** in the settings window.

## More

- [User guide](docs/USER-GUIDE.md): installing, uninstalling, compatibility and known limitations
- [Contributing](CONTRIBUTING.md) and [development](docs/DEVELOPMENT.md)

[MIT licence](LICENSE). This project is not affiliated with or endorsed by Microsoft.
