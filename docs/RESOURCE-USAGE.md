# Resource usage

What Sashbar build ea803f7 costs with each setting turned on by itself. These figures are measured again for every release.

- Measured 2026-12-25 on a virtual machine (VirtualBox)
- Build from `main` at ea803f7. It is not a released version; its files still report 0.1.0.
- Windows build 26300.10251
- Displays: 2560x1600 at 125%; 1600x1200 at 125%
- Graphics: VirtualBox Graphics Adapter (WDDM), 4 logical processors
- Median of 3 rounds, each after restarting Explorer and waiting 30 seconds
- [Raw figures](resource-usage/ea803f7.csv)

## Reading the tables

- **Sashbar** is its own process. **Explorer** is the Windows process that draws the taskbar, where part of Sashbar also runs.
- Memory is private memory in MB. **Explorer change** compares with Windows alone, with the taskbar on the same edge.
- Explorer's memory varies between runs. With nothing changed it varied by 13.2 MB here, so a difference of that size or smaller may be chance.
- CPU is the share of one processor core. **DWM** is the Windows process that puts windows on screen.
- GPU is how busy each process kept its busiest graphics engine. It covers everything that process draws, including the work of Windows itself, so compare each row with its baseline.
- The graphics here were virtual (VirtualBox Graphics Adapter (WDDM)). The GPU figures describe this virtual machine only.
- In the mouse table, "Icons aligned left" and "Main display never combines" show low DWM and GPU readings, probably because the pointer crossed fewer buttons. This has not been checked, so do not read them as savings.
- Also in the mouse table, the memory baseline for the taskbar at the bottom (64.7 MB) looks high, which is why the rows compared with it read about 10 MB lower.
- This was a virtual machine. A real PC has not been measured.
- Each row uses one example value, and some rows combine two settings, as their names say. For the mouse shortcuts only pointer movement along the main taskbar is measured, not the clicks and scrolls that run them.
- Text in brackets says what the screen was doing during that measurement. Auto-hide rows are compared with a taskbar that is always shown.
- Not measured: starting at sign-in and separate layouts for each set of displays. They act when Sashbar starts or when displays change.

## Idle

| Setting | Sashbar MB | Sashbar CPU % | Explorer change MB | Explorer CPU % | DWM CPU % | GPU % (Sashbar, Explorer, DWM) |
| --- | --- | --- | --- | --- | --- | --- |
| Windows alone, taskbar at the bottom | - | - | baseline (52.5) | 0.10 | 0.00 | n/a, 0.0, 0.0 |
| Windows alone, taskbar on the left | - | - | baseline (41.3) | 0.00 | 0.00 | n/a, 0.0, 0.1 |
| Main display never combines (Windows setting) | - | - | +1.7 | 0.12 | 0.00 | n/a, 0.0, 0.1 |
| All other displays never combine (Windows setting) | - | - | +1.2 | 0.05 | 0.00 | n/a, 0.0, 0.1 |
| Windows shown only where open (Windows setting) | - | - | +3.0 | 0.05 | 0.10 | n/a, 0.0, 0.1 |
| Icons aligned left (Windows setting) | - | - | +2.2 | 0.05 | 0.00 | n/a, 0.0, 0.0 |
| Clock seconds (Windows setting) | - | - | +4.4 | 0.34 | 0.30 | n/a, 0.0, 3.5 |
| Sashbar running, everything off | 2.0 | 0.00 | +1.0 | 0.05 | 0.00 | 0.0, 0.0, 0.0 |
| Other display on the left | 2.0 | 0.00 | +1.9 | 0.21 | 0.00 | 0.0, 0.0, 0.0 |
| Other display on the left and width 100 | 2.0 | 0.00 | +1.6 | 0.00 | 0.00 | 0.0, 0.0, 0.0 |
| Side taskbar width 100 | 2.0 | 0.00 | -0.6 | 0.10 | 0.05 | 0.0, 0.0, 0.1 |
| Other display never combines | 2.0 | 0.05 | +1.7 | 0.05 | 0.00 | 0.0, 0.0, 0.1 |
| See-through 50% | 2.0 | 0.05 | -0.4 | 0.00 | 0.00 | 0.0, 0.0, 0.0 |
| Fully see-through | 2.1 | 0.05 | +3.0 | 0.10 | 0.00 | 0.0, 0.0, 0.0 |
| See-through 50%, solid behind a maximised window (no window maximised) | 2.1 | 0.10 | +1.7 | 0.00 | 0.00 | 0.0, 0.0, 0.0 |
| Auto-hide at the bottom (Windows setting) (hidden) | - | - | +1.8 | 0.05 | 0.00 | n/a, 0.0, 0.0 |
| Auto-hide on the left (hidden) | 2.1 | 0.00 | 0.0 | 0.05 | 0.00 | 0.0, 0.0, 0.0 |
| Compact clock | 2.0 | 0.00 | -0.4 | 0.05 | 0.00 | 0.0, 0.0, 0.0 |
| Weekday in the clock | 2.0 | 0.00 | +0.1 | 0.00 | 0.00 | 0.0, 0.0, 0.0 |
| Custom date format | 2.0 | 0.00 | +4.8 | 0.05 | 0.00 | 0.0, 0.0, 0.1 |
| Tighter tray icons | 2.0 | 0.00 | +3.8 | 0.05 | 0.00 | 0.0, 0.0, 0.1 |
| Hide the Start button | 2.0 | 0.00 | +1.7 | 0.05 | 0.05 | 0.0, 0.0, 0.1 |
| Scroll to change volume | 2.5 | 0.00 | +3.4 | 0.05 | 0.00 | 0.0, 0.0, 0.0 |
| Middle-click to close | 2.5 | 0.00 | -0.5 | 0.10 | 0.00 | 0.0, 0.0, 0.0 |
| Click to cycle grouped windows | 2.5 | 0.00 | +2.5 | 0.05 | 0.00 | 0.0, 0.0, 0.0 |
| Scroll to switch windows | 2.5 | 0.00 | +1.2 | 0.10 | 0.00 | 0.0, 0.0, 0.1 |
| Double-click to show desktop | 2.5 | 0.00 | +2.3 | 0.16 | 0.00 | 0.0, 0.0, 0.1 |

