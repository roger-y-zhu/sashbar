# 0001: Start private, under a provisional name

Status: Accepted, 2026-12-23. The name is superseded by [0005](0005-name-the-project-sashbar.md). The repository was made public on 2026-12-24.

## Context

The project needs version control from the start, but the name is not chosen and there is nothing to use yet. A repository can be renamed or made public later. Making it public is hard to take back, because others may have copied it.

## Decision

Use the descriptive placeholder `taskbar-utility` and keep the repository private.

## Consequences

- Avoid spreading the placeholder through code identifiers, file paths or stored settings before the final name is chosen.
- GitHub redirects old repository links after a rename, but the local folder and the README need updating by hand.
- Before going public, check the full Git history for private data, not only the latest files.
- Outside contributors cannot take part until the repository is public.
