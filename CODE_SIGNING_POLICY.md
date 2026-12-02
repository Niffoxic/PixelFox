# Code signing policy

Free code signing provided by [SignPath.io](https://about.signpath.io), certificate by [SignPath Foundation](https://signpath.org).

## What is signed
Only `VulpesNoctis.exe` from the official releases of this repository. Every signed build is produced
by the GitHub Actions workflow in `.github/workflows/release.yml` from source code in this repository.
Nothing built on a personal computer is signed.

## Team and roles
| Role | Members |
|---|---|
| Committers and reviewers | [Niffoxic](https://github.com/Niffoxic) |
| Approvers (approve each signing request) | [Niffoxic](https://github.com/Niffoxic) |

All members use multi-factor authentication on GitHub and SignPath.

## Privacy
This program will not transfer any information to other networked systems unless specifically
requested by the user or the person installing or operating it.

Vulpes Noctis has no network code at all. It writes its save file, settings, screenshots and crash
reports only to `%LOCALAPPDATA%\VulpesNoctis` on the player's own computer.
