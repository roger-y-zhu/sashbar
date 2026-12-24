# 0016: Rely on Windows Update for the movable taskbar

Status: Accepted, 2026-12-24

## Context

Sashbar puts taskbars on the top or sides by using Windows 11's own movable taskbar. Some PCs do not have it yet: Settings shows no **Taskbar position** option and Windows ignores the position value. This was seen in one virtual machine on build 26300.9457 (`Taskbar.dll` 10.0.26100.9444).

### Who has it

- Microsoft added it in [KB5120998](https://support.microsoft.com/en-us/servicing/os/windows-11/2026/08/kb5120998-windows-11-24h2-25h2-update) (27 August 2026, optional preview) for 24H2 and 25H2, as a gradual rollout. It reached the security updates from [8 September](https://support.microsoft.com/en-us/servicing/os/windows-11/2026/09/kb5124008-windows-11-24h2-25h2-security-update). Gradual rollout means two PCs on the same build can differ.
- [26H2 lists it](https://learn.microsoft.com/en-us/windows/whats-new/whats-new-windows-11-version-26h2) among its taskbar options. Press reports say installing 26H2 does not by itself guarantee it.
- Microsoft has published no completion date and no share of PCs. No later update page that was checked announces that the rollout has finished.
- 23H2 and older do not get it. Upgrading to a current version is the route, where the hardware allows.
- There is no official switch. Microsoft's design lead is [reported](https://www.windowslatest.com/2026/09/19/microsofts-research-boss-reveals-why-windows-11-features-dont-show-up-and-his-fix-half-works/) to recommend "Get the latest updates as soon as they're available", which raises a PC's priority without enabling anything at once.
- One test machine on build 26300.9457, with "Get the latest updates" off, had the option after a single ordinary update through Windows Update. This shows that updating can bring it, not that it does on every PC.

### Custom widths

[Winbindex](https://winbindex.m417z.com/) shows that the 8, 10 and 11 December 2026 updates for 24H2 to 26H2 all carry `Taskbar.dll` 10.0.26100.10248, the tested one. A PC on those versions with current updates is therefore covered. 24H2 Home and Pro no longer receive updates, so they stay on an older, untested build until they move to 25H2 or 26H2. 26H1 is not supported.

Coverage ends for updated PCs whenever an update changes `Taskbar.dll`, which most monthly updates have done since August.

### What works without the movable taskbar

On a tested `Taskbar.dll`: separate combining per display, and everything else that stays at the bottom, including the Windows settings and bottom layouts. The extras and mouse shortcuts also work there. Side and top positions do not work, and side widths are useless without a side bar.

## Options

| Option | What works on top and sides | Risk | Size |
| --- | --- | --- | --- |
| Tell people and point them to Windows Update | Everything Microsoft provides, once their PC gets it | None added | Small |
| Switch on the hidden Windows feature, system-wide (as ViVeTool does) | The same as Microsoft's, at whatever state their build has | Undocumented, needs administrator rights, may behave differently or stop working after an update | Small to medium, plus testing per build |
| Switch it on inside Explorer only, from Sashbar's DLL | Probably the same. Not proven | As above, plus more private details per build | Unknown until tried |
| Move the native taskbar with our own code | Each of Start, flyouts, the tray and thumbnails needs separate work | High chance of Explorer crashes and of breaking monthly | Very large |
| Draw our own bar with the [AppBar API](https://learn.microsoft.com/en-us/windows/desktop/api/Shellapi/nf-shellapi-shappbarmessage) | Window buttons on any edge of any display. No supported way to show other apps' tray icons. Start and flyouts stay where Windows puts them | Little risk to Explorer; hiding the native bar reliably is its own problem | Very large: a second product |

Testing for the middle three needs a virtual machine per supported build, covering each edge, several displays, Start, flyouts, tray, thumbnails, restarts and undo.

## Decision

1. Do not build a way to move the taskbar on PCs that Microsoft has not reached, and do not turn on hidden Windows features. The owner chose this on 2026-12-24, after considering a switch for the hidden feature, as simpler and safer.
2. Say so plainly in the app and tell people to install the latest updates in Windows Update.
3. Spend the effort on supporting each new `Taskbar.dll` quickly, keeping the rule that untested builds are left alone.
4. Look again in March 2027 if people still report PCs without the option.

## Consequences

- People who cannot or will not update, and PCs the rollout has not reached, go without side and top positions. Nobody can say how many there are.
- Each monthly update that changes `Taskbar.dll` needs a test run and a release. Until then, updated PCs lose custom widths.
- Sashbar has no update notice, so people have to fetch each new release themselves. Publishing to winget would ease that.
