# Secure Browser project context

This file is the shared handoff for Codex IDE and ChatGPT. Start here, then read [the task status](docs/task_status.md) for current verification and next steps and [the changelog](CHANGELOG.md) for user-visible and developer-facing changes.

## Git snapshot and handoff

- **Reviewed branch** — `main`
- **Checkout baseline** — `dced1ec0a4edb0c9578bc98e511901185a0d8c7c` (`Block eClick ad delivery host in default rules`)
- **Application baseline** — `dced1ec0a4edb0c9578bc98e511901185a0d8c7c`, the source revision reviewed before the navigation icons, AdBlock switch and address-bar synchronization.
- **SDK version** — `2.3.0` [SDK CMake project](secure-browser-sdk/CMakeLists.txt)

The application baseline identifies the last committed source reviewed here. Share the exact Git revision and any pending local changes so both sessions can discuss the same files.

```bash
git status --short --branch
git rev-parse HEAD
git log -1 --format=%H -- CMakeLists.txt secure-browser-sdk secure-browser-client-qt demo scripts
```

1. In Codex IDE, read [AGENTS.md](AGENTS.md) and the three handoff documents before changing source. Compare their recorded revision and verification with the checkout. Use the source and public headers to resolve discrepancies.
2. At the end of the task, record the implementation, verification, and remaining work in the three handoff documents. Commit the updates with the related changes when a commit is requested. After the commit, use its full SHA to identify the handoff.
3. In ChatGPT, provide the repository link at that SHA if the session has access. Otherwise, share the three Markdown files and state the branch, commit, and any relevant uncommitted changes. Include only the source excerpts needed for the question. Keep credentials, private keys, tokens, and sensitive logs out of the handoff.
4. Bring accepted ChatGPT decisions back to the repository through Codex IDE. Update the relevant context or task entry and share the new revision when it has been committed. Git is the shared record across sessions.

## Objectives and requirements

- Provide a reusable Chromium-based browser SDK through an opaque C API. Build the SDK independently and let hosts consume its installed static or shared library through `find_package(SecureBrowser 2.3 CONFIG REQUIRED)`.
- Support an X11 child window, a separate CEF window, and off-screen rendering (OSR). The current Qt 6 client embeds a native X11 child window. The browser build currently targets Linux x86_64.
- Keep CEF lifecycle and host integration separate from any future feature policies. The requirements document describes extension points for future work. [Project requirements](req.md) · [SDK integration guide](secure-browser-sdk/CLIENT_GUIDE.md)

## Current architecture

```mermaid
flowchart LR
    Host["Qt 6 client or C host"] --> API["Public C API"]
    API --> SDK["Opaque sb_sdk instance"]
    SDK --> Runtime["CefRuntime"]
    SDK --> Manager["BrowserManager"]
    Manager --> Adapter["CefAdapter"]
    Runtime --> CEF["CEF / Chromium"]
    CEF -->|lifecycle and OSR callbacks| Adapter
    CEF -->|resource callbacks| Adapter
    Adapter --> Request["ResourceRequestHandler"]
    SDK --> Security["SecurityManagerAdapter"]
    Request -->|checkResourceRequest| Security
    Security --> AdBlock["AdBlock"]
    Request -->|RV_CONTINUE or RV_CANCEL| CEF
```

- **Composition.** The browser build of `sb_sdk` owns `CefRuntime`, `BrowserManager` and a per-instance `SecurityManagerAdapter`. The browser wrapper retains its `CefAdapter`. Each request handler holds shared ownership of the security manager so policy remains accessible while the callback is active. [SDK instance](secure-browser-sdk/src/sdk_core/sdk_instance.h) · [Request handler](secure-browser-sdk/src/cef_adapter/resource_request_handler.cpp)
- **C facade and CEF adapter.** The adapter handles browser lifecycle and OSR callbacks. It registers a handler for resources so `OnBeforeResourceLoad()` can count decisions in both AdBlock states. [Browser API](secure-browser-sdk/include/secure_browser/browser.h) · [Adapter](secure-browser-sdk/src/cef_adapter/cef_adapter.cpp)
- **Lifetime and thread.** Initialize and poll CEF on the same thread. Close the browser, keep polling until it reports closed, release the browser handle, shut down CEF, and destroy the SDK. The X11 parent must stay alive until the browser closes. [Handle contract](secure-browser-sdk/include/secure_browser/secure_browser.h) · [Browser contract](secure-browser-sdk/include/secure_browser/browser.h)

## Implemented features

