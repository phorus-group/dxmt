# Branches and merges

## Rules

- `upstream` follows DXMT's `main` and has no other commits.
- `mullion` follows `dttdrv/mullion`'s `main` and has no other commits. It shares no history with
  `upstream`, so code moves from it to `main` only as commits that name their Mullion source commit.
- `main` is the default branch. Upstream files change on `main` only through merges and through
  commits that a person would also send upstream or that a feature of this fork needs.
- Phorus Group's own files are `.github/` except `.github/workflows/ci.yml` and
  `.github/ISSUE_TEMPLATE/`, which are upstream's.
- A merge of an upstream release is one pull request from `merge/<upstream tag>` to `main`, made with
  `git merge <upstream tag>`. Its commit message lists each conflict and how it was fixed.
- A merge is done when the build passes and a Direct3D 11 program draws through it in Wine on a
  Mac.
- Commits copied from another repository keep their author, author date and message.
- A release is made with "Draft Release" from `main` and published by a person. Its name is the
  upstream version of the source followed by the CalVer, and "Release Build" uploads its files.
