# Taskbar Utility (provisional name)

A lightweight, open-source utility for customising the Windows 11 taskbar, with independent settings for each monitor.

> **Status: discovery.** There is no application code and nothing to install yet. The language and architecture are still being researched. See the [project tracker](docs/TRACKER.md).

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
| [docs/TRACKER.md](docs/TRACKER.md) | Phases, current work and open questions |
| [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md) | Development environment, build status and safety rules |
| [docs/decisions/](docs/decisions/README.md) | Decision records |
| [CONTRIBUTING.md](CONTRIBUTING.md) | How to contribute |

Source and test directories will be added once the architecture is decided.

## Licence

[MIT](LICENSE). The reasoning is in [decision 0002](docs/decisions/0002-use-the-mit-licence.md).

This project is not affiliated with or endorsed by Microsoft.
