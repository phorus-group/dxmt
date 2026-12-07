# Branches and merges

## Rules

- `upstream` follows DXMT's `main` and has no other commits.
- `mullion` follows `dttdrv/mullion`'s `main` and has no other commits. It shares no history with
  `upstream`, so code moves from it to `main` only as commits that name their Mullion source commit.
- `main` is the default branch. Upstream files change on `main` only through merges and through
  commits that a person would also send upstream or that the tannin product needs.
- phorus group's own files are `.github/` except `.github/workflows/ci.yml` and
  `.github/ISSUE_TEMPLATE/`, which are upstream's. They are left out of the patch queue that
  `engine-build` exports.
- A merge of an upstream release is one pull request from `merge/<upstream tag>` to `main`, made with
  `git merge <upstream tag>`. Its commit message lists each conflict and how it was fixed.
- A merge is done when the build passes and a Direct3D 11 program draws in the tannin engine on the
  reference Mac.
- Commits copied from another repository keep their author, author date and message.
