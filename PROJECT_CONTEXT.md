# Secure Browser project context

This file is the shared handoff for Codex IDE and ChatGPT. Start here, then read [the task status](docs/task_status.md) for current verification and next steps and [the changelog](CHANGELOG.md) for user-visible and developer-facing changes.

## Git snapshot and handoff

- **Reviewed branch** — `main`
- **Reviewed application commit** — `54abf3320c8d6c0e0a1c55f82868f7b98f462d00` (`Document SDK internals and update browser tooling`)
- **SDK version** — `1.1.0` [SDK CMake project](secure-browser-sdk/CMakeLists.txt)

The reviewed application commit identifies the source described here. A later documentation commit can carry the same source snapshot. Use the exact Git revision when sharing a handoff so both sessions can discuss the same files.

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

- Provide a reusable Chromium-based browser SDK through an opaque, language-neutral C API. Keep the SDK independently buildable and let host applications consume installed static or shared libraries through CMake `find_package(SecureBrowser)`.
- Support browser hosts that select a native child window, a separate CEF window, or off-screen rendering (OSR). The current Qt 6 client hosts a native X11 child window. Broader OS and toolkit support is a project objective. The current CEF build is Linux x86_64.
- Keep AdBlock policies separate from browser integration and retain a policy-only build for testing or FFI consumers. Extend security through feature-specific modules as requirements mature. [Project requirements and extension design](req.md) · [SDK client guide](secure-browser-sdk/CLIENT_GUIDE.md)

## Architecture and design patterns

```mermaid
flowchart LR
    Host["Qt 6 client or C / FFI host"] --> API["Public C API"]
    API --> SDK["Opaque sb_sdk instance"]
    SDK --> Runtime["CefRuntime and BrowserManager"]
    SDK --> Security["SecurityManager"]
    Runtime --> CEF["CEF / Chromium"]
    CEF -->|request callbacks| Adapter["CefAdapter and AdBlockRequestHandler"]
    Adapter --> Security
    Security --> Engine["AdBlockEngine"]
    Engine --> Store["RuleStore snapshot and matcher"]
    Engine --> Stats["Atomic decision counters"]
```

- **Composition and layered modules.** `sb_sdk` owns `SecurityManager` and, in a browser build, `CefRuntime` and `BrowserManager`. `SecurityManager` owns `AdBlockEngine`. Parser, rule storage, and matcher keep separate responsibilities inside AdBlock. [SDK instance](secure-browser-sdk/src/sdk_instance.h) · [Security manager](secure-browser-sdk/src/security/security_manager.h)
- **Facade and adapter.** The `sb_*` functions are the host-facing C facade. `CefAdapter` translates CEF callbacks into SDK operations, and a handler created for each resource request maps the engine's decision back to CEF. [Public headers](secure-browser-sdk/include/secure_browser/) · [CEF adapter](secure-browser-sdk/src/browser/cef_adapter.cpp)
- **Immutable snapshots.** The engine validates a whole file before replacing an atomically accessed `shared_ptr<const RuleSet>`. In-flight requests retain the snapshot they acquired. A failed reload leaves the existing rules available. [Rule store](secure-browser-sdk/src/adblock/rules.h) · [Engine](secure-browser-sdk/src/adblock/engine.cpp)
- **Lifecycle and ABI.** Keep public C signatures, struct layouts, enum values, and ownership contracts stable for released clients. CEF runtime and browser calls run on the initialization thread. Close the browser, keep polling until closed, release the handle, shut down CEF, then destroy the SDK. In-flight AdBlock calls must finish before destroying the handle. [Runtime and browser contracts](secure-browser-sdk/include/secure_browser/browser.h) · [AdBlock contract](secure-browser-sdk/include/secure_browser/adblock.h)
- **Extension points.** Use the appropriate request, cookie, or popup callback as the input for a future policy. Keep decisions in the SDK and let the adapter apply them to CEF. The proposed Tracker Protection, Script Blocker, Cookie Control, and configurable Popup Blocker are described in the requirements. [Extension design](req.md)

## Implemented features

| Area | Current implementation |
| --- | --- |
| SDK and distribution | C API for lifecycle, version, and status codes. CMake produces `SecureBrowser::static` and `SecureBrowser::shared`, with a policy-only option and optional bundled CEF runtime. |
| Browser integration | Source routes for native X11 child windows, separate CEF windows, and OSR. Browser API covers navigation, focus, resize, input forwarding, and shutdown. Current browser builds are blocked by the adapter issues below. |
| Qt 6 client | Address bar, back and forward buttons, reload, AdBlock toggle, and cumulative `Blocked`/`Allowed` counts. The client loads `easylist.rules` beside the executable or a single file passed through `--rules`. |
| AdBlock | Rule loading and replacement, matching by domain or URL, runtime toggle, and statistics. Qt build tooling imports a subset of EasyList and merges the repository's default rules. |
| Integration examples | Bundled C browser example and Python and Rust demos calling the policy C API. The Python demo also works with an installed core-only package via `SECURE_BROWSER_SDK_ROOT`. |
| Popup handling | `CefAdapter::OnBeforePopup()` currently refuses popup windows to preserve the single-browser model. Configurable popup policy is future work. |

