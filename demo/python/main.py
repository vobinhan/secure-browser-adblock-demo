import ctypes as C
import os
from pathlib import Path

SB_OK = 0
SB_DECISION_BLOCK = 1
SB_RESOURCE_OTHER = 0


class Request(C.Structure):
    _fields_ = [
        ("url", C.c_char_p),
        ("source_url", C.c_char_p),
        ("resource_type", C.c_int),
    ]


def require_ok(operation, status):
    if status != SB_OK:
        raise RuntimeError(f"{operation} returned status {status}")


def main():
    demo_dir = Path(__file__).resolve().parents[1]
    default_root = demo_dir.parent / "stage/secure-browser-sdk-browser-1.1.0-linux-x86_64"
    sdk_root = Path(os.environ.get("SECURE_BROWSER_SDK_ROOT", str(default_root)))
    library_path = sdk_root.expanduser().resolve() / "lib/libsecure_browser.so"
    try:
        sdk = C.CDLL(str(library_path))
    except OSError as exc:
        raise SystemExit(f"Could not load the SDK from {library_path}: {exc}") from exc

    sdk.sb_sdk_create.argtypes = [C.c_void_p, C.POINTER(C.c_void_p)]
    sdk.sb_sdk_create.restype = C.c_int
    sdk.sb_sdk_destroy.argtypes = [C.c_void_p]
    sdk.sb_sdk_destroy.restype = None
    sdk.sb_adblock_load_rules.argtypes = [C.c_void_p, C.c_char_p, C.POINTER(C.c_uint64)]
    sdk.sb_adblock_load_rules.restype = C.c_int
    sdk.sb_adblock_check_request.argtypes = [C.c_void_p, C.POINTER(Request), C.POINTER(C.c_int)]
    sdk.sb_adblock_check_request.restype = C.c_int

    handle = C.c_void_p()
    require_ok("sb_sdk_create", sdk.sb_sdk_create(None, C.byref(handle)))
    if not handle.value:
        raise RuntimeError("sb_sdk_create returned a null handle")

    try:
        rules_path = os.fsencode(demo_dir / "adblock.rules")
        line_error = C.c_uint64()
        status = sdk.sb_adblock_load_rules(handle, rules_path, C.byref(line_error))
        require_ok(f"sb_adblock_load_rules (line {line_error.value})", status)

        url = b"https://ads.example.test/banner.js"
        request = Request(url, None, SB_RESOURCE_OTHER)
        decision = C.c_int()
        status = sdk.sb_adblock_check_request(handle, C.byref(request), C.byref(decision))
        require_ok("sb_adblock_check_request", status)
        if decision.value != SB_DECISION_BLOCK:
            raise RuntimeError(f"Expected BLOCK, got decision {decision.value}")
        print(f"SDK handle: OK | {url.decode()} -> BLOCK")
    finally:
        sdk.sb_sdk_destroy(handle)


if __name__ == "__main__":
    main()
