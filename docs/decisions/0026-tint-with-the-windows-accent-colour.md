# 0026: Tint the taskbar with the Windows accent colour

Status: Accepted, 2026-12-29.

## Context

Windows can pick its accent colour from the desktop background. A tint saved as a fixed colour does not follow it.

## Decision

**Tint colour** also offers **Windows accent colour**, saved as `"colour":"accent"`. The app reads the colour with `UISettings` and passes it to the DLL like any chosen colour. It reads it again when Windows reports a settings change, and every five seconds in case the report is missed.

The accent colour is used as it is. Windows uses a darker shade when it colours its own taskbar.

## Consequences

- The DLL is unchanged.
- A colour set by hand in Windows is followed in the same way.
- A bright accent colour can make the taskbar's white or black icons harder to see.
- If the colour cannot be read, the bar looks as it does with Windows default.