## AdBlock syntax and request filtering

| Rule | Meaning |
| --- | --- |
| `block-domain ads.example.test` | Block a hostname and its subdomains at DNS label boundaries. Standard IPv4 addresses match exactly. |
| `allow-domain trusted.ads.example.test` | Allow a hostname and its subdomains before evaluating block rules. |
| `allow-url https://ads.example.test/essential.js` | Allow an exact normalized HTTP(S) URL, including its query when present. |
| `block-url-prefix https://cdn.example.test/assets/ads/` | Block URLs with the given normalized prefix. The rule must end in `/` and may contain neither a query nor a fragment. |

The parser accepts blank lines, full-line comments starting with `#`, and an optional UTF-8 BOM on the first line. URL rules use HTTP(S), normalize the scheme and host, remove default ports, and reject fragments. Request URL matching ignores fragments. A successful load replaces the whole rule set, including when the file is empty. A malformed rule returns `SB_ERROR_RULE` and can report its one-based line number. [Rule parser](secure-browser-sdk/src/adblock/rule_parser.cpp) · [URL normalization](secure-browser-sdk/src/adblock/url.cpp) · [Loader contract](secure-browser-sdk/include/secure_browser/adblock.h)

1. `CefAdapter::GetResourceRequestHandler()` creates an `AdBlockRequestHandler`. Its `OnBeforeResourceLoad()` reads the destination URL and calls `SecurityManager::getAdBlock().checkRequest(url)`.
2. If AdBlock is enabled, `AdBlockEngine::checkRequest()` reads the current snapshot and calls `matchRequest()`. The matcher checks exact URL allow rules, domain allow rules, domain block rules, and URL prefix block rules in that order. Unmatched or unsupported URLs are allowed. With AdBlock off, the engine skips matching and records an allow decision.
3. The engine increments one lifetime counter per completed decision. The handler returns `RV_CONTINUE` for allowed requests and `RV_CANCEL` for blocked subresources. For a blocked main-frame navigation, it supplies a local HTML `403` through `GetResourceHandler()` when the response can be constructed.
4. `sb_adblock_check_request()` also calls the same engine for offline policy checks. The current matcher uses the destination URL. The public request fields `source_url` and `resource_type` are reserved for contextual rules. [AdBlock design](docs/adblock.md) · [CEF and rule flow](docs/cef-and-adblock-rule-flow.md) · [VnExpress case study](docs/vnexpress-adblock.md)

## Repository structure

| Path | Responsibility |
| --- | --- |
| `CMakeLists.txt` | Root CMake entry for the SDK. The Qt client has an independent build. |
| `secure-browser-sdk/include/secure_browser/` | Public C headers `secure_browser.h`, `adblock.h`, and `browser.h`. |
| `secure-browser-sdk/src/api/`, `src/sdk_instance.h` | C API implementations and private SDK instance. The `src/` path here is relative to the SDK directory. |
| `secure-browser-sdk/src/security/`, `src/adblock/` | Security module ownership, engine, parser, URL normalization, matcher, and rule storage. |
| `secure-browser-sdk/src/browser/` | CEF runtime, browser manager, adapter, and request interception. |
| `secure-browser-sdk/cmake/`, `examples/` | CEF discovery, installed package template, subprocess entry point, and example C client. |
| `secure-browser-client-qt/ui/`, `cmake/` | Qt source and Designer form, plus the EasyList import script. The client root holds the two checked-in `.rules` inputs and CMake preset. |
| `demo/python/`, `demo/rust/`, `scripts/` | FFI smoke demos and commands for rebuilding and installing the SDK. |
| `req.md`, `rule_coding/`, `docs/` | Requirements, C++ naming guidance, and architecture, build, test, and handoff documentation. |
| `build*/`, `stage/`, `third_party/` | Local build output, installed SDKs, and unpacked dependencies. These are ignored at the repository root. |

## Recent implementation changes

- `54abf33` added Python and Rust policy demos, rebuild/install scripts, and the Qt EasyList importer with built-in local defaults. It also updated rule matching and indexing, replaced ternary expressions in project C/C++, and expanded build, C API, and CEF lifecycle documentation. The current adapter blockers are tracked below.
- `ec3c1ab` packaged the SDK browser runtime and added the standalone Qt client that links to the installed package.
- `0104902` added native Chromium child-window embedding to the earlier Qt application. [Changelog](CHANGELOG.md) · [C++ and CEF internals](docs/sdk-cpp-and-cef-internals.md)

