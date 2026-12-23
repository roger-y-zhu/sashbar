# Contributing

The project is in its discovery phase, so the most useful contributions are bug reports about taskbar behaviour, feature ideas, and evidence that helps with the [open decisions](docs/decisions/README.md).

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

## Licensing

Contributions are accepted under the [MIT licence](LICENSE).

Only submit code you have the right to license this way. Do not copy code from projects under other licences without raising it first. Windhawk, ExplorerPatcher and TranslucentTB are GPL-licensed, so their code cannot be copied into this repository. Windhawk mods are licensed individually, so check each one.

## Keep private data out

Never commit secrets, personal information, machine-specific paths or settings, crash dumps or logs. Window titles in logs and screenshots can reveal private information, so check them before attaching them to an issue.
