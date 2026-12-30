# 0029: Keep taskbar button switches in step with Windows, and hide Start per display

Status: Proposed, 2026-12-30. Changes how 0021 treats the main display.

## Context

Sashbar's switches for Search, Task View and Widgets only overrode one taskbar. Hiding Search in Sashbar left Windows' own setting on, and a change made in Windows did not show in Sashbar. Hiding the Start button applied to every display at once.

## Options

| Option | Verdict |
| --- | --- |
| The main display's switch is Windows' own setting; other displays follow it until one is chosen for them | Chosen. It matches icon position and combining |
| Keep overriding every display and copy changes to Windows | Rejected. Windows has one value, so displays could not differ |

## Decision

- A display with no choice of its own follows Windows.
- Changing a switch on the main display writes Windows' value. Other connected displays without a choice keep what they showed.
- Changing a switch on another display only overrides that taskbar, in either direction.
- The open settings window updates when Windows reports a setting change.
- Nothing is written until a switch is changed. **Reset to default** puts Windows' values back.
- If Windows refuses the write, Sashbar overrides the main taskbar as before.
- **Hide Start button** moves from All displays to each display's page. Windows has no setting for it, so nothing is written to Windows.
- An older config that hid Start everywhere still does, until a display's box is changed.
