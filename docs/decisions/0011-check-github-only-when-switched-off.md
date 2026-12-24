# 0011: Check GitHub for a fix only when features are switched off

Status: Accepted, 2026-12-24

## Context

A Windows update can replace the taskbar component, which switches off custom widths until a new release supports it. People need to know that this happened and when a fix exists.

## Decision

Sashbar makes a network request only while it wants to change a taskbar it does not support. It then reads the public list of releases from GitHub when it starts and about once a day after that. After a failed request it waits 15 minutes, then doubles the wait each time, up to a day. A newer release counts as a fix only if its notes contain a line that is only `Taskbar build: <identity>`, optionally as a list item, for the installed component. Sashbar links to the release page and never downloads or installs anything itself.

## Consequences

- Most people's copies never use the network.
- Releases must include the lines printed by `sashbar builds`. A release without them is not announced.
- The repository name and release notes format are now relied on by installed copies.
- 0.1.0 has no check, so its users hear about new versions only from GitHub.
