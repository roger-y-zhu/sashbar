# Sashbar

Sashbar is a free, open-source Windows 11 taskbar mod for multiple monitors. Put a vertical taskbar on one screen and a horizontal one on another, and give each side taskbar its own width.

![Two displays side by side. The first has a narrow taskbar on the left with the Sashbar settings window open, and the second has a taskbar along the bottom.](docs/images/taskbars.png)

> **Status: early preview.** It has been tested in one virtual machine and briefly on one everyday PC, both on the same Windows build. On other builds, some features stay off. See [compatibility](#compatibility).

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

Sashbar's custom widths depend on your Windows build. See [compatibility](#compatibility).

## Common questions

### Can the Windows 11 taskbar be vertical on one monitor and horizontal on another?

Yes, with Sashbar on a [supported build](#compatibility). Each monitor has its own setting for left, top, right or bottom.

### Can I make the Windows 11 vertical taskbar narrower?

Yes, on a [supported build](#compatibility). Sashbar accepts widths from 48 to 400, set separately for each monitor.

### Does Sashbar replace the Windows taskbar?

No. It adjusts the taskbar that Windows already has, and you can restore your original settings with one button.

### Can I change the height of a horizontal taskbar?

Not yet. Custom sizes apply to side taskbars only.

## Install

1. Download `sashbar-<version>-setup.exe` from the [releases page](https://github.com/roger-y-zhu/sashbar/releases).
2. Run it. It installs for your account only and does not need administrator rights.
3. Choose your settings and select **Save**.

The installer is not signed, so Windows may show a "Windows protected your PC" warning. Only continue if you downloaded it from this repository.

When you install a new version while Sashbar is active, the installer may ask to close Windows Explorer. It starts Explorer again afterwards.

## Turn it off or uninstall

| To | Do this |
| --- | --- |
| Undo all taskbar changes | Select **Restore original taskbar** in the settings window |
| Turn off the positions and widths | Clear **Use these positions and widths**, then save |
| Close Sashbar | Right-click its tray icon and choose **Exit and restore the normal taskbar**. Settings that belong to Windows, such as combining, stay as you chose them |
| Uninstall | Use **Settings > Apps > Installed apps**. This also restores your original Windows taskbar settings |

Uninstalling keeps your Sashbar settings in `%LOCALAPPDATA%\Sashbar`, in case you install it again. Delete that folder if you do not want them. It can also leave a small `.dll` file in your temporary folder, which is safe to delete after you next sign in.

If the taskbar looks wrong, see [manual recovery](docs/DEVELOPMENT.md#manual-recovery).

## Compatibility

| | |
| --- | --- |
| Tested | Windows 11 version 26H2, build 26300.10251, x64 |
| Displays tested | Up to three, at 100% to 200% scaling, including mixed scaling and portrait |
| Not supported | Windows 10 and ARM64 |

Widths and separate positions for other displays need a small DLL that runs inside Windows Explorer and relies on private details of the taskbar. Sashbar therefore uses it only when the taskbar component is exactly one it has been tested with. After a Windows update changes that component, custom widths and separate positions for other displays stay off until a new version of Sashbar supports it. The settings that belong to Windows, including the main taskbar's position, still work.

## Known limitations

- Windows turns off auto-hide when the main taskbar is on a side, with or without Sashbar.
- When buttons are always combined, a side taskbar on another display shows only icons, even when it is wide.
- Labels are cut short on narrow taskbars. At a width of 80, "Search" wraps and the tray icons are slightly clipped.
- Identical displays are hard to tell apart in the settings window, which marks only the main one.
- Connecting or disconnecting a display while the settings window is open discards unsaved changes.
- The settings window has no dark mode.
- Icon size, margins and floating taskbars are not available.

## Principles

- **Lightweight:** minimal background resource use, with no unnecessary services or processes.
- **Native-feeling:** fits in with Windows and does not replace the desktop environment.
- **Reliable:** Windows updates and Explorer restarts should not routinely break it.
- **Configurable:** independent settings per monitor, with sensible defaults.
- **Reversible:** turning it off returns you to the normal Windows taskbar.
- **Accessible:** a simple settings window, with no registry or config file editing required.

A small set of features that work reliably is preferred over a long list that breaks.

## Repository layout

| Path | Contents |
| --- | --- |
| [src/core/](src/core) | Configuration, monitor detection and safety checks |
| [src/hook/](src/hook) | The DLL that runs inside Explorer |
| [src/app/](src/app) | Tray icon, settings window and command line |
| [installer/](installer) | Installer script |
| [tests/](tests) | Automated tests |
| [docs/TRACKER.md](docs/TRACKER.md) | Phases, test results and open questions |
| [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md) | Building, testing, releasing and safety rules |
| [docs/decisions/](docs/decisions/README.md) | Decision records |
| [CONTRIBUTING.md](CONTRIBUTING.md) | How to contribute |

## Licence

[MIT](LICENSE). The reasoning is in [decision 0002](docs/decisions/0002-use-the-mit-licence.md).

This project is not affiliated with or endorsed by Microsoft.
