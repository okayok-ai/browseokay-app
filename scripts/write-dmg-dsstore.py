#!/usr/bin/env python3
"""Zero-dependency Finder .DS_Store writer for Browseokay styled macOS DMGs."""

import argparse
import os
import plistlib
import struct
import sys
import unicodedata

APPLE_TO_UNIX_EPOCH_OFFSET = 2082844800  # seconds between 1904-01-01 and 1970-01-01
DS_STORE_SIZE = 15364
DS_STORE_LEAF_OFFSET = 4100
DS_STORE_LEAF_CAPACITY = 3840

# Clean Bud1 template runs (compatible with Finder & LinusU/node-ds-store).
_TEMPLATE_RUNS = (
    (3, b"\x01Bud1\x00\x00 "),
    (14, b"\x08"),
    (18, b" "),
    (22, b"\x10\x0c"),
    (46, b"\x08"),
    (50, b"\x08"),
    (71, b"\x02"),
    (79, b"\x07"),
    (83, b"\x01\x00\x00\x10"),
    (2055, b"\x01"),
    (2062, b"\x08\x0b"),
    (3111, b"\x01"),
    (3115, b" "),
    (3119, b"\x01"),
    (3123, b"@"),
    (3127, b"\x01"),
    (3131, b"\x80"),
    (3135, b"\x01\x00\x00\x01"),
    (3143, b"\x01\x00\x00\x02"),
    (3151, b"\x01\x00\x00\x04"),
    (3163, b"\x01\x00\x00\x10"),
    (3171, b"\x01\x00\x00 "),
    (3179, b"\x01\x00\x00@"),
    (3187, b"\x01\x00\x00\x80"),
    (3195, b"\x01\x00\x01"),
    (3203, b"\x01\x00\x02"),
    (3211, b"\x01\x00\x04"),
    (3219, b"\x01\x00\x08"),
    (3227, b"\x01\x00\x10"),
    (3235, b"\x01\x00 "),
    (3243, b"\x01\x00@"),
    (3251, b"\x01\x00\x80"),
    (3259, b"\x01\x01"),
    (3267, b"\x01\x02"),
    (3275, b"\x01\x04"),
    (3283, b"\x01\x08"),
    (3291, b"\x01\x10"),
    (3299, b"\x01 "),
    (3307, b"\x01@"),
    (8199, b"\x03"),
    (8206, b" \x0b"),
    (8211, b"E\x00\x00\x10\x0c"),
    (9231, b"\x01\x04DSDB"),
    (9240, b"\x01"),
    (9264, b"\x02"),
    (9268, b" "),
    (9272, b"`"),
    (9280, b"\x01"),
    (9284, b"\x80"),
    (9288, b"\x01\x00\x00\x01"),
    (9296, b"\x01\x00\x00\x02"),
    (9304, b"\x01\x00\x00\x04"),
    (9312, b"\x02\x00\x00\x08"),
    (9319, b"("),
    (9324, b"\x01\x00\x000"),
    (9336, b"\x01\x00\x00@"),
    (9344, b"\x01\x00\x00\x80"),
    (9352, b"\x01\x00\x01"),
    (9360, b"\x01\x00\x02"),
    (9368, b"\x01\x00\x04"),
    (9376, b"\x01\x00\x08"),
    (9384, b"\x01\x00\x10"),
    (9392, b"\x01\x00 "),
    (9400, b"\x01\x00@"),
    (9408, b"\x01\x00\x80"),
    (9416, b"\x01\x01"),
    (9424, b"\x01\x02"),
    (9432, b"\x01\x04"),
    (9440, b"\x01\x08"),
    (9448, b"\x01\x10"),
    (9456, b"\x01 "),
    (9464, b"\x01@"),
)


def find_volume_root(target_path: str) -> str:
    cur = os.path.realpath(target_path)
    cur_stat = os.stat(cur)
    while True:
        parent = os.path.realpath(os.path.join(cur, ".."))
        parent_stat = os.stat(parent)
        if parent_stat.st_dev != cur_stat.st_dev or parent_stat.st_ino == cur_stat.st_ino:
            return cur
        cur = parent
        cur_stat = parent_stat


