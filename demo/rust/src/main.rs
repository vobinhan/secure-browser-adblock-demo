use std::ffi::{c_char, c_int, c_void, CString};
use std::os::unix::ffi::OsStrExt;
use std::path::PathBuf;
use std::process::ExitCode;
use std::ptr::{self, NonNull};

const SB_OK: c_int = 0;
const SB_DECISION_BLOCK: c_int = 1;
const SB_RESOURCE_OTHER: c_int = 0;

#[repr(C)]
struct SbSdk {
    _opaque: [u8; 0],
}

#[repr(C)]
struct Request {
    url: *const c_char,
    source_url: *const c_char,
    resource_type: c_int,
}

extern "C" {
    fn sb_sdk_create(config: *const c_void, sdk: *mut *mut SbSdk) -> c_int;
    fn sb_sdk_destroy(sdk: *mut SbSdk);
    fn sb_adblock_load_rules(sdk: *mut SbSdk, path: *const c_char, line_error: *mut u64) -> c_int;
    fn sb_adblock_check_request(
        sdk: *mut SbSdk,
        request: *const Request,
        decision: *mut c_int,
    ) -> c_int;
}

struct SdkHandle(NonNull<SbSdk>);

impl Drop for SdkHandle {
    fn drop(&mut self) {
        unsafe { sb_sdk_destroy(self.0.as_ptr()) };
    }
}

fn run() -> Result<(), String> {
    let mut handle = ptr::null_mut();
    let status = unsafe { sb_sdk_create(ptr::null(), &mut handle) };
    if status != SB_OK {
        return Err(format!("sb_sdk_create returned status {status}"));
    }
    let sdk = SdkHandle(NonNull::new(handle).ok_or("sb_sdk_create returned a null handle")?);

    let rules = PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("../adblock.rules");
    let rules_path = CString::new(rules.as_os_str().as_bytes()).map_err(|error| error.to_string())?;
    let mut line_error = 0;
    let status =
        unsafe { sb_adblock_load_rules(sdk.0.as_ptr(), rules_path.as_ptr(), &mut line_error) };
    if status != SB_OK {
        return Err(format!(
            "sb_adblock_load_rules returned status {status} at line {line_error}"
        ));
    }

    const URL: &str = "https://ads.example.test/banner.js";
    let url = CString::new(URL).map_err(|error| error.to_string())?;
    let request = Request {
        url: url.as_ptr(),
        source_url: ptr::null(),
        resource_type: SB_RESOURCE_OTHER,
    };
    let mut decision = 0;
    let status = unsafe { sb_adblock_check_request(sdk.0.as_ptr(), &request, &mut decision) };
    if status != SB_OK {
        return Err(format!("sb_adblock_check_request returned status {status}"));
    }
    if decision != SB_DECISION_BLOCK {
        return Err(format!("Expected BLOCK, got decision {decision}"));
    }
    println!("SDK handle: OK | {URL} -> BLOCK");
    Ok(())
}

fn main() -> ExitCode {
    match run() {
        Ok(()) => ExitCode::SUCCESS,
        Err(error) => {
            eprintln!("{error}");
            ExitCode::FAILURE
        }
    }
}