## While the mouse moves along the taskbar

| Setting | Sashbar MB | Sashbar CPU % | Explorer change MB | Explorer CPU % | DWM CPU % | GPU % (Sashbar, Explorer, DWM) |
| --- | --- | --- | --- | --- | --- | --- |
| Windows alone, taskbar at the bottom | - | - | baseline (64.7) | 4.25 | 6.88 | n/a, 0.1, 42.9 |
| Windows alone, taskbar on the left | - | - | baseline (41.2) | 4.76 | 6.11 | n/a, 0.2, 55.2 |
| Main display never combines (Windows setting) | - | - | -10.2 | 4.96 | 3.52 | n/a, 0.1, 16.4 |
| All other displays never combine (Windows setting) | - | - | -11.1 | 6.41 | 9.83 | n/a, 0.2, 52.9 |
| Windows shown only where open (Windows setting) | - | - | -9.1 | 4.14 | 8.38 | n/a, 0.2, 53.9 |
| Icons aligned left (Windows setting) | - | - | -10.3 | 1.75 | 1.03 | n/a, 0.0, 0.0 |
| Clock seconds (Windows setting) | - | - | -7.6 | 5.18 | 9.00 | n/a, 0.2, 55.1 |
| Sashbar running, everything off | 2.0 | 0.00 | -11.2 | 5.88 | 9.49 | 0.0, 0.2, 54.9 |
| Other display on the left | 2.0 | 0.00 | -10.3 | 5.31 | 9.18 | 0.0, 0.2, 51.7 |
| Other display on the left and width 100 | 2.0 | 0.00 | -7.1 | 4.54 | 8.45 | 0.0, 0.2, 50.6 |
| Side taskbar width 100 | 2.0 | 0.00 | -0.4 | 4.24 | 6.92 | 0.0, 0.2, 55.1 |
| Other display never combines | 2.0 | 0.00 | -10.7 | 5.16 | 8.15 | 0.0, 0.2, 52.8 |
| See-through 50% | 2.0 | 0.00 | -12.3 | 5.89 | 9.30 | 0.0, 0.2, 54.5 |
| Fully see-through | 2.1 | 0.10 | -9.2 | 5.57 | 8.03 | 0.0, 0.2, 55.1 |
| See-through 50%, solid behind a maximised window (no window maximised) | 2.1 | 0.41 | -10.5 | 5.98 | 9.38 | 0.0, 0.2, 53.6 |
| Auto-hide at the bottom (Windows setting) (revealed) | - | - | -10.6 | 5.90 | 9.51 | n/a, 0.2, 54.4 |
| Auto-hide on the left (revealed) | 2.1 | 0.00 | +0.1 | 4.64 | 7.53 | 0.0, 0.2, 54.9 |
| Compact clock | 2.0 | 0.00 | -0.2 | 4.73 | 8.37 | 0.0, 0.2, 54.7 |
| Weekday in the clock | 2.0 | 0.00 | -11.9 | 5.01 | 6.61 | 0.0, 0.2, 53.0 |
| Custom date format | 2.0 | 0.00 | -7.1 | 6.69 | 7.82 | 0.0, 0.2, 54.8 |
| Tighter tray icons | 2.0 | 0.00 | -8.3 | 4.75 | 8.67 | 0.0, 0.2, 54.3 |
| Hide the Start button | 2.0 | 0.00 | -10.6 | 5.16 | 7.33 | 0.0, 0.2, 55.4 |
| Scroll to change volume | 2.5 | 0.31 | -8.9 | 5.57 | 8.88 | 0.0, 0.2, 54.2 |
| Middle-click to close | 3.0 | 2.68 | -12.7 | 8.86 | 8.36 | 0.0, 0.2, 53.1 |
| Click to cycle grouped windows | 3.0 | 2.37 | -9.6 | 7.85 | 8.46 | 0.0, 0.2, 54.2 |
| Scroll to switch windows | 3.0 | 2.69 | -10.9 | 7.44 | 8.56 | 0.0, 0.2, 54.3 |
| Double-click to show desktop | 2.5 | 0.10 | -9.8 | 3.92 | 7.64 | 0.0, 0.2, 54.9 |

