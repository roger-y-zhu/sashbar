# Project tracker

This file is the source of truth for project status. Update it in the same change as the work it describes.

Last updated: 2026-12-29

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
| Width | Stable from 80 to 160 with labels, including when the bar is full | Passed at 80, 100 and 120, and at 200. Full bar tested at 100. At 80, "Search" wraps and the tray icons are slightly clipped. Since 2026-12-24 the tray stacks to fit: at 125% and 200% it is whole from 80 up, and at 48 the network and speaker icons each lose a few pixels on the right (known small flaw). The battery percentage is untested |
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

Both were tested on Windows 11 build 26300.10251 with three virtual displays at 125%. A monitor that is slow to wake was not tested. Both were removed on 2026-12-25 because they were not useful.

## 0.2.0

Tested on 2026-12-25 in a virtual machine on Windows build 26300 with two displays, using the build from `eea6068`:

- [x] Release check: scan and launch with Defender on
- [x] Auto-hide: 30 cycles in each of five display layouts, with nothing drawn on the neighbouring display in captures 60 to 140 ms apart
- [x] Clicks and scrolling reach the window under a hidden taskbar; size changes, turning auto-hide off and quitting while hidden
- [x] An older configuration with saved layouts loads and keeps its other settings

Not tested: real hardware, more than two displays and signing out.

## 1.0

Not released. Built since 0.2.0. Results are from a virtual machine.

| Feature | State |
| --- | --- |
| Lighter mouse shortcuts | On `main` |
| Auto-hide for each display ([0018](decisions/0018-auto-hide-per-display.md)) | On `main`. The remaining steps passed in the later test round |
| Floating taskbar ([0015](decisions/0015-float-the-taskbar-by-insetting-its-background.md)) | On `main`. Square when maximised, corner radius and side alignment were added afterwards. Not tested: the side alignment override on a second display, and the open-app marker inside a floating bar |
| New settings window ([0019](decisions/0019-settings-window.md)) | On `main` |
| Fit to items ([0020](decisions/0020-fit-the-taskbar-to-its-items.md)) | On `main`. Passed on 26100.1 at 100% |
| Icon position and buttons for each display ([0021](decisions/0021-set-icons-and-buttons-per-display.md)) | On `main`. Passed at 125% on two displays |
| Hide when maximised or per display ([0022](decisions/0022-hide-when-maximised-and-per-display.md)) | On `main`. Passed all 12 test steps |
| Height of top and bottom taskbars ([0023](decisions/0023-set-the-height-of-top-and-bottom-taskbars.md)) | On `main`. Passed on 26100.1435. Not tested: the network and volume flyout, battery, and the second display's show desktop corner, which did nothing |
| Blur and tint ([0024](decisions/0024-blur-and-tint-the-taskbar-background.md)) | On `main`. Passed 21 of 22 test steps |
| Tint with the Windows accent colour ([0026](decisions/0026-tint-with-the-windows-accent-colour.md)) | On `main`. Passed in light mode at 100% |
| Tint that follows a maximised window ([0027](decisions/0027-match-the-tint-to-a-maximised-window.md)) | On `main`. Passed at 100% on three virtual displays. Not tested: 125%, physical monitors |
| A keyboard shortcut for each settings control | On `main` |

Before release:

- [ ] Test the January 2027 Windows update
- [ ] Scan and launch the exact published file with Defender on
- [ ] Retake the screenshots

Not yet tested: real hardware, a real full-screen game, lock and unlock, sleep, touch, portrait and three displays with the new features, and the settings window with Narrator.

## Features

**MVP:** taskbar edge per monitor, side bar width, a small settings window for these and the related Windows settings, a tray icon, automatic start, backup and one-click restore.

**Not in the MVP:** floating bars, icon sizes, margins, ARM64, Windows 10, and Windows 11 builds without the native side taskbar.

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

Upgrading from 0.1.0 keeps the settings. This was tested by replacing the program files with Explorer stopped, and by running the 0.1.0 installer over itself to check that it closes Explorer. Later installers from `main` have been run in the virtual machine. See the Defender section below.

## Microsoft Defender on test builds

Microsoft Defender flags some builds of the installer and not others. All results below are from one test virtual machine on 24 and 25 December 2026, with engine 1.1.26110.10, definitions 1.467.151.0 unless a row says otherwise, cloud protection on and no exclusions. The history of `main` was rewritten on 25 December, so commit hashes here are the new ones. The CI runs still show the hashes from before.

