"""Read a single raw manifest on stdin. Use the project library, never a file from a character pack."""
import ctypes as c
import json
import os
from pathlib import Path
import sys


class PackInfo(c.Structure):
    # PvPackInfo, libs/contracts/pet_core.h, Pack API 2.
    _fields_ = [(field, c.c_uint32) for field in (
        "schema", "cell", "columns", "rows", "baseline", "physical_count",
        "logical_count", "clip_count", "menu_count", "zone_count",
    )] + [("atlas_sha256", c.c_uint8 * 32), ("portrait_sha256", c.c_uint8 * 32)]


def validate(raw):
    library = {"darwin": "libpet_core.dylib", "win32": "pet_core.dll"}.get(sys.platform, "libpet_core.so")
    root = Path(__file__).resolve().parents[2]
    target = root / os.environ.get("CARGO_TARGET_DIR", "target")
    core = c.CDLL(str(target / "release" / library))
    if core.pv_version() != 2 or core.pv_pack_api_version() != 2 or c.sizeof(PackInfo) != 104:
        sys.exit("expected ABI 2 and Pack API 2")
    core.pv_pack_create.argtypes = [c.c_char_p, c.c_uint32, c.POINTER(c.c_void_p),
                                    c.POINTER(PackInfo), c.c_char_p, c.c_uint32]
    core.pv_pack_create.restype = c.c_int32
    core.pv_pack_uses_tile.argtypes = [c.c_void_p, c.c_uint32]
    core.pv_pack_uses_tile.restype = c.c_uint32
    core.pv_pack_close.argtypes = [c.c_void_p]
    core.pv_pack_close.restype = None

    handle, info, error = c.c_void_p(), PackInfo(), c.create_string_buffer(256)
    status = core.pv_pack_create(raw, len(raw), c.byref(handle), c.byref(info), error, len(error))
    if status != 0:
        sys.exit(f"manifest.json ({status}) {error.value.decode('utf-8')}")
    try:
        if not handle or info.schema != 4 or not 1 <= info.physical_count <= 4096:
            sys.exit("incompatible pack data")
        return [i for i in range(info.physical_count) if core.pv_pack_uses_tile(handle, i)]
    finally:
        core.pv_pack_close(handle)


if __name__ == "__main__":
    try:
        print(json.dumps(validate(sys.stdin.buffer.read(1_048_577))))
    except (OSError, AttributeError):
        sys.exit("pet_core unavailable. Run cargo build --offline --locked --release -p pet_core")