## While windows open and close

| Setting | Sashbar MB | Sashbar CPU % | Explorer change MB | Explorer CPU % | DWM CPU % | GPU % (Sashbar, Explorer, DWM) |
| --- | --- | --- | --- | --- | --- | --- |
| Windows alone, taskbar at the bottom | - | - | baseline (67.0) | 4.71 | 36.61 | n/a, 0.1, 77.9 |
| Windows alone, taskbar on the left | - | - | baseline (41.3) | 5.74 | 30.55 | n/a, 0.0, 77.9 |
| Main display never combines (Windows setting) | - | - | -11.7 | 8.67 | 33.11 | n/a, 0.1, 94.4 |
| All other displays never combine (Windows setting) | - | - | +1.5 | 9.11 | 47.73 | n/a, 0.1, 96.2 |
| Windows shown only where open (Windows setting) | - | - | +2.8 | 4.61 | 37.98 | n/a, 0.0, 77.3 |
| Icons aligned left (Windows setting) | - | - | -12.4 | 5.26 | 32.41 | n/a, 0.0, 77.9 |
| Clock seconds (Windows setting) | - | - | +3.5 | 4.13 | 37.52 | n/a, 0.1, 80.7 |
| Sashbar running, everything off | 2.0 | 0.00 | +0.1 | 6.27 | 45.38 | 0.0, 0.1, 78.4 |
| Other display on the left | 2.0 | 0.00 | -8.2 | 5.50 | 38.41 | 0.0, 0.1, 78.5 |
| Other display on the left and width 100 | 2.0 | 0.00 | +1.8 | 6.43 | 39.10 | 0.0, 0.0, 79.4 |
| Side taskbar width 100 | 2.0 | 0.00 | -0.3 | 5.79 | 31.70 | 0.0, 0.0, 75.8 |
| Other display never combines | 2.0 | 0.00 | -0.7 | 8.27 | 45.40 | 0.0, 0.1, 96.1 |
| See-through 50% | 2.0 | 0.20 | -1.2 | 6.39 | 38.99 | 0.0, 0.1, 78.1 |
| Fully see-through | 2.1 | 0.10 | +1.8 | 5.88 | 41.00 | 0.0, 0.1, 80.0 |
| See-through 50%, solid behind a maximised window (some windows maximised) | 2.1 | 2.05 | +1.1 | 6.35 | 41.90 | 0.0, 0.1, 78.4 |
| Auto-hide at the bottom (Windows setting) (hidden) | - | - | -0.7 | 4.92 | 37.32 | n/a, 0.0, 77.4 |
| Auto-hide on the left (hidden) | 2.1 | 0.00 | +0.3 | 4.31 | 30.54 | 0.0, 0.0, 74.4 |
| Compact clock | 2.0 | 0.00 | -0.1 | 5.80 | 29.78 | 0.0, 0.0, 75.0 |
| Weekday in the clock | 2.0 | 0.00 | -0.5 | 5.15 | 38.41 | 0.0, 0.0, 78.4 |
| Custom date format | 2.0 | 0.00 | +4.9 | 6.18 | 40.10 | 0.0, 0.1, 77.8 |
| Tighter tray icons | 2.0 | 0.00 | +4.0 | 7.23 | 41.12 | 0.0, 0.0, 78.5 |
| Hide the Start button | 2.0 | 0.00 | -12.4 | 5.31 | 32.67 | 0.0, 0.0, 76.8 |
| Scroll to change volume | 2.5 | 0.00 | +2.5 | 5.67 | 40.18 | 0.0, 0.1, 78.1 |
| Middle-click to close | 3.1 | 0.00 | 0.0 | 6.15 | 39.89 | 0.0, 0.1, 78.0 |
| Click to cycle grouped windows | 3.0 | 0.00 | -0.5 | 5.15 | 38.82 | 0.0, 0.0, 77.2 |
| Scroll to switch windows | 3.1 | 0.00 | +0.7 | 5.82 | 38.36 | 0.0, 0.1, 78.3 |
| Double-click to show desktop | 2.5 | 0.00 | +2.9 | 5.29 | 39.41 | 0.0, 0.1, 77.9 |

## Repeating the measurement

See [releasing](DEVELOPMENT.md#release).
