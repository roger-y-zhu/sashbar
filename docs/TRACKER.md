# Project tracker

This file is the source of truth for project status. Update it in the same change as the work it describes.

Last updated: 2026-12-24

**Current phase: 5, public release**

## Phase 1: Discovery

- [x] Research the Windows taskbar architecture and available APIs
- [x] Evaluate existing projects
- [x] Compare languages and architectures
- [x] Establish technical feasibility and the biggest risks, on paper

## Phase 2: Product definition

- [x] Create the repository, licence and contributor documentation
- [x] Choose the project name
- [x] Accept the language and architecture decision
- [x] Define the MVP
- [x] Design the configuration model
- [x] Identify which features need code inside Explorer

## Phase 3: Prototype

- [x] Set up the build and automated tests
- [x] Detect monitors and taskbars, checked on a real two-monitor PC
- [x] Load, validate and save per-monitor configuration
- [x] Control the side bar's width
- [x] Set up a disposable Windows 11 virtual machine with two monitors
- [x] Implement the taskbar edge per monitor, for monitors other than the main one
- [x] Pass the prototype gates below

### Prototype gates

Run these only in a disposable virtual machine. Results are from 2026-12-23, on one virtual machine with two 1280x800 monitors and one `Taskbar.dll` build.

| Gate | Pass mark | Result |
| --- | --- | --- |
| Position | Left on one monitor and bottom on the other, after sign-out and monitor reconnect | Passed, including 3 of 3 rounds of sign out, restart and automatic sign-in. Signing back in without a restart is untested |
| Width | Stable from 80 to 160 with labels, including when the bar is full | Passed at 80, 100 and 120, and at 200. Full bar tested at 100. At 80, "Search" wraps and the tray icons are slightly clipped |
| Recovery | 50 forced Explorer restarts with no crash loop | Passed, 50 of 50 with no crash |
| Restore | Turning it off, or killing the app, returns the original layout | Passed |
| Unknown build | An unrecognised `Taskbar.dll` leaves the normal taskbar untouched | Passed, simulated by removing the build from the tested list |
| Resources | App under 10 MB of private memory, with no measurable CPU use when idle | Passed, 1.6 MB and no CPU time over 30 seconds |

In a separate set of 10 restarts, one check found both bars still 48 pixels wide 22 seconds after the restart. Slowing the virtual machine to 12% processor speed produced the same reading and showed a defect: the app stopped trying after 10 seconds, or at the first unanswered message, while Explorer was still starting. It now keeps trying for at least two minutes. Four of four slowed restarts then ended correctly, the slowest after 60 seconds. The original event was not recorded in enough detail to prove that it had the same cause. The 50-restart gate was repeated after this fix and passed, 50 of 50 with no crash.

## Phase 4: MVP

- [x] Implement the highest-value reliable features
- [x] Build a settings window for each monitor's edge and side bar width
- [x] Add the related Windows settings to it
- [x] Add a tray icon
- [x] Add automatic startup
- [x] Shorten the time before the layout applies after signing in
- [x] Add configuration backup and rollback
- [x] Test on different display configurations, in a virtual machine
- [ ] Test on everyday PCs

### MVP test results

From 2026-12-24, in the same virtual machine as the prototype gates.

| Area | Result |
| --- | --- |
| Automatic start | Passed, 3 of 3 restarts. The app started 2 to 8 seconds before Explorer ([decision 0006](decisions/0006-start-with-a-sign-in-task.md)) |
| Settings window | Passed by keyboard: all four edges and a changed width on the second monitor, a rejected width, turning it off and on, and a damaged settings file |
| Tray icon | Passed: opening settings, the menu, exit restoring the normal taskbar, and returning after an Explorer restart |
| Windows settings | Passed: changing position, combining and "Show windows on", restoring originals including an absent one, and 8 changes of Windows' own position while active |
| Displays | Passed with three monitors in mixed layouts, 100% to 200% scaling, mixed scaling, portrait, and changing the main display. This found and fixed two defects: bars sharing one width, and a bar losing its width after the main display changed |
| Resources | 1.9 MB of private memory and no measurable processor time over 40 seconds, measured twice |
| Redesigned settings window ([decision 0009](decisions/0009-apply-settings-straight-away.md)) | Passed: changes applying at once, a rejected width, restoring and undoing it, names and status exposed to screen readers, a damaged settings file, a display changing size while the window is open, the tray menu, and the warning after Explorer closes twice |
| Installer | Passed, silently and by hand: install, upgrade while active, reinstall, and uninstall while active. Uninstalling restored the taskbar without restarting Explorer |

The virtual machine sometimes hangs while restarting. It did so in 1 of 6 restarts with Sashbar and 1 of 6 without it, which is too few to compare the rates.