def encode_mac_alias_v2(target_path: str, volume_name: str) -> bytes:
    abs_target = os.path.realpath(target_path)
    parent_path = os.path.dirname(abs_target)
    target_stat = os.stat(abs_target)
    parent_stat = os.stat(parent_path)
    volume_path = find_volume_root(abs_target)
    volume_stat = os.stat(volume_path)

    vol_bytes = volume_name.encode("utf-8")
    if len(vol_bytes) > 27:
        raise ValueError(f"DMG volume name exceeds 27 UTF-8 bytes: {volume_name!r}")

    filename = os.path.basename(abs_target)
    file_bytes = filename.encode("utf-8")
    if len(file_bytes) > 63:
        raise ValueError(f"Background filename exceeds 63 UTF-8 bytes: {filename!r}")

    vol_created = max(0, round(volume_stat.st_ctime) + APPLE_TO_UNIX_EPOCH_OFFSET)
    file_created = max(0, round(target_stat.st_ctime) + APPLE_TO_UNIX_EPOCH_OFFSET)
    target_type = 1 if os.path.isdir(abs_target) else 0
    vol_type = 0 if volume_path == "/" else 5  # 'local' or 'other'

    rel_path = abs_target[len(volume_path):]
    if not rel_path.startswith("/"):
        rel_path = "/" + rel_path

    filename_u16 = filename.encode("utf-16-be")
    volname_u16 = volume_name.encode("utf-16-be")
    parent_name_utf8 = os.path.basename(parent_path).encode("utf-8")
    rel_path_utf8 = rel_path.encode("utf-8")
    vol_path_utf8 = f"/Volumes/{volume_name}".encode("utf-8")

    extras = [
        (0, parent_name_utf8),
        (1, struct.pack(">I", parent_stat.st_ino & 0xFFFFFFFF)),
        (14, struct.pack(">H", len(filename_u16) // 2) + filename_u16),
        (15, struct.pack(">H", len(volname_u16) // 2) + volname_u16),
        (18, rel_path_utf8),
        (19, vol_path_utf8),
    ]

    extra_buf = bytearray()
    for tag, payload in extras:
        extra_buf.extend(struct.pack(">hH", tag, len(payload)))
        extra_buf.extend(payload)
        if len(payload) % 2 == 1:
            extra_buf.append(0)
    extra_buf.extend(struct.pack(">hH", -1, 0))

    total_len = 150 + len(extra_buf)
    header = bytearray(150)
    struct.pack_into(">IHH", header, 0, 0, total_len, 2)
    struct.pack_into(">H", header, 8, target_type)
    header[10] = len(vol_bytes)
    header[11:11 + len(vol_bytes)] = vol_bytes
    struct.pack_into(">I", header, 38, vol_created)
    header[42:44] = b"H+"
    struct.pack_into(">HI", header, 44, vol_type, parent_stat.st_ino & 0xFFFFFFFF)
    header[50] = len(file_bytes)
    header[51:51 + len(file_bytes)] = file_bytes
    struct.pack_into(">II", header, 114, target_stat.st_ino & 0xFFFFFFFF, file_created)
    struct.pack_into(">hhIH", header, 130, -1, -1, 0x00000D02, 0x0000)

    return bytes(header) + bytes(extra_buf)


def build_entry(filename: str, structure_id: str, data_type: str, blob: bytes) -> tuple[str, str, bytes]:
    norm_name = unicodedata.normalize("NFD", filename)
    name_u16 = norm_name.encode("utf-16-be")
    char_len = len(name_u16) // 2
    rec = (
        struct.pack(">I", char_len)
        + name_u16
        + structure_id.encode("ascii")
        + data_type.encode("ascii")
        + blob
    )
    return (norm_name, structure_id, rec)


def bplist_blob(obj: dict) -> bytes:
    raw = plistlib.dumps(obj, fmt=plistlib.FMT_BINARY, sort_keys=False)
    return struct.pack(">I", len(raw)) + raw


def write_ds_store(
    mount_dir: str,
    volname: str,
    rel_bg_path: str,
    width: int,
    height: int,
    icon_size: int,
    items: list[tuple[str, int, int]],
    win_x: int,
    win_y: int,
) -> None:
    bg_abs = os.path.join(mount_dir, rel_bg_path)
    if not os.path.exists(bg_abs):
        raise FileNotFoundError(f"DMG background image missing at {bg_abs}")

    alias_bytes = encode_mac_alias_v2(bg_abs, volname)

    bwsp = {
        "ContainerShowSidebar": True,
        "ShowPathbar": False,
        "ShowSidebar": True,
        "ShowStatusBar": False,
        "ShowTabView": False,
        "ShowToolbar": False,
        "SidebarWidth": 0,
        "WindowBounds": f"{{{{{win_x}, {win_y}}}, {{{width}, {height + 22}}}}}",
    }

    icvp = {
        "backgroundType": 2,
        "backgroundColorRed": 1.0,
        "backgroundColorGreen": 1.0,
        "backgroundColorBlue": 1.0,
        "showIconPreview": True,
        "showItemInfo": False,
        "textSize": 12.0,
        "iconSize": float(icon_size),
        "viewOptionsVersion": 1,
        "gridSpacing": 100.0,
        "gridOffsetX": 0.0,
        "gridOffsetY": 0.0,
        "labelOnBottom": True,
        "arrangeBy": "none",
        "backgroundImageAlias": alias_bytes,
    }

    entries = [
        build_entry(".", "vSrn", "long", struct.pack(">I", 1)),
        build_entry(".", "bwsp", "blob", bplist_blob(bwsp)),
        build_entry(".", "icvp", "blob", bplist_blob(icvp)),
    ]
    for name, x, y in items:
        iloc_blob = struct.pack(">III", 16, x, y) + bytes.fromhex("FFFFFF0000000000")
        entries.append(build_entry(name, "Iloc", "blob", iloc_blob))

    # TN1150 sorts HFS+ filenames case-insensitively on NFD UTF-16 code units.
    entries.sort(key=lambda item: (item[0].upper(), item[1]))

    leaf = bytearray(DS_STORE_LEAF_CAPACITY)
    struct.pack_into(">II", leaf, 0, 0, len(entries))
    pos = 8
    for _, _, rec in entries:
        if pos + len(rec) > DS_STORE_LEAF_CAPACITY:
            raise ValueError(f".DS_Store leaf block overflow ({pos + len(rec)} > {DS_STORE_LEAF_CAPACITY})")
        leaf[pos:pos + len(rec)] = rec
        pos += len(rec)

    buf = bytearray(DS_STORE_SIZE)
    for offset, data in _TEMPLATE_RUNS:
        buf[offset:offset + len(data)] = data

    struct.pack_into(">I", buf, 76, len(entries))
    buf[DS_STORE_LEAF_OFFSET:DS_STORE_LEAF_OFFSET + DS_STORE_LEAF_CAPACITY] = leaf

    out_path = os.path.join(mount_dir, ".DS_Store")
    with open(out_path, "wb") as f:
        f.write(buf)
    verify_ds_store(out_path, len(entries))


def verify_ds_store(ds_path: str, expected_count: int) -> None:
    data = open(ds_path, "rb").read()
    if len(data) != DS_STORE_SIZE or data[4:8] != b"Bud1":
        raise ValueError(f"Invalid .DS_Store header in {ds_path}")
    p, cnt = struct.unpack_from(">II", data, DS_STORE_LEAF_OFFSET)
    if p != 0 or cnt != expected_count:
        raise ValueError(f"Unexpected .DS_Store leaf header: P={p}, count={cnt}")
    pos = DS_STORE_LEAF_OFFSET + 8
    for _ in range(cnt):
        nlen, = struct.unpack_from(">I", data, pos)
        pos += 4
        data[pos:pos + nlen * 2].decode("utf-16-be")
        pos += nlen * 2
        sid = data[pos:pos + 4].decode("ascii")
        pos += 4
        dtype = data[pos:pos + 4].decode("ascii")
        pos += 4
        if dtype == "long":
            pos += 4
        elif dtype == "blob":
            blen, = struct.unpack_from(">I", data, pos)
            pos += 4
            blob = data[pos:pos + blen]
            pos += blen
            if sid == "Iloc" and blen != 16:
                raise ValueError(f"Iloc blob must be 16 bytes, got {blen}")
            if blob.startswith(b"bplist00"):
                plistlib.loads(blob)
        else:
            raise ValueError(f"Unexpected .DS_Store record type {dtype!r}")


def parse_item(raw: str) -> tuple[str, int, int]:
    parts = raw.rsplit(":", 2)
    if len(parts) != 3:
        raise argparse.ArgumentTypeError(f"Expected NAME:X:Y, got {raw!r}")
    return parts[0], int(parts[1]), int(parts[2])


def main() -> int:
    parser = argparse.ArgumentParser(description="Write Finder .DS_Store for Browseokay DMG")
    parser.add_argument("--mount", required=True, help="Mounted DMG root directory")
    parser.add_argument("--volname", required=True, help="HFS+ DMG volume name")
    parser.add_argument("--background", required=True, help="Relative path to background inside mount")
    parser.add_argument("--width", type=int, default=660)
    parser.add_argument("--height", type=int, default=400)
    parser.add_argument("--icon-size", type=int, default=150)
    parser.add_argument("--win-x", type=int, default=200)
    parser.add_argument("--win-y", type=int, default=120)
    parser.add_argument("--item", action="append", type=parse_item, required=True)
    args = parser.parse_args()

    write_ds_store(
        mount_dir=args.mount,
        volname=args.volname,
        rel_bg_path=args.background,
        width=args.width,
        height=args.height,
        icon_size=args.icon_size,
        items=args.item,
        win_x=args.win_x,
        win_y=args.win_y,
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
