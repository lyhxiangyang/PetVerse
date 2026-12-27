fn main() {
    for file in ["../../shared", "../../out/web"] {
        println!("cargo:rerun-if-changed={file}");
    }
    cc::Build::new()
        .file("../../shared/PetHost.m")
        .file("../../shared/PetPack.m")
        .flag("-fobjc-arc")
        .compile("pethost");
    println!("cargo:rustc-link-lib=framework=AppKit");
    tauri_build::build();
}