On 2026-12-24 the released 0.1.0 installer was tried on one everyday PC with two monitors, one of them portrait, at 125% and 100% scaling. Installing, a narrow left taskbar with a separate bottom one, labels on both, exiting and reopening all worked without Explorer restarting. Sashbar used about 2.5 MB of private memory and no measurable processor time over 30 seconds. A first attempt, installed from inside another packaged app, kept its settings in that app's private registry copy, so Explorer ignored the combining setting. Installing normally fixed it.

Not tested: long-term use and restarting on a physical PC, signing out and back in without a restart, connecting a monitor while the settings window is open, the redesigned window with a real screen reader or on an unsupported Windows build, and a hidden side bar reappearing when pointed at. Known limitations are in the [user guide](USER-GUIDE.md#known-limitations).

On 2026-12-24 the build table change was checked on Windows 11 26300.10251 (`Taskbar.dll` 786A3A16) with three monitors at 125%: each main edge with the others at the bottom, an Explorer restart, exit, a forced stop and starting again all behaved as before, with no crash. The five added builds (10.0.26100.9444, 9549, 9711, 9974 and 10068) are untested and stay switched off.

## Phase 5: Public release

- [x] Finish the README, with screenshots
- [x] Write install and uninstall instructions
- [x] Document known limitations and Windows compatibility
- [x] Build the installer automatically
- [x] Publish 0.1.0 as a pre-release
- [x] Make the repository public

## After 0.1.0

- [x] One-click layouts: all four layouts and Undo, on the main and on another display
- [x] Layouts for each set of displays: a display disconnected and reconnected, separate main taskbar positions, Restore, and turning the option off ([decision 0010](decisions/0010-layouts-per-display-setup.md))

Both were tested on Windows 11 build 26300.10251 with three virtual displays at 125%. A monitor that is slow to wake was not tested.

## Features

**MVP:** taskbar edge per monitor, side bar width, a small settings window for these and the related Windows settings, a tray icon, automatic start, backup and one-click restore.

**Not in the MVP:** floating bars, auto-hide on side bars, icon sizes, margins, ARM64, Windows 10, and Windows 11 builds without the native side taskbar.

The full list of ideas is below. Listing a feature here does not commit the project to it.

| Area | Candidates |
| --- | --- |
| Target setup | Narrow vertical taskbar on one monitor, horizontal on another, uncombined labelled buttons on both |
| Dimensions | Position, width, height, margins, spacing, icon size, taskbar size, alignment, padding, button size |
| Buttons | Combine always, when full or never; labels; window titles; badges; flashing; multiple windows per app |
| Visibility | Auto-hide and show or hide, per monitor |
| Multi-monitor | Buttons on all taskbars, on the main taskbar and the window's own, or only on the window's own |
| Floating taskbar | A compact bar with configurable position, size and margins |

**After 0.1.0:** separate combining for each display other than the main one. Tested on Windows 11 build 26300.10251 in a virtual machine with three monitors (main 1920x1200 on the left, then 1920x1200 and 1280x800) at 125% scaling:

- [x] Each other display takes its own choice, including buttons already open
- [x] "Same as other displays", turning Sashbar off and exiting all return to the Windows setting
- [x] The choices survive changing the Windows setting, an Explorer restart and reconnecting a display
- [x] A display with its own edge and its own combining keeps both
- [x] Positions per display still work, because the code that intercepts them moved

Upgrading from 0.1.0 keeps the settings. This was tested by replacing the program files with Explorer stopped, and by running the 0.1.0 installer over itself to check that it closes Explorer. The new installer itself has not been run: Microsoft Defender in the virtual machine quarantined the one built from this change as `Trojan:Win32/Bearfoos.A!ml`. No release goes out while its installer is flagged.

## Resource usage per setting

`tools/measure_resources.ps1` measures memory, processor and graphics use for each setting and writes [resource usage](RESOURCE-USAGE.md). It is part of every release. It has not been run on Windows yet.

## Optional extras

All are off by default. Tested in a virtual machine on Windows build 26300.10251 with three displays. Not tested: 200% scaling and the new installer.

| Extra | How it works |
| --- | --- |
| Compact clock, weekday, custom date format | The DLL changes the clock's text and size |
| Seconds | Windows' own `ShowSecondsInSystemClock` setting |
| Tighter tray icons | The DLL narrows each notification icon on top and bottom taskbars |
| Hide the Start button | The DLL hides the button. The Windows key still opens Start |
| Turn off hover previews | Not built. Current Windows builds ignore the old registry delay, and replacing the preview code inside Explorer is untested |

## Open questions

None.
