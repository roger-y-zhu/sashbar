# Project tracker

This file is the source of truth for project status. Update it in the same change as the work it describes.

Last updated: 2026-12-23

**Current phase: 4, MVP**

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

In a separate set of 10 restarts, one check found both bars still 48 pixels wide 22 seconds after the restart. Slowing the virtual machine to 12% processor speed produced the same reading and showed a defect: the app stopped trying after 10 seconds, or at the first unanswered message, while Explorer was still starting. It now keeps trying for at least two minutes. Four of four slowed restarts then ended correctly, the slowest after 60 seconds. The original event was not recorded in enough detail to prove that it had the same cause. The 50-restart gate was run before this fix and has not been repeated.

Windows delays startup apps. In the three rounds, the app started 46 to 100 seconds after Explorer, and the normal Windows layout was visible until then.

Not tested: top and right edges, a changed width on a secondary bar, other display scales than 100% and 125%, and changing Windows' taskbar settings while the app is active.

## Phase 4: MVP

- [ ] Implement the highest-value reliable features
- [ ] Build a simple settings interface
- [x] Add automatic startup, as a command until the settings window exists
- [ ] Shorten the time before the layout applies after signing in
- [ ] Add configuration backup and rollback
- [ ] Test on different display configurations

## Phase 5: Public release

- [ ] Finish the README, with screenshots and demonstrations
- [ ] Write install and uninstall instructions
- [ ] Document known limitations and Windows compatibility
- [ ] Set up GitHub Releases
- [ ] Make the repository public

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

## Open questions

| Question | Recorded in |
| --- | --- |
| Can the main taskbar's edge be overridden too, or should the settings window change Windows' own setting? | [Decision 0003](decisions/0003-language-and-architecture.md) |
