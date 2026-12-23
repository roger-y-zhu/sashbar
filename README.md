# Sashbar

A lightweight, open-source utility for customising the Windows 11 taskbar, with independent settings for each monitor.

> **Status: early prototype.** It can set the side bar's width and give each extra monitor its own taskbar edge from a small settings window, but this has only been tested in a virtual machine. There is nothing to install. See the [project tracker](docs/TRACKER.md).

## The problem

Windows lets you change some taskbar settings, but offers little control over size and little control per monitor. The setup this project is built around is:

- a narrow vertical taskbar on the left of the primary monitor
- a normal horizontal taskbar along the bottom of the second monitor
- on both, one labelled button per window, combined only when the taskbar is full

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
| [tests/](tests) | Automated tests |
| [docs/TRACKER.md](docs/TRACKER.md) | Phases, MVP scope, prototype gates and open questions |
| [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md) | Development environment, build status and safety rules |
| [docs/decisions/](docs/decisions/README.md) | Decision records |
| [CONTRIBUTING.md](CONTRIBUTING.md) | How to contribute |

## Licence

[MIT](LICENSE). The reasoning is in [decision 0002](docs/decisions/0002-use-the-mit-licence.md).

This project is not affiliated with or endorsed by Microsoft.
