# 0008: Use a per-user installer

Status: Accepted, 2026-12-24

## Context

Uninstalling has to undo more than files: the sign-in task, the changed Windows settings, and a DLL that Explorer keeps loaded. A zip file would leave those steps to the user.

## Decision

Use Inno Setup to build one installer. It installs for the current user, in `%LOCALAPPDATA%\Programs\Sashbar`, without administrator rights. GitHub Actions builds it, where Inno Setup is already available. Releases are published by hand from that build after it has been tested.

- **Upgrading** closes the app. If Explorer still holds the DLL, Windows closes and restarts Explorer.
- **Choosing the folder**: a first install offers the folder page, with `%LOCALAPPDATA%\Programs\Sashbar` filled in. The installer refuses network and removable drives and folders it cannot write to. Upgrades keep the existing folder and skip the page.
- **Uninstalling** closes the app, runs `sashbar restore`, and renames a loaded DLL inside the install folder so that Explorer does not need to restart. A per-user `RunOnce` entry deletes that renamed file at the next sign-in. The folder itself may be left empty.

## Consequences

- The settings file is kept after uninstalling, so reinstalling keeps the user's layout.
- The installer is unsigned, so Windows warns about it. Signing needs a certificate and can be added later.
- After uninstalling, Explorer keeps the old DLL until the user signs out. A different version installed in the same session may meet that old DLL, so a change to `src/hook/protocol.h` must also change `kStateName`.
