use std::{env, path::PathBuf};

fn main() {
    println!("cargo:rerun-if-env-changed=SECURE_BROWSER_SDK_ROOT");

    let sdk_root = env::var_os("SECURE_BROWSER_SDK_ROOT")
        .map(PathBuf::from)
        .unwrap_or_else(|| {
            PathBuf::from(env!("CARGO_MANIFEST_DIR"))
                .join("../../stage/secure-browser-sdk-browser-1.1.0-linux-x86_64")
        });
    let lib_dir = sdk_root.join("lib").canonicalize().unwrap_or_else(|error| {
        panic!("Could not find SDK at {}: {error}", sdk_root.display())
    });
    let library = lib_dir.join("libsecure_browser.so");
    assert!(library.is_file(), "Missing SDK library: {}", library.display());

    println!("cargo:rustc-link-search=native={}", lib_dir.display());
    println!("cargo:rustc-link-lib=dylib=secure_browser");
    println!("cargo:rustc-link-arg=-Wl,-rpath,{}", lib_dir.display());
}