| Source | CI run | Installer SHA-256 | Result |
| --- | --- | --- | --- |
| `847ee16` | 51592111630 | `0789fd505e7e297c7183f9562377b732613544ff88915a5c2c9178e6260e4764` | `Trojan:Win32/Bearfoos.A!ml`, on scan and at launch, repeatably |
| `847ee16`, rebuilt | 51595934856 | `b79b13f0445bca87b5f422cdc37c13b0ff18a92e832e7218d3f8bc02eb836da5` | Clean |
| `847ee16`, rebuilt again | 51596328406 | `abfb799c3b4b5d3d197163df5e1012a6de20f468353c87b2f7ddb79329167264` | Clean |
| `29299a5` | 51591944280 | `32798ee5d1dc23dae57a831ccd93dee94cf8db011bc46a4b63439e8ad4804f40` | Clean |
| `eb096a9` | 51590296313 | `e88aaddb87fb052eb409f0825c1fb6e4d70c8d1e46409344ed5c8ec58148b673` | Clean |
| `1fb3faf` | 51594818398 | `54de9554df926dada2fabdfdadaf93a8ee33b5f6e10ccba119d4373125df7023` | Clean |
| 0.1.0 release | | `e15308ff8c77bfd846db311bde82c4fcbd0d2c5eb05d68c35fbcacaee10e7081` | Clean |
| `d37f617` | 51599974724 | `21da53426c0476edf5d51b9e0d9f961dced27992be83ba8ae7ef46686136551e` | `Trojan:Win32/Bearfoos.A!ml` at launch; the on-demand scan found nothing |
| `2b250cb` | 51600610130 | `7361b1563e7f5b6522f9895b4b599014a69772af788aa24e438d3854c03555f4` | Clean on scan and launch |
| `50e9318` (0.2.0, not on main) | 51618120440 | `fe4f453b02e43225eea6cb1bbaeffea8640cd1efdc31f16584a280fa0e2b8bcc` | `Trojan:Win32/Bearfoos.A!ml` when the file was first read, 25 December, definitions 1.467.152.0; the on-demand scan just before found nothing |
| `d6209e7` (0.2.0 installer on top of `ea803f7`, both hashes from before the history rewrite) | 51647066804 | `73c2c1f3a4b7e19627514dc5c0e7e43b9963f91ce48ac91fa009a46bc8d9ba73` | `Trojan:Win32/Bearfoos.A!ml` on the on-demand scan, 25 December, definitions 1.467.152.0 |
| `34c25c5` (`feature/lighter-mouse`, not on main) | 51680762685 | `58eade4352822aef337250d3cfd60e48f5368e00ea3cdfde60fa4d49d5fe5eed` | `Trojan:Win32/Bearfoos.A!ml` on the on-demand scan and blocked at launch, 25 December, definitions 1.467.152.0; its mouse tests were skipped |

The `sashbar.exe` and `sashbar-hook.dll` inside the flagged `d6209e7` installer (same hashes as that CI run reported) were also tested on their own, marked as downloaded: both scanned clean and the program ran with no detection. Only the installer file was flagged. Their file properties show 0.2.0. `d6209e7` is no longer on any branch. The same changes are now in `99a9838`, on top of the rewritten history.

The same source gave one flagged and two clean installers, so the detection does not follow a code change. A clean on-demand scan is not enough, so a release candidate is both scanned and launched. The flagged file was not blocked when it was only copied. A browser download with SmartScreen has not been tested. Nothing has been submitted to Microsoft. The lasting fix is code signing.

Release rule: scan and launch the exact file to be published, with Defender on, current definitions and no exclusions. If it is flagged, stop. Do not rebuild until one passes.

## Resource usage

Each release gets a short check with `tools/measure_resources.ps1` that Sashbar is still light. The [resource usage page](RESOURCE-USAGE.md) gives the order of magnitude. The first measurement was on 2026-12-25, on b1c6ff0 in a virtual machine. Idle cost is about 2 MB and no measurable processor time. The optional window mouse shortcuts used up to 2.7% of one core while the pointer moved along the main taskbar. From reading the code, that cost is the UI Automation lookup that finds the button under the pointer before a click arrives. It is left as it is: it only runs while the pointer is over a taskbar, and throttling it could let a middle click fall through to Windows.

Seen on 2026-12-25 while taking pictures, at 1280 x 800 and 125% with centred buttons and eight of them: Windows kept normal icons on its own 160 px side taskbar and switched to small icons once Sashbar narrowed it to 100 or 120 px. With left-aligned buttons both kept normal icons. The likely cause is that the tray icons stack and take more height; this was not confirmed.

## Stability run

Main at fbd6868 on 2026-12-25, in a virtual machine on Windows build 26300.10251 with two displays at 125%. Side bar with custom width, see-through, auto-hide, clock and tray extras, and mouse shortcuts on. No crash or hang of Explorer or Sashbar was logged.

| Run | Sashbar | Explorer private memory and handles |
| --- | --- | --- |
| 25 minutes, Sashbar closed | Not running | About 41 MB, 2,350 to 2,500 |
| 65 minutes: windows, settings changes, Explorer restarts, Sashbar restarts, display removed and added five times | 3.0 to 3.3 MB, 228 to 261 handles, 25 to 31 GDI objects | 51 to 79 MB (one peak of 96), 2,360 to 2,770, restarted every 8 minutes |
| 34 minutes without restarts | 3.3 MB, 259 handles, 30 GDI objects, flat | Settled after about 10 minutes at 62 to 73 MB and about 2,700 |

The runs with and without Sashbar are not a like-for-like comparison, because only the Sashbar runs changed settings and used auto-hide. After exit the custom bars are gone, auto-hide stays as set, and the DLL stays loaded until Explorer restarts. `sashbar restore` put back auto-hide and the taskbar position. Not covered: lock and unlock, sleep, other Windows builds and scales, runs of more than about an hour.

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
