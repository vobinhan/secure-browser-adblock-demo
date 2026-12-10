# Task status

**Reviewed checkout** — `main` at `7c22774c49984898bb04a529b04167f45f180966`, the baseline before the eClick rule update recorded here. [Project context](../PROJECT_CONTEXT.md) · [Changelog](../CHANGELOG.md)

## Completed

- Added `block-domain scdn.eclick.vn` to the shipped EasyList snapshot and the smaller local rule file. The Qt app loads the copied rule file at startup. Toggling AdBlock already calls the browser API that reloads with `ReloadIgnoreCache()`.
- Replaced the AdBlock checkbox with an ON/OFF button and wired both cumulative status-bar counts to the installed SDK 2.2. The C API addition preserves the previous statistics ABI. CEF resource callbacks count requests that continue while AdBlock is off.
- Implemented section 1 of `adblock.md` in `secure-browser-sdk/src/security_manager/adblock/`. The module parses rules, atomically publishes immutable snapshots, and provides a standalone C API to load rules and read counts. It builds from its own CMake entry point. [Module build and API](../secure-browser-sdk/src/security_manager/adblock/README.md)
- Implemented the request matcher from section 2 of `adblock.md`. The standalone C API takes an HTTP(S) URL and option bits, then decides allow or block using one active snapshot and the documented exception precedence.
- Simplified the module build to one `secure_browser_adblock` target per configuration. Moved test targets into `adblock/tests/CMakeLists.txt`. Module consumers link the target through `add_subdirectory()`.
- Added `SecurityManagerAdapter` with RAII ownership, per-instance AdBlock toggle, rule loading, and typed resource dispatch. It uses the standalone AdBlock C API.
- Connected CEF `OnBeforeResourceLoad()` to `SecurityManagerAdapter::checkResourceRequest()`. Added browser C API controls and the Qt `--adblock-rules` option. AdBlock stays disabled by default.
- Built and installed SDK 2.1.0 with bundled CEF and exported CMake targets. The archive and SHA-256 file are in `stage/`. The Qt client uses that SDK package, ships a local default rule file in its build output and displays controls for filtering and cumulative blocked requests.
- Reinstalled and rearchived SDK 2.1.0 with the dedicated browser AdBlock header, standalone AdBlock header and both standalone libraries.
- Changed the default install and archive names to `secure-browser-sdk-browser-linux-x86_64` and shortened shared-library filenames to their ABI SONAMEs.
- Declared parser helpers under `BasicRuleParser` and rule dispatch under `AdBlockLoader` in the corresponding internal headers.
- Simplified `AdBlockLoader::getStorage()` to read a named snapshot with `std::atomic_load()`.
- Removed AdBlock policy code and public API, CEF request handlers, Qt controls and rule generation, and the Python and Rust demos. Retained the saved rule files as development data.
- Bumped SDK major and SONAME to 2 and updated the Qt preset.
- Split SDK Core, CEF Runtime, Browser Manager, and CEF Adapter into their own module CMake files. Individual static archives build on request. The public SDK libraries incorporate the compiled module objects directly.
- Moved the standalone AdBlock C header into the SDK's public include tree. SDK install rules select the headers matching the shipped SDK libraries.
- Removed the SDK install rule for the C browser example. The required `secure_browser_subprocess` now lives in the CEF Runtime module and retains its exported target.
- Archived the 1.x AdBlock and implementation documents as historical references. [Current build commands](build-commands.md)

## Verification

