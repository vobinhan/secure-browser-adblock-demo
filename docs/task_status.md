# Task status

**Reviewed application snapshot** — `main` at `54abf3320c8d6c0e0a1c55f82868f7b98f462d00`. Use `git rev-parse HEAD` for the exact handoff revision. [Project context](../PROJECT_CONTEXT.md) · [Changelog](../CHANGELOG.md)

## Completed

- Created the shared Codex IDE and ChatGPT handoff and added the per-task documentation requirements in `AGENTS.md`.
- Reviewed the SDK and Qt client structure, C API, CEF lifecycle, and AdBlock rules and request flow against the application snapshot.

## Verification

| Check | Result |
| --- | --- |
| Fresh Release SDK core | Configure, build, and install passed with `SB_BUILD_BROWSER=OFF` and `SB_BUNDLE_CEF=OFF`. Both static and shared libraries were produced. |
| Python policy demo | Passed against the fresh core package. The demo created a handle, loaded its sample rule, and reported `https://ads.example.test/banner.js -> BLOCK`. |
| Fresh bundled CEF build | Configure passed. A targeted build of the browser manager stopped at `cef_adapter.h` because `gì` does not name a type. This confirmed the source-level compile blocker. |
| Browser linking and runtime | Current browser link and runtime checks are blocked by the compile error. Earlier strict link verification identified the missing `CefAdapter::OnPaint()` definition. See [CEF internals](sdk-cpp-and-cef-internals.md#7-tình-trạng-source-browser-khi-đối-chiếu). |
| Qt and examples | A prior review built the Qt client and the C example against an installed browser SDK in `stage/`. Current Qt browser smoke, Rust execution, and live VnExpress request capture remain unverified for this handoff. |

## Pending implementation

| Priority | Task | Completion evidence |
| --- | --- | --- |
| Next | Restore a clean CEF adapter build. Correct the stray header token and reconcile the `OnPaint()` declaration with the supported public OSR behavior. [CEF adapter](../secure-browser-sdk/src/browser/cef_adapter.h) | Fresh browser SDK build and link succeed. A C or Qt client links against the freshly installed package. |
| After the CEF build is restored | Exercise Qt X11 embedding, navigation, AdBlock ON/OFF and counters, and full browser shutdown. Verify the standalone window and OSR routes with hosts that exercise them. [Build and demo instructions](build-commands.md) | Use the freshly installed SDK and record per-mode results, including any X11, resource, or sandbox dependency. |
| After browser smoke | Confirm live VnExpress request and rule coverage. Check `scdn.eclick.vn` and shared CDN paths before deciding on targeted rule changes. [VnExpress case study](vnexpress-adblock.md) | Record actual requests and decisions, the loaded rule snapshot, and an ordinary page navigation check. |
| Future scope | Validate target platforms beyond the current Linux x86_64 CEF build. Specify and implement additional security policies as requested. [Requirements](../req.md) | Document platform support and test each added policy through its SDK and browser integration entry points. |
