use serde_json::Value;
use std::ffi::{c_char, c_int, c_void, CStr, CString};
use std::sync::OnceLock;
use tauri::{ActivationPolicy, Manager, WebviewWindow};

static WINDOW: OnceLock<WebviewWindow> = OnceLock::new();

// PetHost only handles NSWindow chrome, interaction and diagnostic output.
// The local WebView owns the PixiJS/WebGL surface and the frame clock.
extern "C" {
    fn PetInstall(window: *mut c_void, callback: extern "C" fn(c_int)) -> c_int;
    fn PetOptions() -> *const c_char;
    fn PetReady(info: *const c_char);
    fn PetProof(tile: c_int, base64: *const c_char);
    fn PetFinish(timeline: *const c_char);
    fn PetError(message: *const c_char);
}

extern "C" fn action(code: c_int) {
    let Some(window) = WINDOW.get() else { return };
    if code == -2 {
        window.app_handle().exit(0);
    } else if window.eval(format!("window.petAction?.({code})")).is_err() {
        window.app_handle().exit(1);
    }
}

#[tauri::command]
fn options() -> Value {
    // PetInstall retains a non-null JSON string until the window is destroyed.
    let config = unsafe { CStr::from_ptr(PetOptions()) };
    serde_json::from_slice(config.to_bytes()).expect("invalid app options")
}

#[tauri::command]
fn report(kind: &str, data: Value) -> Result<(), String> {
    let json = CString::new(data.to_string()).map_err(|e| e.to_string())?;
    // Commands are synchronous on the macOS event thread. PetHost copies these bytes.
    match kind {
        "ready" => unsafe { PetReady(json.as_ptr()) },
        "end" => unsafe { PetFinish(json.as_ptr()) },
        "error" => unsafe { PetError(json.as_ptr()) },
        _ => return Err("Unknown report".into()),
    }
    Ok(())
}

#[tauri::command]
fn proof(tile: i32, image: &str) -> Result<(), String> {
    let bytes = CString::new(image).map_err(|e| e.to_string())?;
    unsafe { PetProof(tile, bytes.as_ptr()) };
    Ok(())
}

fn main() {
    let mut app = tauri::Builder::default()
        .setup(|app| {
            app.set_activation_policy(ActivationPolicy::Accessory);
            let window = app.get_webview_window("main").expect("main webview");
            let native = window.ns_window()?;
            WINDOW.set(window).expect("duplicate window");
            // The native handle belongs to this retained Tauri window.
            if unsafe { PetInstall(native, action) } == 0 {
                return Err("Invalid desktop pet manifest".into());
            }
            Ok(())
        })
        .invoke_handler(tauri::generate_handler![options, report, proof])
        .build(tauri::generate_context!())
        .expect("Tauri runtime");
    // Tao requests activation while launching. Use accessory mode only after that step.
    app.set_activation_policy(ActivationPolicy::Prohibited);
    app.run(|_, _| {});
}
