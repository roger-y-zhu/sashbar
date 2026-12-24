# 0013: Use the PolyForm Noncommercial licence

Status: Accepted, 2026-12-24. Supersedes [0002](0002-use-the-mit-licence.md).

## Context

The author does not want other people to profit from Sashbar. MIT lets anyone use, change, share and sell it.

| Option | People can change and share it | People can sell it | Open source |
| --- | --- | --- | --- |
| MIT | Yes | Yes | Yes |
| GPL-3.0 | Yes, if changed versions stay GPL | Yes | Yes |
| PolyForm Noncommercial 1.0.0 | Yes, for noncommercial purposes | No | No |
| PolyForm Strict 1.0.0 | No | No | No |

## Decision

Use [PolyForm Noncommercial 1.0.0](https://polyformproject.org/licenses/noncommercial/1.0.0), unaltered, with a `Required Notice:` line naming the copyright holder. Public wording says "free for personal use, with public source code" and does not call Sashbar open source.

## Consequences

- Version 0.1.0, and all code published under MIT before this change, stays available under MIT. That cannot be withdrawn.
- Use by a business is not covered. The licence does permit charities, schools, public research bodies and government institutions.
- People may still share changed versions for noncommercial purposes.
- Contributions arrive under the same licence, so selling or relicensing a contributor's code later needs their agreement.
- GPL code still cannot be copied in.
- Free code signing from the SignPath Foundation requires an approved open source licence, so it is not an option.
- A winget manifest has a required licence field, and Microsoft's submission pages state no open source requirement.
- GitHub Sponsors describes itself as a programme for open source contributors. Its terms state no licence requirement, but an application could be declined.
