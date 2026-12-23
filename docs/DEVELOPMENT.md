# Development

## Environment

- Windows 11
- Git

The language, toolchain and build system depend on [decision 0003](decisions/0003-language-and-architecture.md), which is still open.

## Build and test

There is nothing to build or test yet. The commands will be documented here with the first code, and should work from a fresh clone.

## Safety rules

Code that touches the taskbar can leave a desktop hard to use, so:

- Never change a contributor's or user's taskbar settings, registry or Explorer process without telling them first.
- Develop anything that hooks or injects into Explorer in a virtual machine or on a test machine before running it on a daily-use one.
- Every change to system state needs a tested way to undo it, including after a crash.
- Document how to recover manually before asking anyone else to run a prototype.
- Do not publish experimental work as a stable release.