| Area | Current implementation |
| --- | --- |
| Core C API | Create and destroy an opaque SDK instance and report its version. `sb_sdk_create(NULL, &sdk)` is the normal entry point. |
| Browser C API | Initialize and poll CEF, create a browser in one of three modes, navigate, observe main-frame addresses, resize, focus, forward OSR input, and close/release. |
| AdBlock | Load local rules, toggle filtering and read per-instance blocked and allowed counts through the browser C API. CEF cancels blocked requests before resource loading. |
| Qt 6 client | Monochrome navigation icons, an address bar synchronized with Chromium, an AdBlock switch and both cumulative counters. Toggling AdBlock reloads the page. The build copies the default local rule file next to the executable. |
| Packaging | Static and shared SDK targets, a core-only build, and a browser package that can bundle CEF runtime and resources. |

## Standalone AdBlock and compatibility

The C++17 AdBlock module under `secure-browser-sdk/src/security_manager/adblock/` loads rules and evaluates requests in an independent CMake project. `BasicRuleParser::parseLine()` validates and classifies domain rules, exceptions, URL patterns with option flags, and domain or global CSS selectors. `AdBlockLoader` reads a local file or memory stream and atomically publishes a complete immutable snapshot. File failures or embedded NUL bytes preserve the previous snapshot. The saved `block-domain` list can be loaded directly. [AdBlock design](adblock.md) · [Module guide](secure-browser-sdk/src/security_manager/adblock/README.md)

`getStorage()` reads the active rule set into a named snapshot using `std::atomic_load()` with its default sequentially consistent ordering. Reload publishes the immutable snapshot with an atomic release store. [AdBlock loader](secure-browser-sdk/src/security_manager/adblock/rule_loader.cpp)

`sb_adblock_evaluate_request()` extracts the HTTP(S) hostname, acquires one snapshot and calls `AdBlockMatcher::shouldBlock()`. Matching order is domain exception → URL exception → blocked domain → blocked URL. Domain lookups respect subdomain boundaries. URL patterns support case-sensitive substrings and host anchors with all required option bits present. The parser skips unsupported wildcard and regex filters. CSS selectors remain available in the snapshot for later integration. [Matcher](secure-browser-sdk/src/security_manager/adblock/rule_matcher.cpp)

The browser SDK has SONAME `libsecure_browser.so.2`. SDK 2.2 added `sb_sdk_adblock_get_request_stats()` to `<secure_browser/adblock.h>` for both request counts and the toggle state. The earlier `sb_sdk_adblock_get_stats()` keeps its ABI. Load and toggle functions use the same header, which is also included by `<secure_browser/browser.h>`. Counts accumulate per SDK instance across navigation, toggles and rule reloads. The package also installs the standalone header `<secure_browser_adblock/adblock.h>` and the `SecureBrowser::adblock_static` and `SecureBrowser::adblock_shared` targets. The standalone API uses its own opaque handle. [Browser AdBlock C header](secure-browser-sdk/include/secure_browser/adblock.h) · [Standalone AdBlock C header](secure-browser-sdk/include/secure_browser_adblock/adblock.h)

SDK 2.3 adds `sb_browser_set_address_callback()`. `CefAdapter::OnAddressChange()` forwards main-frame URL changes on the host UI thread. Qt subscribes after creating the browser and uses these events to keep the address bar in sync with history navigation and redirects. [Browser C API](secure-browser-sdk/include/secure_browser/browser.h) · [Qt address flow](docs/qt-address-bar-flow.md)

## Security manager adapter

`SecurityManagerAdapter` owns one AdBlock handle using RAII and dispatches resource checks through the module's C API. AdBlock starts disabled. The CEF handler fast-paths observed requests to Allowed while filtering is off. With filtering on, the handler maps URL, resource type and party context before calling `checkResourceRequest()`. Party context uses `Sec-Fetch-Site` when available, with a same-origin fallback and an unknown state for ambiguous requests. CEF receives `RV_CANCEL` for block and `RV_CONTINUE` for allow. The counters report decisions at the resource callback. Additional resource policies belong in `checkResourceRequest()` after the AdBlock check. [Adapter header](secure-browser-sdk/src/security_manager/security_manager_adapter.h) · [CEF callback](secure-browser-sdk/src/cef_adapter/resource_request_handler.cpp)

## Source layout

