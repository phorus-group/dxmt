# dxmt

[![GitHub license](https://img.shields.io/badge/license-LGPL%202.1%20or%20later-blue.svg?style=flat)](../COPYING.LIB)

Fork of DXMT, Direct3D 10 and 11 on Metal, for the engine of
[tannin](https://github.com/tannin-app/tannin).

---

## Table of contents

- [What this fork is](#what-this-fork-is)
- [Branches](#branches)
- [Building](#building)
- [Sending a change upstream](#sending-a-change-upstream)
- [Building and contributing](#building-and-contributing)

---

## What this fork is

DXMT from https://github.com/3Shain/dxmt with its whole history, and phorus group's own commits. The
root of the repository is DXMT's tree. phorus group's files are this folder.

DXMT is under the LGPL 2.1 or later. Its releases up to v0.80 were under the MIT licence, as
`LICENSE.OLD` says.

Upstream's `AGENTS.md` says "AI must not be used to generate code for contributions to this
project". It stays as upstream wrote it.

## Branches

| Branch | What it has |
|---|---|
| `upstream` | DXMT's `main` |
| `mullion` | The history of `dttdrv/mullion`, a copy of DXMT from 2026-09-16 with Direct3D 12 work, without common history with `upstream` |
| `main` | `upstream` and phorus group's commits. The default branch. |
| `merge/<upstream tag>` | One merge of an upstream release into `main`, merged by pull request |

## Building

The x86_64 engine, from DXMT's `docs/DEVELOPMENT.md` and `.github/workflows/ci.yml`. LLVM 15.0.7
is built for x86_64 first, and the Wine of the engine gives the headers, `winebuild` and the import
libraries:

```bash
brew install meson ninja cmake mingw-w64
meson setup --cross-file build-win64.txt --native-file .github/native-x86_64.txt \
  -Dnative_llvm_path=<llvm 15 for x86_64> -Dwine_install_path=<engine> build64 --buildtype release
meson compile -C build64
meson setup --cross-file build-win32.txt --native-file .github/native-x86_64.txt \
  -Dwine_install_path=<engine> build32 --buildtype release
meson compile -C build32
```

On Apple silicon the native file makes the unix library `winemetal.so` an x86_64 file.

## Sending a change upstream

A fix that is not glue for the tannin product goes to `3Shain/dxmt` as a pull request, and stays in
`main` whatever the reply. Upstream's `AGENTS.md` applies to it.

## Building and contributing

See [Contributing guidelines](CONTRIBUTING.md).

## Authors and acknowledgment

DXMT is written by Feifan He and its contributors. The fork is maintained by the
[Phorus Group](https://phorus.group) team.
