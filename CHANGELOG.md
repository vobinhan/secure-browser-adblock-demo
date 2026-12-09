# Changelog

## Unreleased

### Added

- Added a Git-backed handoff for Codex IDE and ChatGPT through `PROJECT_CONTEXT.md`, `CHANGELOG.md`, and `docs/task_status.md`. `AGENTS.md` requires these files to be refreshed after each implementation task.

## Implementation baseline

This history is a summary of existing commits. SDK version `1.1.0` is set in the build configuration. [SDK CMake project](secure-browser-sdk/CMakeLists.txt)

| Commit | Changes |
| --- | --- |
| `54abf33` | Added offline-capable EasyList import and local defaults, Python and Rust policy demos, and SDK rebuild and install scripts. Updated matcher and rule parsing, converted conditional expressions to statement branches, and documented build files, C API status codes, CEF internals, and VnExpress rule coverage. |
| `ec3c1ab` | Added the bundled browser SDK package and its C example, plus a standalone Qt client consuming the package through CMake. |
| `0104902` | Embedded Chromium as a native child window in the earlier Qt browser view. |

The current browser build blockers and verification results are tracked in [docs/task_status.md](docs/task_status.md).
