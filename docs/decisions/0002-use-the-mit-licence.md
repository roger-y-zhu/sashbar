# 0002: Use the MIT licence

Status: Superseded by [0013](0013-use-the-polyform-noncommercial-licence.md). Accepted 2026-12-23

## Context

The project should be free, permissively licensed and easy to contribute to. MIT and Apache-2.0 were compared.

| | MIT | Apache-2.0 |
| --- | --- | --- |
| Length | A few paragraphs | Several pages |
| Patent grant | Not stated | Explicit, and ends for anyone who sues over patents in the work |
| Duties when redistributing | Keep the copyright and licence notice | Also state changed files and carry over any NOTICE file |
| Use in GPLv2-only projects | Compatible | Not compatible, according to the Free Software Foundation |
| Use in GPLv3 projects | Compatible | Compatible |

## Decision

Use MIT. It is short, well understood and compatible with every GPL version, which matters because several related Windows projects use the GPL. Microsoft PowerToys also uses MIT.

The main thing given up is the explicit patent grant. That is a reasonable trade for a small desktop utility.

## Consequences

- Others may use the code in closed-source products if they keep the notice.
- GPL code cannot be copied in. On 2026-12-23, GitHub listed Windhawk and TranslucentTB as GPL-3.0 and ExplorerPatcher as GPL-2.0.
- Changing the licence is easy now, but needs every contributor's agreement for their code later.
- If the architecture ends up needing GPL code, this decision must be revisited first.
