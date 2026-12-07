# Contributing guidelines

There are two main ways to contribute to the fork: submitting issues and submitting
fixes/changes/improvements via pull requests.

## Submitting issues

Submit issues [here](https://github.com/tannin-app/dxmt/issues). A bug that also happens with
upstream DXMT belongs in [DXMT's issues](https://github.com/3Shain/dxmt/issues).

* Search for existing issues to avoid reporting duplicates.
* Test it against the most recent tannin engine. It might have been already fixed.
* Include the log tannin saves, with the engine version it names.

## Submitting PRs

Submit PRs [here](https://github.com/tannin-app/dxmt/pulls).

* All development is performed in the `main` branch. Base PRs against `main`.
* A merge of an upstream release is one PR from `merge/<upstream tag>` to `main`. Its commit message
  lists each conflict and how it was fixed.
* Each changed file keeps DXMT's LGPL notice and gets a dated notice of the change.
* A fix that is not glue for the tannin product is also sent to DXMT as a pull request, and stays in
  `main` whatever the reply.
* Follow the conventions in [conventions/](conventions/), read in full as [AGENTS.md](AGENTS.md)
  says.

## Building

See [Building](README.md#building).

## Contacting maintainers

* If something cannot be done, is not convenient, or does not work: submit an [issue](#submitting-issues).
* @irios-phorus
