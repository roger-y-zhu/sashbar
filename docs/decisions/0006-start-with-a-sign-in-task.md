# 0006: Start with a sign-in task

Status: Accepted, 2026-12-24

## Context

The app should start at sign-in, without administrator rights, and before the user notices the normal taskbar. With the per-user `Run` registry key, Windows started it 46 to 108 seconds after Explorer in the test virtual machine.

## Decision

Register a Task Scheduler task for the current user that runs at sign-in with normal rights. Do not add a service.

## Consequences

- In the test virtual machine, the app starts 2 to 8 seconds before Explorer, so it must wait for the taskbar to be ready.
- The task holds the full path of the app and the settings file. Moving the app means turning automatic start off and on again.
- Uninstalling must remove the task.
