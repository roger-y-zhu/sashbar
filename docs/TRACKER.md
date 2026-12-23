# Project tracker

This file is the source of truth for project status. Update it in the same change as the work it describes.

Last updated: 2026-12-23

**Current phase: 1, discovery**

## Phase 1: Discovery

- [ ] Research the Windows taskbar architecture and available APIs
- [ ] Evaluate existing projects
- [ ] Compare languages and architectures
- [ ] Establish technical feasibility and the biggest risks

## Phase 2: Product definition

- [x] Create the repository, licence and contributor documentation
- [ ] Choose the project name
- [ ] Accept the language and architecture decision
- [ ] Define the MVP
- [ ] Design the configuration model
- [ ] Identify which features need undocumented integration

## Phase 3: Prototype

- [ ] Build a minimal prototype that customises a real taskbar
- [ ] Verify monitor detection and per-monitor configuration
- [ ] Measure resource use
- [ ] Test Explorer restarts and recovery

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

## Features to assess

Feasibility is unknown until Phase 1 is complete. Listing a feature here does not commit the project to it.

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
| Which language and architecture? | [Decision 0003](decisions/0003-language-and-architecture.md) |
| What is the final name? | A new decision record, once chosen |
