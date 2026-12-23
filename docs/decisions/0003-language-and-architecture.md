# 0003: Language and architecture

Status: Open. Research is in progress and no option is preferred yet.

## Context

Two linked choices must be made before any application code is written:

- **Integration:** use supported settings and APIs only, modify the existing taskbar through Explorer hooks, build a companion taskbar, or combine these.
- **Technology:** C++, Rust, C#, a hybrid, or another option the research supports.

## Criteria

1. Access to supported and undocumented taskbar functionality
2. Integration with Explorer's existing taskbar
3. Multi-monitor support
4. Compatibility across Windows versions and updates
5. CPU, memory and startup overhead
6. Development and debugging complexity
7. Long-term maintainability
8. Ease of contribution
9. Distribution, packaging and automatic startup
10. Recovery when Explorer crashes or restarts

The design should separate settings, configuration, monitor detection, taskbar integration, Windows version compatibility and lifecycle. More than one process or language needs a compelling reason.

## Decision

Pending.

## Consequences

Pending. Source layout, build instructions, automated checks and language-specific ignore rules wait for this decision.
