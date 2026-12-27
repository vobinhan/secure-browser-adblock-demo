# Changelog

## Unreleased

### Added

- Added a shared resource rule index that publishes enabled modules and their rules together, plus CEF continuations for policy checks that require a worker result. AdBlock keeps its existing C API and decisions. [Rule policy](docs/build-commands.md#chính-sách-rule-và-xác-minh-cef)
- Added the HLD and LLD/OOD for the proposed stable browser Core and startup-loaded plugins, with class examples for extending request, cookie and popup hooks. [HLD](docs/plugin-sdk-hld.md) · [LLD/OOD](docs/plugin-sdk-lld.md)
- Documented the proposed browser Core and plugin C ABI for distributing AdBlock, Cookie Control and Popup Blocker as separate Linux modules. [Plugin SDK design plan](docs/plugin-sdk-design-plan.md)
- Documented the Qt and SDK integration, CEF handlers, AdBlock ON/OFF flow, status counters and rule loading for SDK 2.4. [Flow diagrams](docs/qt-sdk-adblock-flow.md)
- Added a main-frame address callback in SDK 2.3 through `sb_browser_set_address_callback()`.
- Added a Git-backed handoff for Codex IDE and ChatGPT through `PROJECT_CONTEXT.md`, `CHANGELOG.md`, and `docs/task_status.md`. `AGENTS.md` requires these files to be refreshed after each implementation task.
- Retained the default, sample, and converted EasyList rule data in `secure-browser-client-qt/rules/` for development reference.
- Implemented AdBlock Load Rule under `src/security_manager/adblock/` in the SDK. Its own CMake project builds a library with a C API for local file or memory rule loading and snapshot counts.
- Added standalone HTTP(S) request filtering through `sb_adblock_evaluate_request()`, with domain and URL exceptions, resource option matching, and decisions from immutable snapshots.
- Added the standalone `SecurityManagerAdapter` to own the AdBlock module, manage its enabled state, and dispatch resource decisions through its public C API.
- Connected CEF resource callbacks to AdBlock, returning `RV_CANCEL` for blocked requests. Hosts can load rules and enable filtering per SDK instance. The Qt client accepts `--adblock-rules`.
- Added the browser SDK statistics API and wired the Qt AdBlock checkbox and cumulative blocked-request counter to the installed SDK.
- Added dedicated public headers for the browser and standalone AdBlock APIs to the browser package, with installed static and shared targets for standalone AdBlock.
- Added `sb_sdk_adblock_get_request_stats()` in SDK 2.2 for cumulative blocked and allowed request counts, including requests that continue while filtering is off. The original statistics API remains binary-compatible.

### Changed

- Removed the local plugin SDK refactor copy and updated the project handoff to describe the current SDK. [Plugin SDK design plan](docs/plugin-sdk-design-plan.md)
- Use monochrome arrow icons for Qt Back, Forward and Reload, and show AdBlock as a switch.
- Set the browser SDK version to `2.0.0` and the shared library SONAME to `libsecure_browser.so.2` for the AdBlock API removal. The Qt client requires major 2.
- Packaged SDK `2.1.0` with CEF and the initial statistics API. The Qt client uses the local rule file next to its executable.
- Replaced the Qt AdBlock checkbox with an ON/OFF button and added the allowed-request count to the status bar. The Qt client now requires SDK 2.2.
- Use an unversioned SDK installation and archive name, with stable CMake consumer paths and ABI-major shared-library filenames.
- Moved the CEF subprocess entry point into the CEF Runtime module and retained the exported helper target.
- Split the SDK build into SDK Core, CEF Runtime, Browser Manager and CEF Adapter components. The public static and shared SDK targets incorporate the compiled component objects.
- Centralized public C headers under `secure-browser-sdk/include/`, preserving the AdBlock include spelling and standalone target.
- Declared the AdBlock parser helpers and loader dispatch in their internal C++ headers for source navigation.
- Simplified `AdBlockLoader::getStorage()` to read a named snapshot with `std::atomic_load()`.
- Classify supported URL patterns at load time and count unsupported network patterns as ignored.
- Build AdBlock as one CMake library target per configuration.

### Removed

- Removed the project's automated AdBlock, security manager and CEF adapter tests, their CMake projects and the sample fixture. The build guide now describes manual browser checks.

- SDK 2.4 removes the standalone AdBlock C API, its header, and the installed static and shared AdBlock targets. Browser clients use the existing AdBlock controls through the CEF-enabled SDK. The installer removes obsolete files when upgrading an existing prefix.
- Removed the AdBlock engine and C API, CEF request interception, Qt controls and rule generation, and the Python and Rust AdBlock demos.
- Removed the C browser example and its SDK install rule.
- Removed install/export rules from the AdBlock module build. Source-based consumers link the `secure_browser_adblock` target.

### Fixed

- Keep the Qt address bar in sync with the current Chromium page after Back, Forward and redirects.
- Added `scdn.eclick.vn` to the default Qt rule snapshot and local VnExpress rules so AdBlock cancels requests to that eClick ad host.
- Restored `CefAdapter::OnPaint()` so the bundled SDK links into the Qt client and delivers BGRA frames and popup coordinates through the existing OSR callback.

## Implementation baseline

This history is a summary of the SDK 1.x implementation. [Current SDK CMake project](secure-browser-sdk/CMakeLists.txt)

| Commit | Changes |
| --- | --- |
| `54abf33` | Added offline-capable EasyList import and local defaults, Python and Rust policy demos, and SDK rebuild and install scripts. Updated matcher and rule parsing, converted conditional expressions to statement branches, and documented build files, C API status codes, CEF internals, and VnExpress rule coverage. |
| `ec3c1ab` | Added the bundled browser SDK package and its C example, plus a standalone Qt client consuming the package through CMake. |
| `0104902` | Embedded Chromium as a native child window in the earlier Qt browser view. |

Browser build and runtime verification are tracked in [docs/task_status.md](docs/task_status.md).
