# 0009: Apply settings straight away

Status: Accepted, 2026-12-24

## Context

The settings window had a **Save** button, so closing it could lose changes, and nothing showed whether a change had worked. Its layout was checked against [Nielsen Norman Group's usability heuristics](https://www.nngroup.com/articles/ten-usability-heuristics/), [Microsoft's guidance for app settings](https://learn.microsoft.com/en-us/windows/apps/design/app-settings/guidelines-for-app-settings) and [WCAG 2.2](https://www.w3.org/WAI/WCAG22/quickref/).

## Decision

- Apply each change at once, without a **Save** button. Apply a typed width on Enter or when leaving the box, so that half-typed numbers never reach the taskbar.
- Offer **Undo restore** after **Restore original taskbar**, instead of asking for confirmation first.
- Show the current state in the window and in the tray icon's tooltip, and announce it to screen readers. Send one notification if the custom layout stops while the window is closed.
- Turn off controls that have no effect in the current state.
- Say in each error what was wrong, what happened to the setting and what to do next. Keep a copy of a settings file that cannot be read.

## Consequences

- A mistake shows on the taskbar immediately, and is undone by changing the setting back.
- **Undo restore** lasts only while the window is open.
- New settings must also apply at once and be covered by **Restore original taskbar**.
