# 0014: Make taskbars see-through by fading their background

Status: Accepted, 2026-12-24.

## Context

Users want a see-through taskbar without running a second program. On the tested build each taskbar draws its background and top line as two rectangles, `BackgroundFill` and `BackgroundStroke`, under `Taskbar.TaskbarBackground`. The DLL already reaches that XAML tree.

## Options

| Option | Verdict |
| --- | --- |
| Lower the opacity of the two rectangles | Chosen. One number per rectangle, easy to put back, and Windows keeps choosing the colour for light and dark themes |
| Replace their brushes, for custom tints and blur | Rejected for now. The old brush has to be saved and can go stale after a theme change |
| Set the undocumented window composition attribute | Rejected. The XAML background covers it |
| Bundle or require TranslucentTB | Rejected. It is a second program and it is GPL-3.0 |

## Decision

Each display has a strength from 1 to 100 and an option to be solid while a window is maximised, chosen in a small **See-through...** dialog so the main window stays short enough for small screens. The app decides what each taskbar should look like and the DLL only applies a number. The app watches window events only while a solid-when-maximised option is in use. It stands down while TranslucentTB is running or high contrast is on. The rule in [0003](0003-language-and-architecture.md) still applies.

## How TranslucentTB was consulted

TranslucentTB is GPL-3.0 and Sashbar is not. A separate agent read its 2026.4 source and wrote a short plain-language description of its behaviour, with no code and no structure or names. The first test build was written before that reading. The rest was written from the description and Microsoft's documentation, without the author opening the source. A reviewer then compared the two for anything too close.

## Consequences

- No blur or custom colour.
- The element names are private to Windows. If they change, the taskbar simply stays as Windows draws it.

## Testing

Run in the virtual machine on build 26300.10251 with three displays at 125%. Passed: off leaves every taskbar as before; strengths 1, 50 and 100 on each display; solid while a window is maximised, after minimising it and on another virtual desktop; light and dark; high contrast; Restore, exit and ending the process all bring the background back; an Explorer restart reapplies it; a separate layout per set of displays; the dialog on a 1024x768 screen; and standing down while TranslucentTB 2026.4 portable runs, then applying again when it closes. Not run: 200% scaling, a slow-to-wake display, or the installer.