| Check | Result |
| --- | --- |
| eClick default rule | Reproduced `ALLOW` for `https://scdn.eclick.vn/delivery/dfp/prebid.js` before the change. The updated file staged by the Qt desktop preset returns `BLOCK` for that URL and existing eClick fixtures and `ALLOW` for the publisher URL. Both standalone C API linkages passed against the existing installed SDK, and the package suite passed 5/5. The live Qt run again failed to connect to the Xvfb display. |
| Qt toggle and both request counts | Rebuilt and reinstalled the bundled SDK via `cmake --build build/sdk --parallel 6` and `./scripts/install-sdk.sh`. The freshly installed package passed 5/5 with `ctest --test-dir build/sdk-request-count-tests --output-on-failure`, including both C linkages, decisions in both toggle states, exceptions and count retention. The source-based security manager test passed 1/1. The Qt desktop preset built against the fresh package and `ldd -r` resolved all symbols. An offscreen Qt check against the same package verified the button text and both nonzero counts across toggles. The refreshed SDK archive passed SHA-256 verification. |
| Stable SDK package name | Rebuilt and installed the SDK into `stage/secure-browser-sdk-browser-linux-x86_64/`. The installer reports the path. ELF verification confirmed the existing SDK and AdBlock ABI SONAMEs. The installed SDK passed 5/5 tests, and Qt reconfigured from its desktop preset, linked, and resolved SDK and CEF libraries in the new prefix. |
| Staged AdBlock C APIs | The updated SDK 2.1.0 prefix contains both AdBlock headers and both standalone libraries. The installed-package suite passed 5/5 covering both C APIs with static and shared linkage and the CEF request callback. Both standalone clients loaded 46,978 local domain rules. A C11 check compiled the two AdBlock headers and `browser.h` together. The Qt demo rebuilt against the refreshed package. |
| SDK 2.1 package and demo | The Release browser SDK and its core-only configuration built. The archive checksum and manifest passed. The updated callback and C API suite passed 3/3 against newly installed static and shared SDK 2.1. `cmake --preset desktop` and the Qt build passed, with `ldd -r` resolving the installed SDK and CEF. An offscreen Qt check used the real SDK archive from the installed package and verified the checkbox, the displayed nonzero count, and the preserved count across toggles. |
| Clean SDK rebuild before Qt work | Removed the previous SDK-generated build directories, rebuilt the bundled Release SDK with `scripts/rebuild-sdk.sh`, built all six module archives, and installed into a fresh `stage/secure-browser-sdk-browser-2.0.0-linux-x86_64/` with `scripts/install-sdk.sh`. The fresh package passed all three CEF request integration tests. The public headers match the 26 browser SDK exports, 3 core exports, and 6 standalone AdBlock exports. Independent C consumers passed with the fresh static and shared core and AdBlock libraries. Both standalone AdBlock consumers loaded 46,978 local domain rules. The Qt build and live browser smoke test were outside this rebuild. |
| CEF request integration | Built and reinstalled the strict-link bundled SDK and linked Qt against it. `ctest --test-dir build/cef-request-tests --output-on-failure` passed 3/3. Direct callback tests cover allow/block decisions, disabled filtering, exception rules, party context and handler lifetime. The two C tests use the current installed static and shared SDK. The only added public C symbols are `sb_sdk_adblock_load_rules` and `sb_sdk_adblock_set_enabled`. |
| Current regressions | Fresh core-only build passed. Standalone AdBlock static tests passed 2/2, shared C API test passed 1/1, and the security manager adapter test passed 1/1. |
| Public C headers | A C11 compiler accepted all three headers from the common source include directory. Fresh AdBlock test builds passed 2/2 static and 1/1 shared, and the security manager adapter test passed 1/1. The SDK core package was installed into a fresh prefix and the bundled package was reinstalled. Each package exposed its expected headers and passed 2/2 C consumer checks. |
| Security manager adapter | Fresh strict Release build of the adapter archive passed. Its independent CTest suite passed 1/1 with static AdBlock and 1/1 with shared AdBlock. It verifies enable/disable, request metadata mapping, exception behavior, reload preservation, and isolation between instances. Both builds use module source. |
| AdBlock regression | Fresh static build of the existing AdBlock tests passed 2/2 against the current source. |
| AdBlock module build | Fresh strict Release builds of `build/adblock-module` and `build/adblock-module-shared` passed. Ninja lists one library target and zero test executables in each module build. |
| Independent AdBlock tests | Fresh static test build passed 2/2 tests. Fresh shared test build passed 1/1 public C API test. Both C executables loaded 46,978 local domain rules, blocked `s.eclick.vn` and allowed `vnexpress.net`, using the current module build from source. |
| AdBlock sanitizers | All 3 tests passed under AddressSanitizer and UndefinedBehaviorSanitizer with leak detection disabled before the CMake split. |
| SDK core | Fresh root and direct SDK builds passed with `SB_BUILD_BROWSER=OFF`. Two C consumers compiled against the newly installed core package and passed the static and shared C API checks. The 3 exported C symbols match the pre-split build. |
| Bundled browser SDK | Build and install passed with `SB_BUILD_BROWSER=ON`, `SB_BUNDLE_CEF=ON` and `-Wl,--no-undefined`. All four module archives built explicitly. Two independent C consumers passed against the freshly installed static and shared SDK. The 24 exported C symbols match the pre-split build. The public static archive contains the objects for all four modules. |
| Qt client and CEF adapter | Fresh Qt build linked against the new bundled package and `ldd -r` found no unresolved symbols. A direct check using the newly built CEF Adapter archive verified default request handling, OSR view and popup frame delivery, and the close callback. |
| Live browser runtime | With the freshly installed SDK 2.2, the Qt smoke attempt failed before Chromium initialized because Qt could not connect to the Xvfb display. An earlier OSR attempt hit a Chromium sandbox permission error. Live page request cancellation and shutdown remain to be checked in a supported desktop environment. |

## Pending implementation

| Priority | Task | Completion evidence |
| --- | --- | --- |
| Next AdBlock check | Run the Qt client on a supported desktop with a page containing an allowed and a blocked resource. Toggle AdBlock with the ON/OFF button. | Compare server logs with both counters. Verify the matching resource is canceled while AdBlock is on and is counted as allowed while AdBlock is off. |
| Next | Exercise Qt navigation and shutdown with the new package. Smoke-test separate-window and OSR modes with appropriate hosts. [Build instructions](build-commands.md) | Record which browser modes ran and any missing display or CEF runtime dependencies. |
| Future scope | Validate platforms beyond the current Linux x86_64 browser build. Specify future security policies separately. [Requirements](../req.md) | Record tested platforms and verify each added feature through the intended SDK and browser entry points. |
