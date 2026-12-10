# Contributing guidelines

There are two main ways to contribute to the fork: submitting issues and submitting
fixes/changes/improvements via pull requests.

## Submitting issues

Submit issues [here](https://github.com/phorus-group/dxmt/issues). A bug that also happens with
upstream DXMT belongs in [DXMT's issues](https://github.com/3Shain/dxmt/issues).

* Search for existing issues to avoid reporting duplicates.
* Test it against the most recent Tannin engine. It might have been already fixed.
* Include the log Tannin saves, with the engine version it names.

## Submitting PRs

Submit PRs [here](https://github.com/phorus-group/dxmt/pulls).

* All development is performed in the `main` branch. Base PRs against `main`.
* A merge of an upstream release is one PR from `merge/<upstream tag>` to `main`. Its commit message
  lists each conflict and how it was fixed.
* Each changed file keeps DXMT's LGPL notice and gets a dated notice of the change.
* A fix that is not glue for the Tannin product is also sent to DXMT as a pull request, and stays in
  `main` whatever the reply.
* Follow the conventions in [conventions/](conventions/), read in full as [AGENTS.md](AGENTS.md)
  says.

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

## Contacting maintainers

* If something cannot be done, is not convenient, or does not work: submit an [issue](#submitting-issues).
* @irios-phorus
