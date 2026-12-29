# 0024: Blur and tint the taskbar background

Status: Accepted, 2026-12-28. The blur approach passed a test build in a virtual machine at 100% scaling.

## Context

Windows gives no way to change the blur strength or colour of a taskbar.

## Decision

Each display gets two new controls beside **See-through**, both off by default. A **Blur** slider runs from Off to 60 and is saved as `"blur"`. A **Tint colour** list offers Windows default, the chosen colour, and Choose a colour. It is saved as `"colour":"#RRGGBB"`.

See-through sets how much shows through. Blur sets how blurred that is. Colour sets the colour of the bar. Blur is greyed out while See-through is Off.

With See-through Off, or while a maximised window is on that display with "Solid when a window is maximised" ticked, a chosen colour gives a solid bar of that colour. Otherwise the bar looks as normal. With blur and no chosen colour, the tint is dark or light to match the taskbar theme.

The DLL paints the XAML background rectangle `BackgroundFill` with a custom composition brush. The brush is a Gaussian blur of the backdrop, with the tint over it. It is applied as a XAML animation, so stopping it brings back Windows' own brush, theme changes included.

Two approaches were tried and dropped. XAML acrylic is refused by the taskbar. Blurring the host backdrop gave a flat colour.

## Consequences

- Like other custom looks, it needs a tested taskbar version.
- High contrast or TranslucentTB switches off see-through, blur and colour.
- Sashbar does not change what Windows does with transparency effects off or in battery saver. This is not yet checked.
