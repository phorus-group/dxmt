# Direct3D 12

The Direct3D 12 code of DXMT `main` and of the `mullion` branch.

## Rules

- DXMT's Direct3D 12 front end is built only with `-Denable_d3d12=true`, which upstream's CI passes
  in its clang builds.
- A change to the Direct3D 12 code comes with the vkd3d-proton test that covers it, run on a Mac,
  and the result in the pull request.
- Conformance results of this fork are compared with Mullion's own record of 2026-12-06, and each
  difference is explained in the pull request.