| Path | Responsibility |
| --- | --- |
| `CMakeLists.txt`, `secure-browser-sdk/CMakeLists.txt` | Root build entry and the SDK project. The Qt client builds separately. |
| `secure-browser-sdk/include/` | Public C headers. `secure_browser/` contains the SDK and browser headers. `secure_browser_adblock/` contains the standalone AdBlock header. |
| `secure-browser-sdk/src/api/`, `secure-browser-sdk/src/sdk_core/` | Public C API implementations, private SDK handle and SDK Core build. |
| `secure-browser-sdk/src/cef_runtime/` | CEF startup, message loop, shutdown and subprocess entry point. |
| `secure-browser-sdk/src/browser_manager/` | Browser ownership and creation in native child, separate window and OSR modes. |
| `secure-browser-sdk/src/cef_adapter/` | CEF lifecycle, OSR frame delivery and resource callbacks. The installed package tests have a separate CMake entry point under `tests/`. |
| `secure-browser-sdk/cmake/` | CEF discovery and the installed CMake package. |
| `secure-browser-sdk/src/security_manager/` | Security module ownership, request dispatch, and an independent CMake test entry point in `tests/`. |
| `secure-browser-sdk/src/security_manager/adblock/` | AdBlock rule parser, snapshot loader, request matcher and public C API in one module library. |
| `secure-browser-sdk/src/security_manager/adblock/tests/` | Independent CMake entry point for the C API and C++ loader tests. |
| `secure-browser-client-qt/ui/` | Qt source and Designer form. `AdBlockSwitch` draws the toggle and uses Qt checkbox interaction. |
| `secure-browser-client-qt/rules/` | Local default EasyList domain snapshot and alternative rule files. Both the snapshot and the local VnExpress list cover `scdn.eclick.vn`. |
| `scripts/`, `docs/` | SDK build/install commands and implementation context. |

## Build and test

Run from the repository root. The browser package needs CMake 3.24 or newer, Ninja, C++20, CEF 158 minimal, and X11 development files on Linux x86_64. Qt needs Qt 6.2 Widgets or newer and an X11 or XWayland display at runtime. [Build commands](docs/build-commands.md)

```bash
./scripts/rebuild-sdk.sh
./scripts/install-sdk.sh
(
  cd secure-browser-client-qt
  cmake --preset desktop
  cmake --build --preset desktop --parallel
)
./secure-browser-client-qt/build/desktop/bin/secure_browser_qt_client --url https://example.com/
```

Use `-DSB_BUILD_BROWSER=OFF` for the C++17 core-only SDK. The four SDK components each have a CMake entry point in the SDK build. The assembled SDK includes their object files directly. Explicit module targets can also generate individual archives for development. The browser build produces `secure_browser_subprocess` from `src/cef_runtime/cef_subprocess.cpp` and exports it as `SecureBrowser::subprocess`. [Build commands](docs/build-commands.md) · [Verification](docs/task_status.md)

The demo build uses the installed `stage/secure-browser-sdk-browser-linux-x86_64/` package. The companion `.tar.gz` and SHA-256 file use the same platform-only package name. Full SDK versions remain in CMake compatibility metadata. Shared-library filenames use their ABI SONAMEs. Client development uses the extracted SDK as its CMake prefix. [Client guide](secure-browser-sdk/CLIENT_GUIDE.md)

For the AdBlock library, configure with `cmake -S secure-browser-sdk/src/security_manager/adblock -B build/adblock-module -G Ninja` and build `build/adblock-module`. One library is generated per configuration. `BUILD_SHARED_LIBS=ON` selects shared linkage. To run tests, configure `secure-browser-sdk/src/security_manager/adblock/tests` into `build/adblock-tests`, build it, and run `ctest --test-dir build/adblock-tests --output-on-failure`. Each future policy can use its own module CMake file and library target. [Standalone build and API guide](secure-browser-sdk/src/security_manager/adblock/README.md)

Build the adapter by configuring `secure-browser-sdk/src/security_manager` into `build/adapter-library`. For its tests, configure `secure-browser-sdk/src/security_manager/tests` into `build/adapter-tests`, build, and run `ctest --test-dir build/adapter-tests --output-on-failure`. The adapter links the AdBlock module through its CMake target. [Verification](docs/task_status.md)

## Known limitations and next steps

- CEF browser builds target Linux x86_64. The SDK supports one browser per instance and a single CEF initialization attempt per process after configuration validation.
- The default Qt rule file contains domain blocks. Requests outside those domains can continue. Ad markup served within the page and empty ad containers can remain visible because the SDK only stores CSS selectors. [Qt AdBlock instructions](secure-browser-client-qt/README.md#chạy-với-adblock)
- The installed SDK 2.3 passed the callback and C API tests. Qt address synchronization passed an offscreen check with simulated browser history callbacks. The live Qt run failed to connect to the Xvfb display before initializing Chromium. Full browser navigation, request cancellation on the network and shutdown verification require a supported desktop environment. CSS selectors remain stored for future page integration. [Pending tasks](docs/task_status.md) · [AdBlock design](adblock.md)