## Build and test

Run commands from the repository root. Use CMake 3.24 or newer and Ninja. The core SDK uses C++17. The browser build also needs Linux x86_64, C++20, the supported CEF 158 minimal distribution, and X11 development files. Qt requires Qt 6.2 Widgets or newer and an X11 or XWayland desktop for the native child window. [Build commands](docs/build-commands.md) · [Build configuration and artifacts](docs/build-configuration.md)

### Core SDK and a deterministic policy smoke test

```bash
cmake -S secure-browser-sdk -B build/sdk-core -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DSB_BUILD_BROWSER=OFF -DSB_BUNDLE_CEF=OFF
cmake --build build/sdk-core --parallel
cmake --install build/sdk-core --prefix "$PWD/build/sdk-core-install"
SECURE_BROWSER_SDK_ROOT="$PWD/build/sdk-core-install" python3 demo/python/main.py
```

The smoke demo should print `SDK handle: OK | https://ads.example.test/banner.js -> BLOCK`. For changes to matching or the C API, also verify exact URL and domain exemptions, prefix behavior, invalid reload preserving the active set, ON/OFF decisions, stats, and concurrent request/reload behavior when relevant. [Python demo](demo/python/README.md) · [SDK testing guide](docs/sdk-development-guide.md)

### Browser SDK and Qt client

Fix or account for the browser build blockers before attempting a fresh browser package. The SDK uses the extracted CEF distribution in `third_party/` or an explicitly configured `CEF_ROOT`.

```bash
./scripts/rebuild-sdk.sh
./scripts/install-sdk.sh
(
  cd secure-browser-client-qt
  cmake --preset desktop
  cmake --build --preset desktop --parallel
)
./secure-browser-client-qt/build/desktop/bin/secure_browser_qt_client \
  --rules "$PWD/secure-browser-client-qt/adblock.rules" \
  --url https://ads.example.test/
```

With the sample rule, the browser should display its local blocked page and increment `Blocked`. Toggle AdBlock to reload and check that the count no longer rises while disabled. An installed package from an older build can exercise the client but gives no evidence that the current SDK source compiles or links. For offline Qt builds, configure `-DSB_EASYLIST_SOURCE=/absolute/path/to/easylist.txt`. Use `update_easylist` to refresh the generated rule file and restart the client to load it. [Qt run instructions](secure-browser-client-qt/README.md) · [SDK browser example](secure-browser-sdk/CLIENT_GUIDE.md)

## Known issues and limitations

- A stray `gì` token at the end of `cef_adapter.h` currently fails compilation. `CefAdapter::OnPaint()` also has an override declaration without a definition. A previous strict linker check confirmed the missing symbol in the shared adapter's virtual table. [Adapter header](secure-browser-sdk/src/browser/cef_adapter.h) · [Prior link verification](docs/sdk-cpp-and-cef-internals.md#7-tình-trạng-source-browser-khi-đối-chiếu)
- The current implementation supports one browser handle per SDK instance and one attempted CEF initialization after configuration validation per process. On Linux, runtime use depends on working X11/XWayland for the Qt host, CEF resources at the expected paths, and a configured Chromium sandbox. [Runtime and lifecycle](docs/sdk-cpp-and-cef-internals.md) · [Packaged SDK guide](secure-browser-sdk/CLIENT_GUIDE.md)
- EasyList import only translates compatible domain entries, with conservative handling of recognized overlapping exceptions. The SDK performs network filtering and has no cosmetic or contextual filtering implementation. In the previously checked rule build, `scdn.eclick.vn` and eClick files served from a general VnExpress CDN were allowed. Live request coverage varies across sessions and installed rule sets. [Importer](secure-browser-client-qt/cmake/ImportEasyList.cmake) · [VnExpress analysis](docs/vnexpress-adblock.md)
- The current repository uses manual and demo smoke checks. Linux x86_64 is the implemented CEF build target. Cross-platform browser validation and future security policies remain work items. [Current task status](docs/task_status.md)

## Pending work and next steps

1. Repair the adapter in a separate implementation task, verify a fresh browser SDK compile and link, then install it and perform the Qt X11 smoke test. Verify windowed and OSR paths with appropriate hosts before claiming those modes work from the current source.
2. Recheck VnExpress on a working browser build, compare actual request decisions with the loaded rules, and evaluate narrow rule changes against navigation and legitimate CDN resources.
3. Pursue wider platform validation and additional security modules when scoped. Keep the C ABI, per-feature policy ownership, and request lifecycle boundaries in place. The live queue and verification details are in [docs/task_status.md](docs/task_status.md).
