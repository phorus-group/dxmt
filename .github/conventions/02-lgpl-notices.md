# LGPL notices

DXMT is under the LGPL 2.1 or later, in `LICENSE` and `COPYING.LIB`. Releases up to v0.80 were
under the MIT licence, kept in `LICENSE.OLD`.

## Rules

- `LICENSE`, `LICENSE.OLD`, `COPYING.LIB` and the notices at the top of each file stay unchanged.
- Each file phorus group changes gets a line under its copyright notice with the year and
  "Phorus Group", and the change is dated by its commit.
- Each tannin engine release has the exact source of this fork at the commit built, and the list of
  changed files with dates, which `engine-build` writes from `git format-patch upstream..main`.
- Code from the `mullion` branch keeps the licence and notice of its file in Mullion.
