# 0028: Animate changes to the taskbar look

Status: Proposed, 2026-12-30.

## Context

The bar jumped from one look to the next when a window was maximised or restored, or when the matched tint changed colour.

## Decision

The DLL eases tint colour, background opacity, floating margin, corner radius, fitted length and the shifts of icons, tray and open-app markers from the value on screen to the new one over 167 ms. A change that arrives mid-way starts from where the bar is. When a look ends, the values ease back to Windows' own before they are released. A shift on an element not held before also eases in; other properties of a new element snap unless the display's look has just changed. A blurred bar turning solid keeps its blur brush under the opaque colour so the fade stays blurred.

It follows Windows' **Animation effects** setting and adds no setting of its own. It draws on XAML's per-frame `CompositionTarget::Rendering` event, subscribed only while something is moving.

## Consequences

- A still bar costs nothing extra.
- A colour change is complete 167 ms later than before, and starts as soon as before.
- Start button, tray layout, widths and heights still change at once.
- Icon moves that Windows makes itself are unaffected.
