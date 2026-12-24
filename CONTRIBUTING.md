# Contributing

The project is an early preview. The [tracker](docs/TRACKER.md) shows what is needed next, and the [decision records](docs/decisions/README.md) explain the design.

## Principles

- **Lightweight:** minimal background resource use, with no unnecessary services or processes.
- **Native-feeling:** fits in with Windows and does not replace the desktop environment.
- **Reliable:** Windows updates and Explorer restarts should not routinely break it.
- **Configurable:** independent settings per monitor, with sensible defaults.
- **Reversible:** turning it off returns you to the normal Windows taskbar.
- **Accessible:** a simple settings window, with no registry or config file editing required.

A small set of features that work reliably is preferred over a long list that breaks.

## Before you start

- Check the [tracker](docs/TRACKER.md) and existing issues.
- Open an issue before starting a large change, so the approach can be agreed first.
- Read the safety rules in [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md).

## Making a change

1. Create a branch from `main`.
2. Keep commits small and focused, and explain why in the message.
3. Test the change. A successful build does not show that a taskbar feature works, so say which Windows build and monitor layout you tested on.
4. Update the documentation the change affects.
5. Open a pull request that describes the change and how you tested it.

Record any choice that is costly to reverse as a [decision record](docs/decisions/README.md).

## Code style

- Write code that explains itself through names and structure. Add a comment only when it is truly essential, because comments go stale. Put design reasons in the decision records.
- Match the existing formatting. The build treats warnings as errors.
- Keep the DLL in `src/hook` small, and put anything that can be tested outside Explorer in `src/core`.

## Licensing

Contributions are accepted under the [PolyForm Noncommercial License 1.0.0](LICENSE).

Only submit code you have the right to license this way. Do not copy code from projects under other licences without raising it first. Windhawk, ExplorerPatcher and TranslucentTB are GPL-licensed, so their code cannot be copied into this repository. Windhawk mods are licensed individually, so check each one.

## Keep private data out

Never commit secrets, personal information, machine-specific paths or settings, crash dumps or logs. Window titles in logs and screenshots can reveal private information, so check them before attaching them to an issue.
