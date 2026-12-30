"""Read a single raw manifest on stdin. Use the project library, never a file from a character pack.

Schema 6/7 validation belongs to pv_pack_create, including each independent
roam.fly / roam.hop group. Its three direct clips are ready (non-looping,
exactly 620 ms), up (loop: true) and down (non-looping, at most 2000 ms).
A malformed group returns -6, an unknown clip -5. Keep the original JSON
bytes intact so duplicate keys and malformed numbers reach the compiler.
Return used tiles, Ledge API 1 physical pairs and direct chain/bubble capabilities.
Only the caller that verified the PNG bytes can check visible differences.
"""
import ctypes as c
import json
import os
from pathlib import Path
import sys


class PackInfo(c.Structure):
    # PvPackInfo, libs/contracts/pet_core.h, Pack API 6.
    _fields_ = [(field, c.c_uint32) for field in (
        "schema", "cell", "columns", "rows", "baseline", "physical_count",
        "logical_count", "clip_count", "menu_count", "zone_count",
    )] + [("atlas_sha256", c.c_uint8 * 32), ("portrait_sha256", c.c_uint8 * 32)]


def ledge_pairs(core, handle, used):
    pairs = []
    for event in (*range(1701, 1707), *range(1711, 1715)):
        kind = c.c_uint32()
        cells = (c.c_uint32 * 2)()
        if core.pv_pack_capability(handle, event, c.byref(kind)) != 0:
            sys.exit(f"invalid capability for event {event}")
        status = core.pv_ledge_pair(handle, event, cells)
        if kind.value == 0 and status == -7 and not any(cells):
            continue
        if (kind.value != 1 or status != 0 or cells[0] == cells[1]
                or any(i not in used for i in cells)):
            sys.exit(f"invalid ledge pair for event {event}")
        pairs.append([event, *cells])
    return pairs


def direct_events(core, handle, codes):
    events = []
    for event in codes:
        kind = c.c_uint32()
        if core.pv_pack_capability(handle, event, c.byref(kind)) != 0 or kind.value not in (0, 1):
            sys.exit(f"invalid capability for event {event}")
        if kind.value == 1:
            events.append(event)
    return events


def validate(raw):
    library = {"darwin": "libpet_core.dylib", "win32": "pet_core.dll"}.get(sys.platform, "libpet_core.so")
    root = Path(__file__).resolve().parents[2]
    target = root / os.environ.get("CARGO_TARGET_DIR", "target")
    core = c.CDLL(str(target / "release" / library))
    if (core.pv_version() != 2 or core.pv_pack_api_version() != 6
            or core.pv_ledge_api_version() != 1 or core.pv_chain_api_version() != 1
            or core.pv_bubble_api_version() != 1 or c.sizeof(PackInfo) != 104):
        sys.exit("expected ABI 2, Pack API 6, Ledge API 1, Chain API 1 and Bubble API 1")
    core.pv_pack_create.argtypes = [c.c_char_p, c.c_uint32, c.POINTER(c.c_void_p),
                                    c.POINTER(PackInfo), c.c_char_p, c.c_uint32]
    core.pv_pack_create.restype = c.c_int32
    core.pv_pack_uses_tile.argtypes = [c.c_void_p, c.c_uint32]
    core.pv_pack_uses_tile.restype = c.c_uint32
    for func in (core.pv_pack_capability, core.pv_ledge_pair):
        func.argtypes = [c.c_void_p, c.c_uint32, c.POINTER(c.c_uint32)]
        func.restype = c.c_int32
    core.pv_pack_close.argtypes = [c.c_void_p]
    core.pv_pack_close.restype = None

    handle, info, error = c.c_void_p(), PackInfo(), c.create_string_buffer(256)
    status = core.pv_pack_create(raw, len(raw), c.byref(handle), c.byref(info), error, len(error))
    if status != 0:
        sys.exit(f"manifest.json ({status}) {error.value.decode('utf-8')}")
    try:
        if not handle or info.schema not in (6, 7) or not 1 <= info.physical_count <= 4096:
            sys.exit("incompatible pack data")
        used = [i for i in range(info.physical_count) if core.pv_pack_uses_tile(handle, i)]
        bubbles = direct_events(core, handle, (1901, 1902))
        if bubbles and (len(bubbles) != 2 or info.schema != 7):
            sys.exit("invalid bubble group")
        return {"schema": info.schema, "used": used, "pairs": ledge_pairs(core, handle, used),
                "chains": direct_events(core, handle, (1801, 1802)), "bubbles": bubbles}
    finally:
        core.pv_pack_close(handle)


if __name__ == "__main__":
    try:
        if sys.platform == "win32":
            import msvcrt
            msvcrt.setmode(sys.stdin.fileno(), os.O_BINARY)
        print(json.dumps(validate(sys.stdin.buffer.read(1_048_577))))
    except (OSError, AttributeError):
        sys.exit("pet_core unavailable. Run cargo build --offline --locked --release -p pet_core")
