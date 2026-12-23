# Development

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

## Run the prototype

| Command | Effect |
| --- | --- |
| `sashbar diagnose` | Prints monitors, taskbars and the `Taskbar.dll` build. Read-only. |
| `sashbar check config.json` | Validates a [configuration file](decisions/0004-configuration-format.md). Read-only. |
| `sashbar attach config.json` | Loads the DLL into Explorer. **Use it only in a disposable virtual machine.** |
| `sashbar startup on config.json` | Runs `attach` with this file at every sign-in, without a window. **Same warning as `attach`.** |
| `sashbar startup off` | Stops that |

`attach` refuses to run on any `Taskbar.dll` build that is not listed in `src/core/module_identity.cpp`. Only builds tested against the [prototype gates](TRACKER.md) belong in it. To test a build, add the identity printed by `diagnose` on a branch, inside the virtual machine.

## Safety rules

Code that touches the taskbar can leave a desktop hard to use, so:

- Never change a contributor's or user's taskbar settings, registry or Explorer process without telling them first.
- Run anything that loads into Explorer in a virtual machine before running it on a daily-use PC.
- Every change to system state needs a tested way to undo it, including after a crash.
- Document how to recover manually before asking anyone else to run a prototype.
- Do not publish experimental work as a stable release.

## Manual recovery

1. End the app with Ctrl+C or Task Manager. The DLL then undoes its changes by itself.
2. If the taskbar is still wrong, restart "Windows Explorer" in Task Manager, or sign out and back in. The DLL does not reload without the app.
