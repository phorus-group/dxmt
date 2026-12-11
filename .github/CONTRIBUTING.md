# Contributing guidelines

There are two main ways to contribute to the fork: submitting issues and submitting
fixes/changes/improvements via pull requests.

## Submitting issues

Submit issues [here](https://github.com/phorus-group/dxmt/issues). A bug that also happens with
upstream DXMT belongs in [DXMT's issues](https://github.com/3Shain/dxmt/issues).

* Search for existing issues to avoid reporting duplicates.
* Test it against the most recent commit of `main`. It might have been already fixed.
* Include the Wine log of the program and the commit of this fork it ran with.

## Submitting PRs

Submit PRs [here](https://github.com/phorus-group/dxmt/pulls).

* All development is performed in the `main` branch. Base PRs against `main`.
* A merge of an upstream release is one PR from `merge/<upstream tag>` to `main`. Its commit message
  lists each conflict and how it was fixed.
* Each changed file keeps DXMT's LGPL notice and gets a dated notice of the change.
* A fix that upstream DXMT can use is also sent to DXMT as a pull request, and stays in `main`
  whatever the reply.
* Follow the conventions in [conventions/](conventions/), read in full as [AGENTS.md](AGENTS.md)
  says.

## Building

The x86_64 build, from DXMT's `docs/DEVELOPMENT.md` and `.github/workflows/ci.yml`. LLVM 15.0.7
is built for x86_64 first, and a Wine build gives the headers, `winebuild` and the import libraries.
`.github/fetch-wine.sh` downloads the one that `ci.yml` uses into `wine`:

```bash
brew install meson ninja cmake mingw-w64
meson setup --cross-file build-win64.txt --native-file .github/native-x86_64.txt \
  -Dnative_llvm_path=<llvm 15 for x86_64> -Dwine_install_path=wine build64 --buildtype release
meson compile -C build64
meson setup --cross-file build-win32.txt --native-file .github/native-x86_64.txt \
  -Dwine_install_path=wine build32 --buildtype release
meson compile -C build32
```

On Apple silicon the native file makes the unix library `winemetal.so` an x86_64 file.

## Releases

A release is named by DXMT's newest upstream tag in the history of `main` and the CalVer of the day,
such as `0.81-rc.0-2026.12.1-<short sha>`. "Draft Release" in the Actions tab makes the draft, and
publishing it runs "Release Build". That workflow builds DXMT for x86_64 on an Intel runner with
`.github/scripts/build-macos.sh`, against the
[wine-macos-toolchain](https://github.com/phorus-group/wine-macos-toolchain) release manifest
`toolchain-x86_64.json` and the [Wine](https://github.com/phorus-group/wine) release file that
`.github/build-inputs.json` names by URL and SHA-256. `.github/scripts/fetch-input.sh` downloads each
toolchain piece the manifest lists and unpacks them into one folder. It uploads `dxmt-<tag>-x86_64.tar.xz` and `SHA256SUMS`. The file has DXMT's install
tree in `dxmt`, the licence files in `src`, and in `release.json` the version, the commit, and the
version and commit of the Wine release.

Run by hand with a tag, "Release Build" builds a draft from the commit the draft targets and a
published release from its tag, and builds only when the release does not have the file yet.

The same build on a Mac, with the toolchain pieces and the Wine release file unpacked into `toolchain`
and `wine`, as `.github/scripts/fetch-input.sh toolchain toolchain` and
`.github/scripts/fetch-input.sh wine wine` do:

```bash
toolchain/install.sh
TOOLCHAIN=$PWD/toolchain WINE=$PWD/wine/stage DESTDIR=$PWD/install .github/scripts/build-macos.sh
.github/scripts/pack-release.sh <version> install wine/release.json <output folder>
```

## Contacting maintainers

* If something cannot be done, is not convenient, or does not work: submit an [issue](#submitting-issues).
* @irios-phorus
