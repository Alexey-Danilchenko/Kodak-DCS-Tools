# Working instructions

- Do only the work the user requests. Do not add related refactors, remove
  capabilities, or change existing behavior as an incidental part of a task.
- When the request is ambiguous, or an implementation would change existing
  behavior or expand the requested scope, ask the user before making those
  changes. Do not assume consent.
- Never assume which dependencies or versions to use. Match the dependencies
  and versions in the working local build. If you cannot verify what builds
  locally, ask the user before choosing or changing a dependency or version.
- Preserve DCSRemap's local CMake development workflow: `cmake --build` must
  prepare the application in the build directory, including runtime dependencies,
  Qt plugins, help, and firmware, so it can be run directly or debugged from
  VS Code without an install step. CI/CD packaging must be additive to that
  workflow unless the user explicitly requests otherwise.
