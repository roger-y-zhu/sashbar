# Project tracker

This file is the source of truth for project status. Update it in the same change as the work it describes.

Last updated: 2026-12-23

**Current phase: 3, prototype**

## Phase 1: Discovery

- [x] Research the Windows taskbar architecture and available APIs
- [x] Evaluate existing projects
- [x] Compare languages and architectures
- [x] Establish technical feasibility and the biggest risks, on paper

## Phase 2: Product definition

- [x] Create the repository, licence and contributor documentation
- [ ] Choose the project name
- [x] Accept the language and architecture decision
- [x] Define the MVP
- [x] Design the configuration model
- [x] Identify which features need code inside Explorer

## Phase 3: Prototype

- [x] Set up the build and automated tests
- [x] Detect monitors and taskbars, checked on a real two-monitor PC
- [x] Load, validate and save per-monitor configuration
- [x] Write the DLL with width control, not yet run inside Explorer
- [ ] Set up a disposable Windows 11 virtual machine with two monitors
- [ ] Implement the taskbar edge per monitor
- [ ] Pass the prototype gates below

### Prototype gates

Run these only in a disposable virtual machine. All are untested.

| Gate | Pass mark |
| --- | --- |
| Position | Left on one monitor and bottom on the other, after sign-out and monitor reconnect |
| Width | Stable from 80 to 160 with labels, including when the bar is full |
| Recovery | 50 forced Explorer restarts with no crash loop |
| Restore | Turning it off, or killing the app, returns the original layout |
| Unknown build | An unrecognised `Taskbar.dll` leaves the normal taskbar untouched |
| Resources | App under 10 MB of private memory, with no measurable CPU use when idle |

## Phase 4: MVP

- [ ] Implement the highest-value reliable features
- [ ] Build a simple settings interface
- [ ] Add automatic startup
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
| Can the taskbar edge be set per monitor without private functions? | [Decision 0003](decisions/0003-language-and-architecture.md) |
| Do the taskbar contents follow a changed width? | [Decision 0003](decisions/0003-language-and-architecture.md) |
| What is the final name? | A new decision record, once chosen |
