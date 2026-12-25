# Development

## Repository layout

| Path | Contents |
| --- | --- |
| [src/core/](../src/core) | Configuration, monitor detection and safety checks |
| [src/hook/](../src/hook) | The DLL that runs inside Explorer |
| [src/app/](../src/app) | Tray icon, settings window and command line |
| [installer/](../installer) | Installer script |
| [tests/](../tests) | Automated tests |
| [TRACKER.md](TRACKER.md) | Phases, test results and open questions |
| [DEVELOPMENT.md](DEVELOPMENT.md) | Building, testing, releasing and safety rules |
| [decisions/](decisions/README.md) | Decision records |
| [CONTRIBUTING.md](../CONTRIBUTING.md) | How to contribute |

## Environment

- 64-bit Windows 11
- Git
- Visual Studio 2022 or its Build Tools, with the "Desktop development with C++" workload. This includes the compiler, the Windows SDK and CMake.

## Build and test

Run these in an "x64 Native Tools Command Prompt for VS 2022":

```powershell
cmake --preset default
cmake --build --preset debug
ctest --preset debug
```

Use `release` in place of `debug` for an optimised build. Output goes to `build`.

If CMake cannot find Visual Studio, use Ninja from the same prompt: `cmake --preset default -G "Ninja Multi-Config"`.

## Run a development build

**Changing a setting in the app and `attach` both load the DLL into Explorer. Test changes only in a disposable virtual machine.**

| Command | Effect |
| --- | --- |
| `sashbar` | Starts the tray icon and opens the settings window. If the app is already running, it opens that copy's window. |
| `sashbar diagnose` | Prints monitors, taskbars and the `Taskbar.dll` build. Read-only. |
| `sashbar diagnose buttons` | Prints each taskbar's accessibility elements, which the mouse shortcuts rely on. Read-only. The output includes window titles. |
| `sashbar check config.json` | Validates a [configuration file](decisions/0004-configuration-format.md). Read-only. |
| `sashbar attach config.json` | Starts the tray icon and applies this file, without opening the settings window. |
| `sashbar startup on config.json` | Runs `attach` with this file at every sign-in. |
| `sashbar startup off` | Stops that |
| `sashbar restore` | Puts back the original Windows taskbar settings and stops automatic start. It does not close a running app, but turns custom widths, positions, combining and extras off in it. It also clears the saved auto-hide choice. If separate layouts per display set are on, it also turns custom widths and positions off, so that connecting a display does not undo the restore. |

The settings window stores its file in `%LOCALAPPDATA%\Sashbar\config.json`. If you edit it by hand, restart the app. The original Windows settings are saved in the registry under `HKCU\Software\Sashbar\Original`.

The app leaves the taskbar alone on any `Taskbar.dll` build that has no tested entry in `src/core/taskbar_layout.cpp`. Each entry holds the private offsets of one build.

Windows 11 24H2, 25H2 and 26H2 share one `Taskbar.dll` per monthly update, so each update is a new build. Entries start with 10.0.26100.9444 (September 2026), the first of those updates with the movable taskbar. 26H1 (10.0.28000) is left out because it ships only on new hardware and we have nothing to test it on. Versions before 24H2 have no movable taskbar. The optional preview 10.0.26100.9818 (October 2026) is left out because 9974 replaced it.

To add a build, install Python, LLVM and the packages in `tools/requirements.txt`, then download it with Microsoft's public symbols and print its entry:

```powershell
python tools/taskbar_build.py fetch 10.0.26100.9974 ..\builds\9974
python tools/taskbar_build.py layout ..\builds\9974
python tools/taskbar_build.py compare ..\builds\tested ..\builds\9974
```

`layout` reads the offsets from the build's code and stops if the code no longer has the expected shape. The task list's model offset is the exception: it is fixed, and only the members around it are checked. `compare` shows what else changed in the functions Sashbar relies on, compared with a tested build. Neither one shows that a build works.

Paste the entry into the table, where `tested` is `false`. Configure with `-DSASHBAR_CANDIDATE_BUILDS=ON`, or run the Build workflow with "candidates" ticked, to also run on untested entries. Run that only inside a virtual machine, and do not release it. Set `tested` to `true` once the build passes the [prototype gates](TRACKER.md).

## Build the installer

Install [Inno Setup 6](https://jrsoftware.org/isinfo.php), build `release`, then run `iscc installer/sashbar.iss`. The result is in `build/installer`. GitHub Actions does the same on every push to `main` or a work branch and keeps the installer as the `sashbar-setup` artifact.

## Release

1. Set the version in `CMakeLists.txt`. If `src/hook/protocol.h` changed, also change `kStateName` in it.
2. Merge to `main` and download the `sashbar-zip` artifact from that build. It holds the file to release.
3. In a virtual machine, test the zip as downloaded: extracting and running it, upgrading from the previous release, the layout, and removing it.
4. In the same virtual machine, with the build extracted, run a short check that Sashbar is still light: `powershell -ExecutionPolicy Bypass -File tools\measure_resources.ps1 -Sashbar <folder>\sashbar.exe -Rounds 1 -Only "Sashbar running, everything off", "Middle-click to close" -Page "$env:TEMP\resource-usage.md" -DataFolder "$env:TEMP"`. Add any new setting in this release to `-Only`; its name is in `Get-Scenarios` in the script. The check changes taskbar settings and restarts Explorer, and it puts the settings back at the end, so leave the machine alone while it runs. If the figures are clearly above those on the [resource usage page](RESOURCE-USAGE.md), look into it before release. The short check writes to the temporary folder, so the page is not changed.
5. Check the zip with `gh attestation verify <file> --repo roger-y-zhu/sashbar`, then publish that same file and its `SHA256SUMS.txt` with `gh release create`, with no installer beside it. Put the [upgrade](USER-GUIDE.md#upgrade) and [removal](USER-GUIDE.md#turn-it-off-or-remove-it) steps in the release notes. Mark it as a pre-release until the project leaves preview.

## Safety rules

Code that touches the taskbar can leave a desktop hard to use, so:

- Never change a contributor's or user's taskbar settings, registry or Explorer process without telling them first.
- Run anything that loads into Explorer in a virtual machine before running it on a daily-use PC.
- Every change to system state needs a tested way to undo it, including after a crash.
- Document how to recover manually before asking anyone else to run a change.
- Do not publish experimental work as a stable release.

## Manual recovery

1. Right-click the tray icon and choose "Exit and turn off custom widths, positions and combining", or end `sashbar.exe` in Task Manager. The DLL then undoes its changes by itself.
2. If the taskbar is still wrong, restart "Windows Explorer" in Task Manager, or sign out and back in. The DLL does not reload without the app.
3. To put back the original Windows taskbar settings, choose "Restore original taskbar" in the settings window or run `sashbar restore`. You can also change them in Settings > Personalisation > Taskbar.
