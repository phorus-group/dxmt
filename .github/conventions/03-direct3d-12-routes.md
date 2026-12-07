# Direct3D 12 routes

The tannin engine has two open routes for Direct3D 12. vkd3d-proton on KosmicKrisp is the main
route. The Direct3D 12 code of DXMT `main` and of the `mullion` branch is the second route, measured
beside it on every game of the list.

## Rules

- DXMT's Direct3D 12 front end is built only with `-Denable_d3d12=true`, which upstream's CI passes
  in its clang builds.
- A game uses the Direct3D 12 code of this fork only when its entry in `compat-data` names it, after
  the measurement of the layers shows it ahead on that game.
- A change to the Direct3D 12 code comes with the vkd3d-proton test that covers it, run in the
  tannin engine on the reference Mac, and the result in `compat-data/records/`.
- Conformance records of this fork are compared with Mullion's own record of 2026-12-06, and each
  difference is explained in the record.
