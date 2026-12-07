#!/usr/bin/env python3
"""Build H9 Toolbox Firmware with the RAM module loader (offline experiment).

Outputs (build/):
  h9_toolbox_modules_OFFLINE_EXPERIMENT.fw  main flash: H9 Toolbox Firmware
      (S2 resource service) with Brick Breaker removed, the loader stub in its
      cave, the hold-Back hook pointed at the stub, and 8 KiB of RAM
      (0x29F00-0x2BEFF) taken from the stock heap for modules
  h9_modules.bin   the module bundle to upload to the "modules" slot
      (dist/doom/upload.mjs SLOTS.modules: directory 0xCC0000)
  h9_toolbox_modules-manifest.json

Modules: 0 = menu (C, JieLi clang in Docker), 1 = Brick Breaker (the
returning App Manager variant of the original game).

    python3 -I build.py --stock-image <app.bin> --stock-package <TD-H9-V1.0.38.fw>
JIELI_TOOLCHAIN selects the extracted JieLi toolchain (default: the bundled
toolchain/jieli/ folder after setup.sh).
"""

from __future__ import annotations

import argparse
from hashlib import sha256
import json
import os
import re
from pathlib import Path
import struct
import subprocess
import sys

ROOT = Path(__file__).resolve().parent
RESEARCH = ROOT.parent
TOOLS = RESEARCH / "brick-breaker" / "tools"
ISA = TOOLS / "pi32v2-isa"
sys.path.insert(0, str(ISA))
from pi32v2isa import asm, elf, ld, objdump, table  # noqa: E402

STOCK_SHA256 = "11a07bc0b7f23ba809451256004f26e31547f1c251bbbc5f02ef905c968f9cd3"
STOCK_PACKAGE_SHA256 = "c4d0beb5281f3a06d7a56083e1744b925f78ff9917c8364e006418ff0bbd0cd6"
# Base: H9 Toolbox Firmware (Brick Breaker + S2), resource-service --stage bb-s2.
H9TB_RAW = RESEARCH / "resource-service" / "build" / "h9_toolbox_firmware_NOT_FOR_FLASH.raw"
H9TB_APP_SHA256 = "1334a32c9ec3191ea0c8ca3f657331a5c5ce110a71185db1d075e7cd5d4a5ead"
H9TB_SECTORS = {0x5000, 0x62000, 0x8D000, 0xAA000, 0xAC000, 0xAE000, 0xAF000, 0xD9000}
BB_GAME_SHA256 = "19ab1b31a386634d04c964d748ceb838b773265e06ba842de0c3df8c25d0b536"

IMAGE_BASE = 0x01E00100
HOOK = 0x88906                       # my_app loop call, hooked by Brick Breaker
CAVE, TABLES = 0xA77F0, 0xA7E50      # Brick Breaker's game cave; S2 tables follow
OLD_LAUNCHER, SVC = 0xA9D9E, 0xA9E00  # Brick Breaker's launcher; S2 .svc follows
HEAP_END_SITE, HEAP_END_OLD = 0x05FA9E, bytes.fromhex("c5ff00bf0200")
# The serial / USB clone transport's write routine pointer (the literal 0x01E78348 loaded into the ops table in
# app+0x78A9E, "c2ff 4883 e701"): retargeted to the stub's ml_serial_write (src/stub.s explains why).
SERIAL_WRITE_SITE, SERIAL_WRITE_OLD = 0x78AA0, bytes.fromhex("4883e701")
STOCK_DISPATCH = 0x818F0
STOCK_DISPATCH_PROLOGUE = bytes.fromhex("7f04e292")
BACK_ACTION_CALL, STOCK_GNSS = 0x81FCA, 0x7E078
LOAD, SLOT_END = 0x29F00, 0x2BF00
TRACKER_RAM_START, TRACKER_RAM_END = 0x2B818 - 1408, 0x2B818   # modules/common/nav_target.h
APRS_BOOT_SITE = 0x88186
APRS_SERVICE_RAM = 0x29C00
RESIDENT_RAM = 0x29A00
CHANNEL_LABEL_RAM = 0x29900
BLE_KISS_RAM = 0x29880
BLE_KISS_CODE, BLE_KISS_CODE_END = 0xA3000, 0xA51A8
# Unified firmware draws a complete lossless copy of the native manual images,
# so the stock GMRS QR image at 0xA3000..0xA51A8 is free for the relocated
# Bluetooth and USB KISS bridge. The menu still calls the module's old entry
# table at 0xA5510, so each of those three slots keeps a jump to the new entry.
BLE_KISS_ENTRIES = (0xA5510, 0xA5514, 0xA5518)
# Staged modem data for the on-radio updater. Keep this reservation fixed: the
# combined pair zeroes it here and combine_rc4.py writes the modem image back.
BLE_KISS_MODEM_SPILL_START, BLE_KISS_MODEM_SPILL_END = 0xA6940, 0xA6F00
BLE_KISS_HOOKS = {
    0x5DCDE: "h9_ble_att_write",
    0x5DE56: "h9_ble_connected",
    0x870E0: "h9_ble_modem_frame",
    0x5DB86: "h9_ble_packet_begin",
    0x5DB8C: "h9_ble_packet_airtime",
    0x78BAA: "h9_usb_kiss_route",
}
CHANNEL_LABEL_SHIMS, CHANNEL_LABEL_SHIMS_END = 0x87C80, 0x87E38
TX_33CM_SHIMS, TX_33CM_SHIMS_END = 0x87E76, 0x87F64
TX_33CM_HOOKS = (
    (0x56616, bytes.fromhex("c5fff0c00000"), "ml_33cm_validate"),
    (0x5ACC2, bytes.fromhex("c0ff0085cf00"), "ml_33cm_tx_range"),
    (0x7DEDA, bytes.fromhex("04ec1630"), "ml_33cm_vfo_entry"),
)
# Pinned A/B Name + number row calls in all stock layouts.
CHANNEL_NAME_CALLS = ((0x6758E, 0x5A386, "ml_labels_draw_a"),
                      (0x67642, 0x5A44E, "ml_labels_draw_b"),
                      (0x5A59E, 0x5A386, "ml_labels_draw_a"),
                      (0x5A614, 0x5A44E, "ml_labels_draw_b"),
                      (0x59B24, 0x59908, "ml_labels_draw_classic"),
                      (0x59DEC, 0x59908, "ml_labels_draw_classic"),
                      (0x7AEAE, 0x59908, "ml_labels_draw_classic"),
                      (0x7AEDA, 0x59908, "ml_labels_draw_classic"),
                      (0x5A232, 0x5967C, "ml_labels_draw_tx_frequency"))
CHANNEL_CLONE_CALLS = ((0x5D018, 0xA51A8, "ml_labels_read"),
                       (0x5D122, 0xA5200, "ml_labels_write"))
CHANNEL_LABEL_EXPORTS = {
    "LABEL_FAR_TICK": "radio_label_display_tick", "LABEL_FAR_DRAW_A": "radio_label_draw_a",
    "LABEL_FAR_DRAW_B": "radio_label_draw_b", "LABEL_FAR_READ": "radio_label_clone_read",
    "LABEL_FAR_DRAW_CLASSIC": "radio_label_draw_classic",
    "LABEL_FAR_DRAW_TX_FREQUENCY": "radio_label_draw_tx_frequency",
    "LABEL_FAR_WRITE": "radio_label_clone_write",
}
RESIDENT_FLASH, RESIDENT_CPU = 0xFB000, 0x01EF6000
RESIDENT_TX_FLASH, RESIDENT_TX_CPU = 0xFA000, 0x01EF5000
RESIDENT_TX_HOOKS = 0x87B8C   # retired Morse code after the other dev helpers
# Normal my_app timer, native APRS key/payload/airtime, and asynchronous
# stock AF01 / external PTT entries to the same transmitter.
RESIDENT_TX_CALLS = (
    (0x87494, 0x82EB2, "ml_auto_timed"),
    (0x5C39C, 0x5AC68, "ml_auto_prepare"),
    (0x5C3A6, 0x5BE2C, "ml_auto_emit"),
    (0x5C3AC, 0x5C26C, "ml_auto_airtime"),
    (0x5DCDE, 0x5DACC, "ml_guarded_kiss"),
    (0x5DD0A, 0x5C44C, "ml_guarded_ptt"),
    (0x5E1BC, 0x5C44C, "ml_guarded_ptt"),
    (0x5DD10, 0x5CDF8, "ml_guarded_end"),
    (0x5E1C2, 0x5CDF8, "ml_guarded_end"),
)
# S2 control allowlist and pre-program erased-block check in the pinned bb-s2 base.
S2_WRITE_GUARDS = ((0xA52A4, 0xA542C, "ml_s2_allowed"),
                   (0xA535A, 0xA548E, "ml_s2_program_check"))
KISS_MANIFEST = RESEARCH / "kiss-tnc" / "main_kiss_patch.json"
KISS_MANIFEST_SHA256 = "2f9b8b2f155f762c2e4a5f13a8892429fcc0ab09dd755f2aa941e1abe1e58c74"
KISS_HELPER = 0xA7C7C
KISS_RESIDENT_HELPER = 0x84F88
KISS_CALLS = {0x5DB40: 0xA7CAA, 0x5DB6A: 0xA7CB6, 0x5DB86: 0xA7CE8, 0x870E0: 0xA7CF8}
FLASH_HELPERS = 0x85080   # after the relocated KISS helpers in the retired Morse code
FLASH_HELPERS_API = 5
FAR_MENU_FLASH, FAR_MENU_CPU = 0xEA000, 0x01EE5000
FAR_MENU_END = 0xFA000     # resident TX starts here in the dev build
# API 5 assigns one four-byte jump per export, in this order. Keep these
# addresses fixed for ABI 5 even when the implementation's layout changes.
FLASH_EXPORTS = (
    ("gfx_fill", 5), ("gfx_text", 7), ("gfx_wait_release", 0), ("gfx_wait_key", 0),
    ("h9_lcd_window", 4), ("h9_lcd_write", 2), ("h9_key", 0), ("h9_delay", 1),
    ("h9_led", 1), ("h9_usb_loader", 0), ("h9_reset", 0), ("memcpy", 3), ("memset", 3),
)
SLOT_DIRECTORY, SLOT_DATA, SLOT_LIMIT = 0xCC0000, 0xCC1000, 0xCE0000

BUNDLE_MAGIC, BUNDLE_VERSION = b"H9MODS01", 1
HEADER, ENTRY, NAME = 16, 32, 16
C_FLAGS = ["-target", "pi32v2", "-mcpu=r3", "-Oz", "-integrated-as", "-ffreestanding", "-fno-builtin",
           "-fno-common", "-ffunction-sections", "-Wall", "-Werror"]
# Extra compiler flags for test builds, e.g. H9_CFLAGS=-DAPRS_SPEAKER_TEST.
C_FLAGS += os.environ.get("H9_CFLAGS", "").split()


def firmware_version_word(version: str) -> int:
    """Keep the loader's three version bytes and use the high byte for RC."""
    match = re.fullmatch(r"(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)(?:-rc\.([1-9][0-9]*))?", version)
    if not match:
        raise ValueError(f"Invalid firmware version {version!r}")
    major, minor, patch, rc = (int(part or 0) for part in match.groups())
    if max(major, minor, patch, rc) >= 256:
        raise ValueError(f"Firmware version components must fit in one byte: {version!r}")
    return rc << 24 | major << 16 | minor << 8 | patch


def crc16(data: bytes) -> int:
    """CRC-16/XMODEM, as the stub, the S2 service and the uploader compute it."""
    crc = 0
    for byte in data:
        crc ^= byte << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc


MENU_METADATA = b"H9MENU01"
MENU_CATEGORIES = ("", "apps", "games", "tools", "diagnostics", "setup", "aprs")

def bundle(modules: list[dict]) -> bytes:
    """H9MODS01 bundle: header, 32-byte entries, then 4-byte aligned bodies."""
    if not 1 <= len(modules) <= 255:
        raise ValueError("a bundle holds 1-255 modules")
    offset = HEADER + ENTRY * len(modules)
    entries, bodies = b"", b""
    for m in modules:
        body, name = m["body"], m["name"].encode("ascii")
        if len(name) > NAME or not body:
            raise ValueError(f"bad module {m['name']!r}")
        if len(body) + m["bss"] > SLOT_END - LOAD or not 0 <= m["entry"] < len(body):
            raise ValueError(f"module {m['name']!r} does not fit the {SLOT_END - LOAD}-byte slot")
        pad = (-offset) % 4
        bodies += b"\xff" * pad
        offset += pad
        entries += name.ljust(NAME, b"\0") + struct.pack("<IIIHH", offset, len(body), m["bss"], m["entry"],
                                                         crc16(body))
        bodies += body
        offset += len(body)
    categories = bytes(MENU_CATEGORIES.index(m.get("category", "")) for m in modules)
    metadata = MENU_METADATA + categories if any(categories) else b""
    offset += len(metadata)
    data = BUNDLE_MAGIC + struct.pack("<HHI", BUNDLE_VERSION, len(modules), offset) + entries + bodies + metadata
    if len(data) != offset or len(data) > SLOT_LIMIT - SLOT_DATA:
        raise ValueError("bundle does not fit the modules slot")
    return data


def parse_bundle(data: bytes) -> list[dict]:
    """The checks the stub makes (ml_check, ml_load), for tests and tools."""
    if data[:8] != BUNDLE_MAGIC:
        raise ValueError("not an H9MODS01 bundle")
    version, count, length = struct.unpack_from("<HHI", data, 8)
    if version != BUNDLE_VERSION or not 1 <= count <= 255 or length != len(data):
        raise ValueError("bad bundle header")
    out = []
    trailer = length - len(MENU_METADATA) - count
    has_metadata = trailer >= HEADER + ENTRY * count and data[trailer:trailer + len(MENU_METADATA)] == MENU_METADATA
    for i in range(count):
        e = data[HEADER + ENTRY * i:HEADER + ENTRY * (i + 1)]
        offset, size, bss, entry, crc = struct.unpack_from("<IIIHH", e, NAME)
        body = data[offset:offset + size]
        if not (0 < size and size + bss <= SLOT_END - LOAD and entry < size and offset + size <= len(data)):
            raise ValueError(f"bad entry {i}")
        if crc16(body) != crc:
            raise ValueError(f"CRC mismatch in entry {i}")
        category = data[trailer + len(MENU_METADATA) + i] if has_metadata else 0
        if category >= len(MENU_CATEGORIES) or (has_metadata and offset + size > trailer):
            raise ValueError(f"bad menu metadata in entry {i}")
        out.append({"name": e[:NAME].rstrip(b"\0").decode("ascii"), "offset": offset, "size": size, "bss": bss,
                    "entry": entry, "body": body, **({"category": MENU_CATEGORIES[category]} if category else {})})
    return out


def run(cmd: list, **kw) -> str:
    r = subprocess.run(cmd, capture_output=True, text=True, **kw)
    if r.returncode:
        raise RuntimeError(f"failed: {' '.join(map(str, cmd))}\n{r.stdout}{r.stderr}")
    return r.stdout


def assemble(source: Path, out: Path) -> Path:
    obj = out / (source.stem + ".o")
    obj.write_bytes(asm.assemble_source(source.read_text(encoding="utf-8"), filename=str(source)))
    return obj


def link(objs: list[Path], origin: int, entry: str, out: Path, name: str,
         *, keep: tuple[str, ...] = (), allow_bss: bool = False) -> elf.Program:
    script = out / f"{name}.ld"
    script.write_text('OUTPUT_FORMAT("elf32-pi32v2")\nOUTPUT_ARCH(pi32v2)\n'
                      f"ENTRY({entry})\nSECTIONS {{\n    . = 0x{origin:08X};\n"
                      "    .text : { *(.text .text.*) *(.rodata .rodata.*) }\n"
                      + ("    .bss : { *(.bss .bss.* .sbss .sbss.*) }\n" if allow_bss else "")
                      + "    /DISCARD/ : { *(.comment) *(.note*) }\n}\n")
    path = out / f"{name}.elf"
    state, data = ld.link(ld.parse_args(["--gc-sections", *(f"--undefined={name}" for name in keep),
                                         "-T", str(script), "-o", str(path), *map(str, objs)]))
    if data is None or state.errors:
        raise RuntimeError(f"Pi32 linker failed for {name}: {state.errors}")
    path.write_bytes(data)
    program = elf.read(data)
    # Normally modules reserve their own fixed state. The contributed games
    # opt into .bss and declare the whole tail so the loader zeros it.
    loaded = [s for s in program.sections
              if s.name.startswith((".data", ".bss", ".sdata", ".sbss")) and s.length
              and not (allow_bss and s.name == ".bss")]
    if loaded:
        raise ValueError(f"{name}: data/bss sections are not supported: {[(s.name, s.length) for s in loaded]}")
    undefined = sorted({s.name for s in program.symbols if s.name and s.shndx == 0})
    if undefined:
        raise ValueError(f"{name}: undefined symbols {undefined}")
    return program


def text_of(program: elf.Program, origin: int) -> bytes:
    text = next(s for s in program.sections if s.name == ".text")
    if text.addr != origin:
        raise ValueError(f".text at 0x{text.addr:X}, expected 0x{origin:X}")
    return bytes(text.data)


def symbol(program: elf.Program, name: str) -> int:
    values = [s.value for s in program.symbols if s.name == name]
    if len(values) != 1:
        raise ValueError(f"symbol {name} not found exactly once")
    return values[0]


def compile_c(source: Path, out: Path, toolchain: Path, *, flags: tuple[str, ...] = ()) -> Path:
    obj = out / (source.stem + ".o")
    rel = lambda p: "/w/" + p.relative_to(RESEARCH).as_posix()
    run(["docker", "run", "--rm", "--platform", "linux/amd64", "-v", f"{toolchain}:/opt/jieli:ro",
         "-v", f"{RESEARCH}:/w", "-w", "/w", "h9-jieli", "/opt/jieli/pi32v2/bin/clang", *C_FLAGS, *flags,
         # vendored third-party code is used unchanged: its `(T){0}` initialiser trips -Wmissing-braces
         *(["-Wno-missing-braces"] if "third_party" in source.parts else []),
         "-I", rel(ROOT / "modules" / "common"), "-c", rel(source), "-o", rel(obj)])
    return obj


def build_flash_helpers(lib: list[Path], out: Path) -> tuple[bytes, Path]:
    origin = IMAGE_BASE + FLASH_HELPERS
    jumps = out / "flash_helper_table.s"
    jumps.write_text('    .section .text,"ax",@progbits\n' +
                     "".join(f"    .globl jump_{name}\njump_{name}:\n    goto {name}\n"
                             for name, _ in FLASH_EXPORTS))
    entry = "jump_" + FLASH_EXPORTS[0][0]
    helpers = link([assemble(jumps, out), *lib], origin, entry, out, "flash_helpers")
    body = text_of(helpers, origin)
    if any(s.length and s.flags & 2 and s.name != ".text" for s in helpers.sections):
        raise ValueError("Flash helpers need an executable body without other loaded sections")

    calls = out / "module_flash_calls.s"
    source = [f".equ MODULE_FLASH_API, {FLASH_HELPERS_API}\n",
              (ROOT / "src" / "flash_module.s").read_text(), "\n"]
    for index, (name, arguments) in enumerate(FLASH_EXPORTS):
        target = origin + 4 * index
        if symbol(helpers, "jump_" + name) != target:
            raise ValueError(f"Flash entry for {name} moved from {target:#x}")
        bridge = "flash_call_r3" if arguments >= 4 else "flash_call"
        source.append(f"    {bridge} {name}, {target:#x}\n")
    calls.write_text("".join(source))
    return body, assemble(calls, out)


def far_menu_trampoline(out: Path) -> bytes:
    jump = out / "far_menu_jump.s"
    jump.write_text('    .section .text,"ax",@progbits\n'
                    '    .globl module_flash_entry\nmodule_flash_entry:\n'
                    f'    r3 = {FAR_MENU_CPU:#x}\n    goto r3\n')
    program = link([assemble(jump, out)], LOAD, "module_flash_entry", out, "far_menu_jump")
    return text_of(program, LOAD)


def build_brick_breaker(out: Path, flash_shared: bool) -> dict:
    # Check the original standalone image before assembling the returning app.
    game_source = RESEARCH / "brick-breaker" / "src" / "game.s"
    game = assemble(game_source, out)
    original = text_of(link([game], IMAGE_BASE + CAVE, "hello_display_hook", out, "bb_cave_check"),
                       IMAGE_BASE + CAVE)
    if sha256(original).hexdigest() != BB_GAME_SHA256:
        raise ValueError("game.s differs from the hardware-tested Brick Breaker game")
    game_flags = ".equ TOOLBOX_GAME_EXIT, 1\n"
    if flash_shared:
        # The LCD receives the high RGB565 byte first.
        accent = next(line.split()[2] for line in (ROOT / "modules" / "common" / "app_theme.h").read_text().splitlines()
                      if line.split()[:2] == ["#define", "UI_ACCENT"])
        ink = int.from_bytes(int(accent.rstrip("uU"), 0).to_bytes(2, "big"), "little")
        game_flags += f".equ TOOLBOX_SCORE_INK, {ink:#06x}\n"
    module_game = out / "game_module.s"
    module_game.write_text(game_flags + game_source.read_text())
    bb_prog = link([assemble(module_game, out)], LOAD, "brick_breaker_module_entry", out, "mod_brick_breaker")
    return {"name": "BRICK BREAKER", "body": text_of(bb_prog, LOAD), "bss": 0,
            "entry": bb_prog.entry - LOAD}


def build_modules(out: Path, toolchain: Path, resident: bool = False, *,
                  flash_shared: bool = False, auto_tx: bool = False,
                  far_menu: bool = False, radio_menu_preview: bool = False,
                  unified_menu: bool = False, quick_change: bool = True,
                  band_33cm: bool = True, firmware_version: str | None = None) -> tuple[list[dict], bytes | None, bytes | None]:
    if far_menu and not flash_shared:
        raise ValueError("The far menu needs the stable API 5 flash helpers")
    if radio_menu_preview and not far_menu:
        raise ValueError("The radio menu preview needs far-flash placement")
    if unified_menu and (not far_menu or radio_menu_preview):
        raise ValueError("Unified menu requires far flash and excludes the label preview")
    version = firmware_version_word(firmware_version or (ROOT / "VERSION").read_text().strip())
    release, candidate = version & 0xFFFFFF, version >> 24
    contributes_apps = unified_menu and auto_tx and (
        release > 0x010A or (release == 0x010A and (candidate == 0 or candidate >= 11)))
    common = ROOT / "modules" / "common"
    run([sys.executable, "-I", str(common / "font5x7.py")])
    lib = [assemble(common / "h9lib.s", out), compile_c(common / "gfx.c", out, toolchain)]
    entry = "module_main"
    flash = None
    flags = ("-DH9_RESIDENT_TX",) if auto_tx else ()
    if flash_shared:
        flash, calls = build_flash_helpers(lib, out)
        lib = [calls]
        entry = "module_flash_entry"
        flags += ("-DH9_FLASH_HELPERS",)

    def c_module(name: str, source: Path, *extra: Path, extra_flags: tuple[str, ...] = (),
                 category: str = "", native: tuple[Path, ...] = (),
                 allow_bss: bool = False) -> dict:
        objs = [compile_c(src, out, toolchain, flags=flags + extra_flags) for src in (source, *extra)]
        prog = link([*objs, *native, *lib], LOAD, entry, out, "mod_" + source.stem, allow_bss=allow_bss)
        body = text_of(prog, LOAD)
        bss = 0
        for section in prog.sections:
            if section.name == ".bss" and section.length:
                if section.addr < LOAD + len(body):
                    raise ValueError(f"{name}: .bss overlaps loaded code")
                bss = section.addr + section.length - (LOAD + len(body))
        return {"name": name, "body": body, "bss": bss, "entry": prog.entry - LOAD,
                **({"category": category} if category else {})}

    menu_dir = ROOT / "modules" / "menu"
    aprs_dir = ROOT / "modules" / "aprs"
    radio_dir = ROOT / "menu-replacement"
    menu_sources = (common / "vfo_backup.c",)
    if flash_shared:
        menu_sources += (menu_dir / "toolbox_menu.c", aprs_dir / "aprs_resident_config.c",
                         common / "toolbox_settings_pair.c")
    far_menu_body = None
    if far_menu:
        if unified_menu:
            run(["node", str(radio_dir / "generate_settings.mjs")])
            run(["node", str(radio_dir / "generate_channel_choices.mjs")])
            menu_sources += tuple(radio_dir / name for name in (
                "radio_settings.c", "radio_storage.c", "radio_editor.c", "radio_channels.c", "radio_channel_editor.c",
                "radio_actions.c", "radio_actions_catalog.c", "radio_bluetooth.c", "radio_scan.c",
                "radio_system.c", "radio_system_native.c", "radio_aprs.c", "channel_labels.c",
                "channel_labels_native.c", "channel_name_scroll.c", "channel_name_view.c"))
            if quick_change:
                menu_sources += (radio_dir / "radio_quick.c",)
            menu_sources += (radio_dir / "radio_battery.c",)
        sources = (menu_dir / "menu.c", *menu_sources)
        menu_flags = flags + ("-DH9_GROUPED_MENU",)
        if radio_menu_preview:
            menu_flags += ("-DH9_RADIO_MENU_PREVIEW",)
        if unified_menu:
            menu_flags += ("-DH9_RADIO_SETTINGS",)
            if not band_33cm:
                menu_flags += ("-DH9_WITHOUT_33CM",)
            if auto_tx:
                menu_flags += ("-DH9_NATIVE_BLE_KISS",)
        objects = [compile_c(src, out, toolchain, flags=menu_flags) for src in sources]
        if unified_menu:
            objects.extend(assemble(radio_dir / name, out) for name in (
                "radio_io.s", "radio_bluetooth_io.s", "radio_scan_io.s", "radio_system_io.s"))
        # The RAM trampoline targets the first far byte. Put the API gate
        # before the C objects and reject any linker layout that moves it.
        keep = (*CHANNEL_LABEL_EXPORTS.values(),
                *(("radio_quick_menu",) if quick_change else ()),
                "radio_battery_draw") if unified_menu else ()
        program = link([*lib, *objects], FAR_MENU_CPU, entry, out, "far_menu", keep=keep)
        if program.entry != FAR_MENU_CPU:
            raise ValueError("Far menu API gate is not at the trampoline target")
        far_menu_body = text_of(program, FAR_MENU_CPU)
        if len(far_menu_body) > FAR_MENU_END - FAR_MENU_FLASH:
            raise ValueError("Unified menu exceeds the reserved far-flash window")
        menu = {"name": "MENU", "body": far_menu_trampoline(out), "bss": 0, "entry": 0}
    else:
        menu = c_module("MENU", menu_dir / "menu.c", *menu_sources,
                        extra_flags=("-DH9_GROUPED_MENU",) if flash_shared else ())
    if len(menu["body"]) > 0x2B880 - LOAD:
        raise SystemExit("MENU code overlaps the shared satellite state")
    about = c_module("ABOUT", ROOT / "modules" / "about" / "about.c")
    maze = c_module("MAZE CHASE", ROOT / "modules" / "maze" / "maze.c", ROOT / "modules" / "common" / "snd.c",
                    category="games")
    aprs = c_module("APRS MONITOR", ROOT / "modules" / "aprs_monitor" / "aprs_monitor.c")
    if len(aprs["body"]) > 0x2000 - 0x800:
        raise SystemExit("APRS MONITOR code overlaps its state in the top 2 KiB of the RAM slot")
    # APRS screens share state at 0x2BEE0 - 0x5B0 (aprs_core.h APRS_ADDR); each
    # screen's code must end below it. ".APRS INFO" is hidden from the menu.
    aprs_limit = 0x2BEE0 - 0x5B0 - LOAD            # aprs_core.h APRS_SLOT_BYTES
    core = aprs_dir / "aprs_core.c"
    text = aprs_dir / "aprs_text.c"
    nav_flags = ("-DH9_TRACKER_NAV",) if contributes_apps else ()
    screens = [c_module("APRS", aprs_dir / "aprs_load.c", core, aprs_dir / "aprs_stored.c"),
               c_module(".APRS LIST", aprs_dir / "aprs_list.c", core),
               c_module(".APRS INFO", aprs_dir / "aprs_info.c", core, text, extra_flags=nav_flags),
               c_module("APRS MAP", aprs_dir / "aprs_map.c", core, extra_flags=nav_flags),
               c_module("APRS MSG", aprs_dir / "aprs_msg.c", core, text),
               c_module("APRS SEND", aprs_dir / "aprs_send.c", aprs_dir / "aprs_core_tx.c", aprs_dir / "aprs_tx.c",
                        aprs_dir / "aprs_edit.c", text, radio_dir / "channel_labels.c",
                        native=(assemble(radio_dir / "radio_io.s", out),)),
               c_module(".APRS STORE", aprs_dir / "aprs_mail.c", aprs_dir / "aprs_core_tx.c",
                        common / "mail_pair.c", common / "toolbox_settings_pair.c")]
    if flash_shared:
        status_sources = (aprs_dir / "aprs_tx.c",) if auto_tx else ()
        screens.append(c_module("APRS BEACON", aprs_dir / "aprs_resident_status.c", *status_sources))
    elif resident:
        screens.append(c_module("APRS BEACON", aprs_dir / "aprs_resident_config.c",
                                common / "toolbox_settings_pair.c"))
    else:
        beacon_common = (aprs_dir / "aprs_tx.c", aprs_dir / "beacon_core.c",
                         aprs_dir / "third_party" / "smartbeacon" / "smartbeacon.c")
        beacon = c_module("APRS BEACON", aprs_dir / "aprs_beacon.c", aprs_dir / "aprs_core_tx.c", *beacon_common,
                          common / "fix_store.c")
        beacon_background = c_module(".APRS BG", aprs_dir / "aprs_beacon_resident.c",
                                     aprs_dir / "aprs_core_tx.c", *beacon_common)
        if len(beacon_background["body"]) > 0x2B700 - LOAD:
            raise SystemExit(".APRS BG code overlaps its resident beacon state")
        screens.extend((beacon, beacon_background))
    for m in screens:
        if len(m["body"]) > aprs_limit:
            raise SystemExit(f"{m['name']} code ({len(m['body'])} B) overlaps the shared APRS state ({aprs_limit} B max)")
    # SAT PASS reads APRS's last GPS fix from the shared state: stay below it
    # so the fix survives.
    # Both SAT PASS screens also stay below satshare.h's 96 bytes (just under APRS's state).
    sat_limit = 0x2BEE0 - 0x600 - 0x60 - LOAD       # satshare.h SAT_SHARED: fixed (the stub hard-codes it)
    sat_dir = ROOT / "modules" / "satpass"
    satpass = c_module("SAT PASS", sat_dir / "satpass.c", sat_dir / "orbit.c", ROOT / "modules" / "common" / "fix_store_save.c")
    satplot = c_module(".SAT PLOT", sat_dir / "satplot.c", sat_dir / "orbit.c")
    sattrack = c_module(".SAT TRACK", sat_dir / "sattrack.c", sat_dir / "orbit.c")
    # The satellite table is data, not code: the hidden module ".SAT DATA" (satpack.py's body from the
    # bundled TLE snapshot; the App Manager replaces it with fresh elements and the chosen satellites).
    sys.path.insert(0, str(ROOT))   # python -I does not add the script folder
    import satpack
    sat_body, sat_info = satpack.pack(satpack.parse_tles((sat_dir / "default.tle").read_text()), satpack.load_satellites())
    (out / "satdata.bin").write_bytes(sat_body)
    satdata = {"name": ".SAT DATA", "body": sat_body, "bss": 0, "entry": 0}
    satauto = c_module(".SAT TRACKER", sat_dir / "satauto.c", sat_dir / "orbit.c", ROOT / "modules" / "common" / "vfo_backup.c")
    for m in (satpass, satplot, sattrack, satauto):
        if len(m["body"]) > sat_limit:
            raise SystemExit(f"{m['name']} code ({len(m['body'])} B) overlaps the shared SAT PASS / APRS state ({sat_limit} B max)")
    sstv = []
    if unified_menu and auto_tx:
        # Keep the SAT TRACK handoff at 0x2B820 and the ADC driver state at 0x2B818.
        if len(sattrack["body"]) > 0x2B820 - LOAD:
            raise SystemExit(".SAT TRACK overlaps the Robot 36 pass handoff")
        sstv_dir = ROOT / "modules" / "robot36"
        robot36 = c_module("ROBOT 36", sstv_dir / "robot36_app.c", sstv_dir / "robot36.c",
                           sstv_dir / "robot36_audio.c", sstv_dir / "robot36_gallery.c",
                           native=(assemble(radio_dir / "radio_scan_io.s", out),))
        if len(robot36["body"]) > 0x2B818 - LOAD:
            raise SystemExit(f"ROBOT 36 code ({len(robot36['body'])} B) overlaps its ADC state")
        sstv.append(robot36)
    # The current GPS app shares the foreground slot with Tracker. Its code
    # and scratch space must leave Robot 36, SAT PASS and APRS state above it intact.
    gps = c_module("GPS", ROOT / "modules" / "gps" / "gps.c", common / "fix_store.c",
                   native=(assemble(radio_dir / "radio_io.s", out),) if flash_shared else (),
                   extra_flags=() if flash_shared else ("-fno-inline-functions",), allow_bss=flash_shared)
    gps_bytes = len(gps["body"]) + gps["bss"]
    gps_limit = TRACKER_RAM_END - LOAD if flash_shared else aprs_limit
    if gps_bytes > gps_limit:
        raise SystemExit(f"GPS code and state ({gps_bytes} B) exceed their RAM budget ({gps_limit} B max)")
    # Research probe (read-only): stock's tuning state; stays below APRS's state.
    vfo_probe = c_module("VFO PROBE", ROOT / "modules" / "vfo_probe" / "vfo_probe.c")
    if len(vfo_probe["body"]) > aprs_limit:
        raise SystemExit("VFO PROBE overlaps the shared APRS state")

    bb = build_brick_breaker(out, flash_shared)
    contributed = []
    catalog_only = []
    if contributes_apps:
        tracker = ROOT / "modules" / "tracker"
        views = (
            ("TRACKER", "tracker", ("trk_track", "trk_deg", "trk_menu")),
            (".TRK FIXED", "fixed", ("trk_deg", "trk_menu")),
            (".TRK SETUP", "setup", ("trk_track", "trk_menu")),
            (".TRK RADAR", "radar", ("trk_deg", "trk_view")),
            (".TRK MAP", "map", ("trk_view",)),
            (".TRK POINTS", "points", ("trk_track", "trk_menu")),
        )
        for name, screen, parts in views:
            contributed.append(c_module(name, tracker / f"{screen}.c", tracker / "trk_core.c", sat_dir / "orbit.c",
                                        *(tracker / f"{part}.c" for part in parts)))
        for name, module, category in (
            ("BOOTSCREEN", "bootscreen", "tools"),
            ("SNAKE", "snake", "games"),
            ("MINESWIPER", "mines", "games"),
            ("OTHELLO", "reversi", "games"),
            ("8BALLPOOL", "pool", "games"),
        ):
            contributed.append(c_module(name, ROOT / "modules" / module / f"{module}.c",
                                        category=category, allow_bss=category == "games"))
        for name, directory, category in (
            ("BOMBERMAN", "fuse_maze", "games"),
            ("BOMBERMAN2", "blast_grid", "games"),
            ("BATTLECITY", "relay_tanks", "games"),
            ("LOADRUNNER", "shaft_runner", "games"),
            ("TETRIS", "stack_shift", "games"),
            ("DKXCEPIC", "picture_viewer", "tools"),
            ("PASSLOCK", "passlock", "tools"),
            ("DIAGLOCK", "lock_status", "diagnostics"),
            ("LOCK RESEARCH", "lock_research", "diagnostics"),
        ):
            catalog_only.append(c_module(name, ROOT / "modules" / directory / f"{directory}.c",
                                         category=category, allow_bss=category == "games"))
        waypoints = ROOT / "modules" / "waypoints"
        catalog_only.append(c_module("TRACKSVR", waypoints / "waypoints.c", waypoints / "waypoint_store.c",
                                     common / "toolbox_settings_pair.c", common / "fix_store.c", category="apps"))
        catalog_only.append(c_module(".WPT EDIT", waypoints / "waypoint_editor.c", waypoints / "waypoint_store.c",
                                     common / "toolbox_settings_pair.c"))
        catalog_only.append(c_module("SPECTRUM", ROOT / "modules" / "spectrum" / "spectrum.c",
                                     radio_dir / "radio_scan.c", radio_dir / "radio_spectrum_ui.c",
                                     radio_dir / "radio_system.c", radio_dir / "radio_system_native.c", category="tools",
                                     extra_flags=("-DH9_TOOLBOX_SPECTRUM",),
                                     native=(assemble(radio_dir / "radio_io.s", out),
                                             assemble(radio_dir / "radio_scan_io.s", out),
                                             assemble(radio_dir / "radio_system_io.s", out))))
        sea = ROOT / "modules" / "sea_fight"
        pool = ROOT / "modules" / "radio_pool"
        radio_link = (sea / "link.c", aprs_dir / "aprs_core_tx.c", aprs_dir / "aprs_tx.c")
        catalog_only.extend((
            c_module("SEAFIGHT", sea / "sea_fight.c", sea / "sf_core.c", sea / "sf_cpu.c",
                     category="games", allow_bss=True),
            c_module(".SF RADIO", sea / "sf_radio.c", sea / "sf_core.c", *radio_link,
                     extra_flags=("-DH9_ARCADE_RADIO",), allow_bss=True),
            c_module("APRSPOOL", pool / "radio_pool.c", pool / "pl_core.c",
                     category="games", allow_bss=True),
            c_module(".PL RADIO", pool / "pl_radio.c", pool / "pl_core.c", *radio_link,
                     extra_flags=("-DH9_ARCADE_RADIO",), allow_bss=True),
        ))
        for app in catalog_only:
            app["catalog_only"] = True
        for app in (*contributed, *catalog_only):
            # Multiplayer modules may replace an inactive track, but must
            # leave the Robot 36, SAT PASS and APRS state above it intact.
            limit = TRACKER_RAM_START
            if app["name"] in (".SF RADIO", ".PL RADIO"):
                limit = TRACKER_RAM_END
            elif app["name"] in ("TRACKSVR", ".WPT EDIT"):
                limit -= 32   # waypoint editor draft below Tracker state
            if len(app["body"]) + app["bss"] > limit - LOAD:
                raise ValueError(f"{app['name']} overlaps radio state above {limit:#x}")
    # Hardware test for the stub's return-to-radio path (not shipped in the catalog): a
    # one-module bundle whose "menu" returns 0 at once, so holding Back should flash and
    # leave the radio running (older stubs reset here instead).
    reset_test = c_module("MENU", ROOT / "modules" / "reset_test" / "reset_test.c")
    test_bundle = bundle([reset_test])
    parse_bundle(test_bundle)
    (out / "test-ml-reset-bundle.bin").write_bytes(test_bundle)
    return [menu, bb, *screens, aprs, satpass, satplot, sattrack, satauto, satdata, *sstv, gps, vfo_probe, maze, about, *contributed, *catalog_only], flash, far_menu_body


def call_bytes(target: int, site: int) -> bytes:
    code = bytes(next(s for s in elf.read(asm.assemble_source(f"call {target - site - 4}\n")).sections
                      if s.name == ".text").data)
    if len(code) != 4:
        raise ValueError("hook call is not 4 bytes")
    return code


def goto_bytes(target: int, site: int) -> bytes:
    """A four-byte unconditional jump; the offset starts at the instruction end."""
    code = bytes(next(s for s in elf.read(asm.assemble_source(f"goto {target - site - 4}\n")).sections
                      if s.name == ".text").data)
    if len(code) != 4:
        raise ValueError("hook jump is not 4 bytes")
    return code


def apply_dev_kiss(app: bytearray, stub_end: int,
                   retired: tuple[int, int] | None = None) -> tuple[dict, set[int]]:
    """Move the pinned position-independent KISS helpers to verified free space."""
    raw = KISS_MANIFEST.read_bytes()
    # Git may check this text file out with CRLF on Windows. Pin the repository
    # content, whose SHA-256 is over LF bytes, without weakening the patch check.
    if sha256(raw.replace(b"\r\n", b"\n")).hexdigest() != KISS_MANIFEST_SHA256:
        raise ValueError("KISS manifest differs from the release audited for relocation")
    manifest = json.loads(raw)
    helper_start, helper_limit = retired or ((stub_end + 3) & ~3, TABLES)
    delta = helper_start - KISS_HELPER
    edits = []
    for patch in manifest["patches"]:
        site = int(patch["offset"], 16)
        before = bytes.fromhex(patch["before"])
        code = bytes.fromhex(patch["after"])
        if site == KISS_HELPER:
            site = helper_start
            if site + len(code) > helper_limit or (not retired and not CAVE <= stub_end <= site):
                raise ValueError("KISS helpers do not fit in their reserved space")
            if retired:
                before = bytes(len(before))
            helper_bytes = len(code)
        elif site in KISS_CALLS:
            target = KISS_CALLS[site]
            if code[:4] != call_bytes(target, site):
                raise ValueError(f"KISS call at app+{site:#x} differs from its audited target")
            code = call_bytes(target + delta, site) + code[4:]
        if app[site:site + len(before)] != before:
            raise ValueError(f"KISS patch overlaps changed bytes at app+{site:#x}")
        edits.append((site, code))

    for site, code in edits:
        app[site:site + len(code)] = code
    sectors = {(offset + 0x5100) & ~0xFFF
               for site, code in edits for offset in (site, site + len(code) - 1)}
    return {"source_package_sha256": manifest["package_sha256"],
            "helper_app_offset": hex(helper_start), "helper_bytes": helper_bytes}, sectors


def build_resident(out: Path, toolchain: Path, *, auto_tx: bool = False) -> bytes:
    service = ROOT / "resident-service"
    aprs = ROOT / "modules" / "aprs"
    common = ROOT / "modules" / "common"
    sources = (service / "runtime.c", service / "modem_input.c", service / "beacon_service.c",
               aprs / "beacon_core.c", aprs / "third_party" / "smartbeacon" / "smartbeacon.c",
               common / "toolbox_settings_pair.c", common / "gfx.c")  # compiler's freestanding memcpy
    flags = ()
    if auto_tx:
        sources += (service / "beacon_tx.c", aprs / "aprs_tx.c", service / "sstv_store.c")
        flags = ("-DH9_RESIDENT_TX",)
    objects = [assemble(service / "entry.s", out)]
    objects += [compile_c(src, out, toolchain, flags=flags) for src in sources]
    origin = RESIDENT_TX_CPU if auto_tx else RESIDENT_CPU
    limit = 0x2000 if auto_tx else 0x1000
    program = link(objects, origin, "resident_entry", out, "resident_beacon")
    body = text_of(program, origin)
    extra = [s.name for s in program.sections if s.flags & 2 and s.length and s.name != ".text"]
    if program.entry != origin or len(body) > limit or extra:
        raise ValueError(f"Resident service must fit its {limit}-byte executable window ({len(body)} B, {extra})")
    return body


def apply_resident_tx(app: bytearray, stock: bytes, resident: bytes, out: Path, retired_end: int) -> dict:
    program = elf.read((out / "resident_beacon.elf").read_bytes())
    api = symbol(program, "api")
    if not RESIDENT_TX_CPU <= api <= RESIDENT_TX_CPU + len(resident) - 32:
        raise ValueError("TX API is outside the verified resident body")
    if struct.unpack_from("<I", resident, api - RESIDENT_TX_CPU) != (2,):
        raise ValueError("Main-flash TX hooks require resident ABI 2")
    source = out / "resident_tx_hooks.s"
    source.write_text(f".equ RESIDENT_TX_API, {api:#x}\n" + (ROOT / "src/resident_tx_hooks.s").read_text())
    origin = IMAGE_BASE + RESIDENT_TX_HOOKS
    shim = link([assemble(source, out)], origin, "ml_auto_timed", out, "resident_tx_hooks")
    code = text_of(shim, origin)
    end = RESIDENT_TX_HOOKS + len(code)
    if end > retired_end or app[RESIDENT_TX_HOOKS:end] != bytes(len(code)):
        raise ValueError("TX shims overlap existing instructions")
    for site, original, name in RESIDENT_TX_CALLS:
        expected = call_bytes(original, site)
        if app[site:site + 4] != expected or stock[site:site + 4] != expected:
            raise ValueError(f"Stock TX hook at {site:#x} differs from the pinned call")
        app[site:site + 4] = call_bytes(symbol(shim, name) - IMAGE_BASE, site)
    app[RESIDENT_TX_HOOKS:end] = code
    return {"api": hex(api), "shims_app_offset": hex(RESIDENT_TX_HOOKS),
            "shims_bytes": len(code), "call_sites": [hex(site) for site, _, _ in RESIDENT_TX_CALLS]}


def build_ble_kiss(out: Path, toolchain: Path, reply_poll: int) -> tuple[bytes, dict]:
    native = ROOT / "ble-kiss"
    sources = [native / (name + ".c") for name in ("native", "control_protocol", "ops_protocol", "stream", "policy")]
    sources.append(ROOT / "modules/common/gfx.c")  # compiler's freestanding memcpy
    objects = [assemble(native / "native_io.s", out), assemble(ROOT / "src/usb_kiss_route.s", out)]
    objects += [compile_c(src, out, toolchain, flags=("-DH9_RESIDENT_TX", f"-DH9_REPLY_POLL_ADDR={reply_poll:#x}u")) for src in sources]
    origin = IMAGE_BASE + BLE_KISS_CODE
    names = ("h9_ble_tick", "h9_ble_menu_entry", "h9_usb_kiss_menu_entry", *BLE_KISS_HOOKS.values())
    program = link(objects, origin, "h9_ble_pin_entry", out, "ble_kiss_native", keep=names)
    code = text_of(program, origin)
    if (program.entry != origin or symbol(program, "h9_ble_menu_entry") != origin + 4
            or symbol(program, "h9_usb_kiss_menu_entry") != origin + 8
            or len(code) > BLE_KISS_CODE_END - BLE_KISS_CODE):
        raise ValueError(f"BLE KISS code exceeds its code window: {len(code)} of "
                         f"{BLE_KISS_CODE_END - BLE_KISS_CODE} bytes")
    return code, {name: symbol(program, name) for name in names}


def apply_ble_kiss(stock, app, native, assembler, out):
    import ble_kiss_profile

    code, exports = native
    end = BLE_KISS_CODE + len(code)
    if not (BLE_KISS_CODE < end <= BLE_KISS_CODE_END):
        raise ValueError("BLE KISS executable window")
    if app[BLE_KISS_CODE:end] != stock[BLE_KISS_CODE:end]:
        raise ValueError("BLE KISS region overlaps an existing main app patch")
    if app[BLE_KISS_MODEM_SPILL_START:BLE_KISS_MODEM_SPILL_END] != \
            stock[BLE_KISS_MODEM_SPILL_START:BLE_KISS_MODEM_SPILL_END]:
        raise ValueError("Reserved modem staging area differs from stock manual data")
    app[BLE_KISS_CODE:end] = code
    spill_size = BLE_KISS_MODEM_SPILL_END - BLE_KISS_MODEM_SPILL_START
    app[BLE_KISS_MODEM_SPILL_START:BLE_KISS_MODEM_SPILL_END] = bytes(spill_size)
    # The menu's pinned calls still land on the old entry table, so each slot
    # keeps a four-byte jump to the relocated code.
    for site, target in zip(BLE_KISS_ENTRIES, (BLE_KISS_CODE, BLE_KISS_CODE + 4, BLE_KISS_CODE + 8)):
        if app[site:site + 4] != stock[site:site + 4]:
            raise ValueError(f"BLE KISS entry at {site:#x} differs from stock")
        app[site:site + 4] = goto_bytes(target, site)
    resident_hooks = elf.read((out / "resident_tx_hooks.elf").read_bytes())
    prior_targets = {
        0x5DCDE: symbol(resident_hooks, "ml_guarded_kiss") - IMAGE_BASE,
        0x5DE56: 0x5DD2E,
        0x5DB8C: 0x5C26C,
        0x78BAA: 0x78A6A,
    }
    for site in (0x5DB86, 0x870E0):
        prior_targets[site] = KISS_RESIDENT_HELPER + KISS_CALLS[site] - KISS_HELPER
    for site, name in BLE_KISS_HOOKS.items():
        if app[site:site + 4] != call_bytes(prior_targets[site], site):
            raise ValueError(f"BLE KISS call at {site:#x} differs from the expected target")
        app[site:site + 4] = call_bytes(exports[name] - IMAGE_BASE, site)
    report = ble_kiss_profile.apply(stock, app, assembler)
    start_sector = (BLE_KISS_CODE + 0x5100) & ~0xFFF
    end_sector = ((end - 1 + 0x5100) & ~0xFFF) + 0x1000
    sectors = {int(sector, 16) for sector in report["changed_flash_sectors"]}
    sectors.update(range(start_sector, end_sector, 0x1000))
    sectors.update(range((BLE_KISS_MODEM_SPILL_START + 0x5100) & ~0xFFF,
                         ((BLE_KISS_MODEM_SPILL_END - 1 + 0x5100) & ~0xFFF) + 1, 0x1000))
    sectors.update((site + 0x5100) & ~0xFFF for site in (*BLE_KISS_HOOKS, *BLE_KISS_ENTRIES))
    report.update(code_app_offset=hex(BLE_KISS_CODE), code_bytes=len(code),
                  modem_spill=[hex(BLE_KISS_MODEM_SPILL_START), spill_size],
                  control_ram=hex(BLE_KISS_RAM), hook_sites=[hex(site) for site in BLE_KISS_HOOKS],
                  changed_flash_sectors=list(map(hex, sorted(sectors))))
    return report


def build_rx_options(out: Path, toolchain: Path, *, kiss_reply=False) -> tuple[bytes, dict]:
    sys.path.insert(0, str(ROOT / "menu-replacement"))
    import radio_rx_options_patch as rx
    source = out / "radio_rx_hooks.s"
    source.write_text((".equ ML_KISS_REPLY, 1\n" if kiss_reply else "") + rx.assembly())
    radio = ROOT / "menu-replacement"
    objects = [assemble(source, out), assemble(radio / "radio_io.s", out),
               compile_c(radio / "radio_rx_options.c", out, toolchain, flags=("-DH9_KISS_REPLY",) if kiss_reply else ())]
    start = IMAGE_BASE + rx.START
    names = tuple(name for _, _, name in rx.HOOKS)
    if kiss_reply:
        names += (rx.REPLY_SLEEP_HOOK[2], "h9_reply_poll")
    program = link(objects, start, "h9_rx_restore", out, "radio_rx_options", keep=names)
    code = text_of(program, start)
    if len(code) > rx.END - rx.START:
        raise ValueError("RX options exceed their stock manual-image window")
    return code, {name: symbol(program, name) for name in ("h9_rx_restore", *names)}


def apply_channel_labels(app: bytearray, stock: bytes, base: bytes, far: bytes, crc_entry: int, out: Path) -> dict:
    far_program = elf.read((out / "far_menu.elf").read_bytes())
    addresses = {key: symbol(far_program, entry) for key, entry in CHANNEL_LABEL_EXPORTS.items()}
    if any(not FAR_MENU_CPU <= address < FAR_MENU_CPU + len(far) for address in addresses.values()):
        raise ValueError("Channel label exports exceed the verified far-menu body")
    constants = {**addresses, "LABEL_FAR_BASE": FAR_MENU_CPU, "LABEL_FAR_LENGTH": len(far),
                 "LABEL_FAR_CRC": crc16(far), "LABEL_CRC_HELPER": crc_entry}
    source = out / "channel_label_hooks.s"
    source.write_text("".join(f".equ {name}, {value:#x}\n" for name, value in constants.items())
                      + (ROOT / "src/channel_label_hooks.s").read_text())
    origin = IMAGE_BASE + CHANNEL_LABEL_SHIMS
    shim = link([assemble(source, out)], origin, "ml_labels_tick", out, "channel_label_hooks")
    code = text_of(shim, origin)
    end = CHANNEL_LABEL_SHIMS + len(code)
    if shim.entry != origin or end > CHANNEL_LABEL_SHIMS_END or app[CHANNEL_LABEL_SHIMS:end] != bytes(len(code)):
        raise ValueError("Channel label hooks overlap existing instructions")
    for image, hooks in ((stock, CHANNEL_NAME_CALLS), (base, CHANNEL_CLONE_CALLS)):
        for site, original, name in hooks:
            expected = call_bytes(original, site)
            if image[site:site + 4] != expected or app[site:site + 4] != expected:
                raise ValueError(f"Channel label hook at {site:#x} differs from the pinned call")
            app[site:site + 4] = call_bytes(symbol(shim, name) - IMAGE_BASE, site)
    app[CHANNEL_LABEL_SHIMS:end] = code
    return {"display_calls": [hex(site) for site, _, _ in CHANNEL_NAME_CALLS],
            "clone_calls": [hex(site) for site, _, _ in CHANNEL_CLONE_CALLS],
            "shims_app_offset": hex(CHANNEL_LABEL_SHIMS), "shims_bytes": len(code),
            "storage_start": "0x3f6000", "storage_end_exclusive": "0x3fa000",
            "heap_end": hex(CHANNEL_LABEL_RAM)}

def band_33cm_constants() -> str:
    header = (ROOT / "menu-replacement/radio_33cm.h").read_text()
    names = {"LOW", "HIGH", "STATE", "MAGIC", "OFF", "REGION", "VM_KEY"}
    constants = {}
    for line in header.splitlines():
        fields = line.split()
        if len(fields) == 3 and fields[0] == "#define" and fields[1].removeprefix("RADIO_33CM_") in names:
            constants[fields[1]] = int(fields[2], 0)
    if len(constants) != len(names):
        raise ValueError("33 cm hooks are missing shared constants")
    return "".join(f".equ {name}, {value:#x}\n" for name, value in constants.items())


def apply_33cm(app: bytearray, stock: bytes, out: Path, raw_assembly) -> dict:
    source = out / "tx_33cm_hooks.s"
    source.write_text(band_33cm_constants() + (ROOT / "src/tx_33cm_hooks.s").read_text())
    origin = IMAGE_BASE + TX_33CM_SHIMS
    shim = link([assemble(source, out)], origin, "ml_33cm_validate", out, "tx_33cm_hooks")
    code = text_of(shim, origin)
    end = TX_33CM_SHIMS + len(code)
    if end > TX_33CM_SHIMS_END or app[TX_33CM_SHIMS:end] != bytes(len(code)):
        raise ValueError("33 cm hooks overlap existing instructions")
    decoder = objdump.decoder_for(table.load(), mcpu="r3")
    for site, expected, name in TX_33CM_HOOKS:
        end_site = site + len(expected)
        if stock[site:end_site] != expected or app[site:end_site] != expected:
            raise ValueError(f"33 cm hook at {site:#x} differs from the pinned v1.0.38 bytes")
        target = symbol(shim, name) - IMAGE_BASE
        redirect = raw_assembly(f"goto {target - site - 4}\n" + "nop\n" * ((len(expected) - 4) // 2))
        instruction = decoder.decode(redirect, 0)
        if (len(redirect) != len(expected) or not instruction or
                instruction[2:] != (4, f"goto {target - site - 4}")):
            raise ValueError(f"33 cm redirect at {site:#x} has the wrong width or destination")
        app[site:end_site] = redirect
    app[TX_33CM_SHIMS:end] = code
    return {"hook_sites": [hex(site) for site, _, _ in TX_33CM_HOOKS],
            "shims_app_offset": hex(TX_33CM_SHIMS), "shims_bytes": len(code),
            "hardware_tested": False}


def build_firmware(stock: bytes, stock_package: Path, out: Path, aprs_mute: bool = False,
                   disable_morse: bool = False, dev_kiss: bool = False,
                   resident: bytes | None = None, resident_screen_crc: int | None = None, *,
                   flash: bytes | None = None, auto_tx: bool = False,
                   unified_menu: bool = False, far_menu_body: bytes | None = None,
                   ble_native: tuple[bytes, dict] | None = None,
                   rx_options: tuple[bytes, dict] | None = None,
                   quick_change: bool = True, band_33cm: bool = True,
                   firmware_version: str | None = None) -> dict:
    if resident and not (aprs_mute and disable_morse and dev_kiss):
        raise ValueError("Resident APRS requires --aprs-mute, --disable-morse and --dev-kiss")
    if resident and resident_screen_crc is None:
        raise ValueError("Resident APRS requires the CRC of its matching screen")
    if flash is not None and not resident:
        raise ValueError("Flash helpers require the resident dev build")
    if auto_tx and (not resident or flash is None):
        raise ValueError("Resident TX requires the shared-flash dev build")
    if ble_native and not (unified_menu and auto_tx):
        raise ValueError("BLE KISS needs the unified menu and resident TX guards")
    api_version = FLASH_HELPERS_API if flash is not None else 4 if resident else 3
    if not H9TB_RAW.is_file():
        raise SystemExit(f"Build H9 Toolbox Firmware first: resource-service/build.py --stage bb-s2 ({H9TB_RAW})")
    base = H9TB_RAW.read_bytes()
    if sha256(base).hexdigest() != H9TB_APP_SHA256:
        raise ValueError("H9 Toolbox Firmware base app differs from the pinned build")
    if base[HOOK:HOOK + 4] != call_bytes(OLD_LAUNCHER, HOOK):
        raise ValueError("hook does not call Brick Breaker's launcher")
    if stock[HEAP_END_SITE:HEAP_END_SITE + 6] != HEAP_END_OLD or base[HEAP_END_SITE:HEAP_END_SITE + 6] != HEAP_END_OLD:
        raise ValueError("heap-end instruction differs from the pinned one")
    if stock[CAVE:TABLES] != b"\xff" * (TABLES - CAVE) or stock[OLD_LAUNCHER:SVC] != b"\xff" * (SVC - OLD_LAUNCHER):
        raise ValueError("Brick Breaker's caves are not erased in stock")

    stub_source = ROOT / "src" / "stub.s"
    if aprs_mute:
        combined = out / "stub_with_mute.s"
        definitions = ""
        if unified_menu:
            if not far_menu_body:
                raise ValueError("Unified loader requires its far body")
            far_program = elf.read((out / "far_menu.elf").read_bytes())
            if band_33cm:
                definitions += band_33cm_constants()
            if quick_change:
                quick_entry = symbol(far_program, "radio_quick_menu")
                if not FAR_MENU_CPU <= quick_entry < FAR_MENU_CPU + len(far_menu_body):
                    raise ValueError("Quick Change entry exceeds the verified far-menu body")
                definitions += (f".equ ML_QUICK_ENTRY, {quick_entry:#x}\n"
                                f".equ ML_STOCK_GNSS, {IMAGE_BASE + STOCK_GNSS:#x}\n"
                                f".equ ML_STOCK_DISPATCH, {IMAGE_BASE + STOCK_DISPATCH + len(STOCK_DISPATCH_PROLOGUE):#x}\n")
            definitions += (f".equ ML_LABELS_LOOP, {IMAGE_BASE + CHANNEL_LABEL_SHIMS:#x}\n"
                            f".equ ML_UNIFIED_MENU, 1\n.equ ML_UNIFIED_CPU, {FAR_MENU_CPU:#x}\n"
                            f".equ ML_UNIFIED_BYTES, {len(far_menu_body)}\n.equ ML_UNIFIED_CRC, {crc16(far_menu_body)}\n")
        if resident:
            definitions += (f".equ ML_RUNTIME_BOOT, {IMAGE_BASE + OLD_LAUNCHER:#x}\n"
                           f".equ ML_RESIDENT_SCREEN_CRC, {resident_screen_crc}\n"
                           f".equ ML_API_VERSION, {api_version}\n")
        if ble_native:
            definitions += (f".equ ML_BLE_KISS_TICK, {ble_native[1]['h9_ble_tick']:#x}\n"
                            f".equ ML_BLE_KISS_RAM, {BLE_KISS_RAM:#x}\n")
        if rx_options:
            definitions += f".equ ML_RX_RESTORE, {rx_options[1]['h9_rx_restore']:#x}\n"
        combined.write_text(definitions + stub_source.read_text() + "\n" + (ROOT / "src" / "aprs_mute.s").read_text())
        stub_source = combined
    stub_prog = link([assemble(stub_source, out)], IMAGE_BASE + CAVE, "ml_hotkey", out, "stub")
    stub = bytearray(text_of(stub_prog, IMAGE_BASE + CAVE))
    version_text = firmware_version if firmware_version is not None else (ROOT / "VERSION").read_text().strip()
    version_word = firmware_version_word(version_text)
    version_at = symbol(stub_prog, "ml_fw_version") - (IMAGE_BASE + CAVE)
    if stub[version_at:version_at + 4] != b"\0\0\0\0":
        raise ValueError("ml_fw_version is not the empty word the build expects")
    stub[version_at:version_at + 4] = version_word.to_bytes(4, "little")
    stub = bytes(stub)
    if stub_prog.entry != IMAGE_BASE + CAVE or len(stub) > TABLES - CAVE:
        raise ValueError(f"stub ({len(stub)} B) must start the cave and end before the S2 tables")

    if stock[SERIAL_WRITE_SITE:SERIAL_WRITE_SITE + 4] != SERIAL_WRITE_OLD or base[SERIAL_WRITE_SITE:SERIAL_WRITE_SITE + 4] != SERIAL_WRITE_OLD:
        raise ValueError("the serial clone write pointer differs from the pinned one")
    serial_write = symbol(stub_prog, "ml_serial_write")

    patched = bytearray(base)
    patched[CAVE:TABLES] = stock[CAVE:TABLES]                 # remove the game
    patched[OLD_LAUNCHER:SVC] = stock[OLD_LAUNCHER:SVC]       # remove its launcher
    resident_flash = RESIDENT_TX_FLASH if auto_tx else RESIDENT_FLASH
    resident_cpu = RESIDENT_TX_CPU if auto_tx else RESIDENT_CPU
    resident_file = f"resident_0x{resident_flash:X}_OFFLINE.bin"
    if resident:
        if len(resident) > (0x2000 if auto_tx else 0x1000):
            raise ValueError("Resident blob exceeds its flash window")
        boot = out / "runtime_boot.s"
        boot.write_text(f".equ RUNTIME_ENTRY, {resident_cpu:#x}\n"
                        f".equ RUNTIME_LENGTH, {len(resident)}\n"
                        f".equ RUNTIME_CRC, {crc16(resident)}\n"
                        f".equ LOADER_CRC, {symbol(stub_prog, 'ml_crc'):#x}\n"
                        + (ROOT / "src" / "runtime_boot.s").read_text())
        addr = IMAGE_BASE + OLD_LAUNCHER
        verifier = text_of(link([assemble(boot, out)], addr, "ml_runtime_boot", out, "runtime_boot"), addr)
        if len(verifier) > SVC - OLD_LAUNCHER:
            raise ValueError("Resident verifier would overlap the S2 service")
        patched[OLD_LAUNCHER:OLD_LAUNCHER + len(verifier)] = verifier
        (out / resident_file).write_bytes(resident)
    patched[CAVE:CAVE + len(stub)] = stub
    api_at = symbol(stub_prog, "ml_api") - IMAGE_BASE
    if (struct.unpack_from("<4sI", patched, api_at) != (b"H9AP", api_version)
            or struct.unpack_from("<I", patched, api_at + 24)[0] != version_word):
        raise ValueError("the image's API table disagrees with the build")
    patched[HOOK:HOOK + 4] = call_bytes(CAVE, HOOK)
    heap_end = (BLE_KISS_RAM if ble_native else CHANNEL_LABEL_RAM if unified_menu
                else RESIDENT_RAM if resident else APRS_SERVICE_RAM)
    patched[HEAP_END_SITE + 2:HEAP_END_SITE + 6] = heap_end.to_bytes(4, "little")
    patched[SERIAL_WRITE_SITE:SERIAL_WRITE_SITE + 4] = serial_write.to_bytes(4, "little")
    for site, original, name in S2_WRITE_GUARDS:
        if base[site:site + 4] != call_bytes(original, site):
            raise ValueError(f"Resource write guard at {site:#x} differs from the pinned S2 call")
        patched[site:site + 4] = call_bytes(symbol(stub_prog, name) - IMAGE_BASE, site)
    mute_sites = ((0x7B7A0, 0x5224C, "ml_mute_squelch"), (0x706A2, 0x52228, "ml_mute_volume"))
    if aprs_mute:
        for site, original, name in mute_sites:
            expected_call = call_bytes(original, site)
            if stock[site:site + 4] != expected_call or base[site:site + 4] != expected_call:
                raise ValueError(f"APRS mute hook at {site:#x} differs from stock")
            patched[site:site + 4] = call_bytes(symbol(stub_prog, name) - IMAGE_BASE, site)
    boot_call = call_bytes(0x515C6, APRS_BOOT_SITE)
    if stock[APRS_BOOT_SITE:APRS_BOOT_SITE + 4] != boot_call or base[APRS_BOOT_SITE:APRS_BOOT_SITE + 4] != boot_call:
        raise ValueError("APRS state boot hook differs from stock")
    patched[APRS_BOOT_SITE:APRS_BOOT_SITE + 4] = call_bytes(symbol(stub_prog, "ml_aprs_boot") - IMAGE_BASE, APRS_BOOT_SITE)
    retired = None
    if disable_morse:
        sys.path.insert(0, str(ROOT))
        import morse_disable
        patched = morse_disable.apply(stock, patched)
        if resident:
            retired = next((KISS_RESIDENT_HELPER, end) for start, end, _ in morse_disable.REMOVED
                           if start <= KISS_RESIDENT_HELPER < end)
    kiss, kiss_sectors = apply_dev_kiss(patched, CAVE + len(stub), retired) if dev_kiss else (None, set())
    if flash is not None:
        end = FLASH_HELPERS + len(flash)
        kiss_end = int(kiss["helper_app_offset"], 16) + kiss["helper_bytes"]
        if not kiss_end <= FLASH_HELPERS < end <= retired[1]:
            raise ValueError("Flash helpers must fit after KISS in the retired Morse range")
        if patched[FLASH_HELPERS:end] != bytes(len(flash)):
            raise ValueError("Flash helpers overlap existing instructions")
        patched[FLASH_HELPERS:end] = flash
    tx_hooks = None
    if auto_tx:
        tx_limit = next(end for start, end, _ in morse_disable.REMOVED if start == RESIDENT_TX_HOOKS)
        tx_hooks = apply_resident_tx(patched, stock, resident, out, tx_limit)
    menu_patch = label_patch = band_33cm_patch = battery_patch = ble_patch = rx_patch = None
    if unified_menu:
        if not far_menu_body:
            raise ValueError("Unified menu needs its matching far body")
        label_patch = apply_channel_labels(patched, stock, base, far_menu_body, symbol(stub_prog, "ml_crc"), out)
        sys.path.insert(0, str(ROOT / "menu-replacement"))
        import radio_menu_patch
        def raw_assembly(source):
            return bytes(next(s for s in elf.read(asm.assemble_source(source)).sections if s.name == ".text").data)
        if band_33cm:
            band_33cm_patch = apply_33cm(patched, stock, out, raw_assembly)
        site = STOCK_DISPATCH
        end = site + len(STOCK_DISPATCH_PROLOGUE)
        if stock[site:end] != STOCK_DISPATCH_PROLOGUE or patched[site:end] != STOCK_DISPATCH_PROLOGUE:
            raise ValueError("Stock keypad dispatch prologue differs from the pinned bytes")
        stock_back = call_bytes(STOCK_GNSS, BACK_ACTION_CALL)
        if stock[BACK_ACTION_CALL:BACK_ACTION_CALL + 4] != stock_back or patched[BACK_ACTION_CALL:BACK_ACTION_CALL + 4] != stock_back:
            raise ValueError("Stock Back action call differs from pinned call")
        if quick_change:
            quick_dispatch = symbol(stub_prog, "ml_quick_dispatch") - IMAGE_BASE
            redirect = raw_assembly(f"goto {quick_dispatch - end}\n")
            if len(redirect) != len(STOCK_DISPATCH_PROLOGUE):
                raise ValueError("Quick Change redirect must replace exactly the stock prologue")
            patched[site:end] = redirect
            quick_back = symbol(stub_prog, "ml_quick_back") - IMAGE_BASE
            patched[BACK_ACTION_CALL:BACK_ACTION_CALL + 4] = call_bytes(quick_back, BACK_ACTION_CALL)

        menu_patch = radio_menu_patch.apply(stock, patched, symbol(stub_prog, "ml_main"),
                                           symbol(stub_prog, "ml_crc"), FAR_MENU_CPU,
                                           len(far_menu_body), crc16(far_menu_body), raw_assembly,
                                           preceding_patches=morse_disable.patches(stock) if disable_morse else ())
        import radio_battery_patch
        battery_entry = symbol(far_program, "radio_battery_draw")
        if not FAR_MENU_CPU <= battery_entry < FAR_MENU_CPU + len(far_menu_body):
            raise ValueError("Battery renderer exceeds the verified far-menu body")
        battery_patch = radio_battery_patch.apply(stock, patched, battery_entry, raw_assembly)
        if ble_native:
            ble_patch = apply_ble_kiss(stock, patched, ble_native, raw_assembly, out)
        if rx_options:
            import radio_rx_options_patch
            code, symbols = rx_options
            targets = {name: address - IMAGE_BASE for name, address in symbols.items()}
            rx_patch = radio_rx_options_patch.apply(stock, patched, code, targets, raw_assembly)
    raw = out / "h9_toolbox_modules_NOT_FOR_FLASH.raw"
    raw.write_bytes(patched)

    package = out / "h9_toolbox_modules_OFFLINE_EXPERIMENT.fw"
    if package.exists():
        package.unlink()
    run([sys.executable, str(TOOLS / "h9-firmware-research" / "firmware.py"), "repack", str(stock_package),
         "--app", str(raw), "--output", str(package)])
    sys.path.insert(0, str(RESEARCH / "h9-flasher"))
    from h9_flasher import parse_firmware  # noqa: E402
    original, target = parse_firmware(stock_package).image, parse_firmware(package).image
    changed = {o for o in range(0, len(original), 4096) if original[o:o + 4096] != target[o:o + 4096]}
    expected = H9TB_SECTORS | {(HEAP_END_SITE + 0x5100) & ~0xFFF, (SERIAL_WRITE_SITE + 0x5100) & ~0xFFF}
    expected |= kiss_sectors
    if aprs_mute:
        expected |= {(site + 0x5100) & ~0xFFF for site, _, _ in mute_sites}
    if disable_morse:
        for site, old, _ in morse_disable.patches(stock):
            first = (site + 0x5100) & ~0xFFF
            last = (site + 0x5100 + len(old) - 1) & ~0xFFF
            expected.update(range(first, last + 0x1000, 0x1000))
    if auto_tx:
        expected |= {(site + 0x5100) & ~0xFFF for site, _, _ in RESIDENT_TX_CALLS}
    if menu_patch:
        if quick_change:
            expected |= {(site + 0x5100) & ~0xFFF for site in (STOCK_DISPATCH, BACK_ACTION_CALL)}
        expected |= {(site + 0x5100) & ~0xFFF for site, _ in radio_menu_patch.SPECTRUM_STOCK_CALLS}
        for _, start, end in radio_menu_patch.REMOVED_UI:
            expected.update(range((start + 0x5100) & ~0xFFF, ((end - 1 + 0x5100) & ~0xFFF) + 0x1000, 0x1000))
    if label_patch:
        expected |= {(site + 0x5100) & ~0xFFF for site, _, _ in CHANNEL_NAME_CALLS + CHANNEL_CLONE_CALLS}
    if band_33cm_patch:
        expected |= {(site + 0x5100) & ~0xFFF for site, _, _ in TX_33CM_HOOKS}
    for patch in (battery_patch, ble_patch, rx_patch):
        if patch:
            expected.update(int(sector, 16) for sector in patch["changed_flash_sectors"])
    if changed != expected:
        raise ValueError(f"changed sectors {sorted(map(hex, changed))}, expected {sorted(map(hex, expected))}")
    return {
        "app_sha256": sha256(patched).hexdigest(),
        "package_sha256": sha256(package.read_bytes()).hexdigest(),
        "flash_sha256": sha256(target).hexdigest(),
        "changed_flash_sectors": [hex(c) for c in sorted(changed)],
        "stub_bytes": len(stub), "stub_sha256": sha256(stub).hexdigest(),
        "firmware_version": version_text,
        "loader_api": api_version,
        "stub_symbols": {n: hex(symbol(stub_prog, n)) for n in ("ml_hotkey", "ml_main", "ml_api", "ml_read")},
        "heap_end": hex(heap_end),
        "aprs_service_ram": {"start": hex(APRS_SERVICE_RAM), "end": hex(LOAD)},
        "serial_write": hex(serial_write),
        "resource_write_protection": {"start": "0x3b6000", "end_exclusive": "0x400000"},
        "morse_disabled": {"enabled": disable_morse, "menu_entry_hidden": disable_morse,
                           "code_bytes_removed": sum(end - start for start, end, _ in morse_disable.REMOVED)
                           if disable_morse else 0, "hardware_tested": False},
        "aprs_mute": {"enabled": aprs_mute,
                      "setting": "journal" if resident else "build-time", "hardware_tested": False},
        "resident_beacon": {"flash_offset": hex(resident_flash), "start_ram": hex(RESIDENT_RAM),
                            "body_bytes": len(resident), "crc16": f"{crc16(resident):04x}",
                            "sha256": sha256(resident).hexdigest(),
                            "screen_crc16": f"{resident_screen_crc:04x}", "auto_tx": auto_tx}
                           if resident else None,
        "resident_tx_hooks": tx_hooks,
        "unified_menu": menu_patch,
        "quick_change": quick_change and unified_menu,
        "channel_labels": label_patch,
        "band_33cm": band_33cm_patch,
        "battery_percent": battery_patch,
        "ble_kiss": ble_patch,
        "rx_options": rx_patch,
        "dev_kiss": kiss,
        "flash_helpers": {"app_offset": hex(FLASH_HELPERS), "bytes": len(flash),
                          "sha256": sha256(flash).hexdigest(), "exports": [name for name, _ in FLASH_EXPORTS]}
                         if flash is not None else None,
    }


def build(stock_image: Path, stock_package: Path, toolchain: Path, out: Path,
          aprs_mute: bool = False, disable_morse: bool = False, dev_kiss: bool = False,
          resident_beacon: bool = False, *, flash_shared: bool = False, auto_tx: bool = False,
          far_menu: bool = False, radio_menu_preview: bool = False,
          unified_menu: bool = False, quick_change: bool = True,
          band_33cm: bool = True, firmware_version: str | None = None) -> dict:
    stock = stock_image.read_bytes()
    if sha256(stock).hexdigest() != STOCK_SHA256:
        raise ValueError("Expected the exact official v1.0.38 main application")
    if sha256(stock_package.read_bytes()).hexdigest() != STOCK_PACKAGE_SHA256:
        raise ValueError("Expected the exact official v1.0.38 .fw package")
    if flash_shared and not resident_beacon:
        raise ValueError("--flash-shared needs --resident-beacon")
    if far_menu and not flash_shared:
        raise ValueError("--far-menu needs --flash-shared")
    if radio_menu_preview and not far_menu:
        raise ValueError("--radio-menu-preview needs --far-menu")
    if unified_menu and not (aprs_mute and disable_morse):
        raise ValueError("Unified menu uses the dev feature set: --aprs-mute --disable-morse")
    if (not quick_change or not band_33cm) and not unified_menu:
        raise ValueError("Quick Change and 33 cm options require the unified menu")
    if auto_tx and not (resident_beacon and flash_shared and aprs_mute and disable_morse and dev_kiss):
        raise ValueError("--resident-tx needs the full shared-flash dev build")
    out.mkdir(parents=True, exist_ok=True)
    if unified_menu:
        run([sys.executable, "-I", str(ROOT / "menu-replacement" / "generate_manuals.py"), str(stock_image)])
    resident = build_resident(out, toolchain, auto_tx=auto_tx) if resident_beacon else None
    rx_options = build_rx_options(out, toolchain, kiss_reply=auto_tx) if unified_menu else None
    ble_native = build_ble_kiss(out, toolchain, rx_options[1]["h9_reply_poll"]) if rx_options and auto_tx else None
    modules, flash, far_menu_body = build_modules(out, toolchain, resident_beacon,
                                                 flash_shared=flash_shared, auto_tx=auto_tx,
                                                 far_menu=far_menu, radio_menu_preview=radio_menu_preview,
                                                 unified_menu=unified_menu, quick_change=quick_change,
                                                 band_33cm=band_33cm, firmware_version=firmware_version)
    screen_crc = crc16(next(m["body"] for m in modules if m["name"] == "APRS BEACON")) if resident else None
    firmware = build_firmware(stock, stock_package, out, aprs_mute, disable_morse, dev_kiss, resident, screen_crc,
                              flash=flash, auto_tx=auto_tx, unified_menu=unified_menu,
                              far_menu_body=far_menu_body, ble_native=ble_native, rx_options=rx_options,
                              quick_change=quick_change, band_33cm=band_33cm,
                              firmware_version=firmware_version)
    starter_modules = [m for m in modules if not m.get("catalog_only")]
    data = bundle(starter_modules)
    parse_bundle(data)
    coverage_report = None
    if unified_menu:
        sys.path.insert(0, str(ROOT / "menu-replacement"))
        import coverage as menu_coverage
        coverage_report = menu_coverage.validate(module_ids={m["name"] for m in modules})
        (out / "native-menu-coverage.json").write_text(json.dumps(coverage_report, indent=2) + "\n")
    (out / "h9_modules.bin").write_bytes(data)
    if far_menu_body is not None:
        (out / "menu_0xEA000_OFFLINE.bin").write_bytes(far_menu_body)
    # One .h9mod per app (a one-module bundle) for the App Manager's "Add module".
    (out / "modules").mkdir(exist_ok=True)
    catalog_modules = []
    for m in modules[1:]:
        single = bundle([m])
        parse_bundle(single)
        filename = m["name"].lstrip(".").lower().replace(" ", "_") + ".h9mod"
        (out / "modules" / filename).write_bytes(single)
        if m.get("catalog_only"):
            catalog_modules.append({"file": filename, "sha256": sha256(single).hexdigest()})
    manifest = {
        "kind": "h9_toolbox_module_loader_experiment",
        "base": "H9 Toolbox Firmware app 1334a32c (Brick Breaker removed; S2 service kept)",
        "firmware": firmware,
        "bundle": {"slot_directory": hex(SLOT_DIRECTORY), "data": hex(SLOT_DATA), "bytes": len(data),
                   "sha256": sha256(data).hexdigest(),
                   "modules": [{"name": m["name"], "bytes": len(m["body"]), "entry": hex(m["entry"]),
                                "crc16": hex(crc16(m["body"]))} for m in starter_modules]},
        "hardware_observation": "Not yet flashed",
    }
    if catalog_modules:
        manifest["catalog_modules"] = catalog_modules
    if far_menu_body is not None:
        manifest["far_menu"] = {"flash_offset": hex(FAR_MENU_FLASH), "cpu_address": hex(FAR_MENU_CPU),
                                "bytes": len(far_menu_body), "sha256": sha256(far_menu_body).hexdigest(),
                                "required_with_bundle": True, "hardware_tested": False}
    manifest["radio_menu_preview"] = radio_menu_preview
    if coverage_report:
        manifest["native_menu_coverage"] = {"active_rows": coverage_report["active_rows"],
                                           "implemented_rows": coverage_report["implemented_rows"],
                                           "retired_rf_sms_rows": len(coverage_report["retired_rf_sms_rows"]),
                                           "report": "native-menu-coverage.json", "hardware_tested": False}
    (out / "h9_toolbox_modules-manifest.json").write_text(json.dumps(manifest, indent=1) + "\n")
    return manifest


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--stock-image", type=Path, required=True)
    parser.add_argument("--stock-package", type=Path, required=True)
    parser.add_argument("--output", type=Path, default=ROOT / "build")
    parser.add_argument("--aprs-mute", action="store_true", help="Experimental normal-mode CH-B speaker gate")
    parser.add_argument("--disable-morse", action="store_true", help="Hide stock CW and block its keying and message paths")
    parser.add_argument("--dev-kiss", action="store_true", help="Include the KISS main firmware changes from dev")
    parser.add_argument("--resident-beacon", action="store_true",
                        help="Include the reboot-persistent resident scheduler and mute setting")
    parser.add_argument("--flash-shared", action="store_true",
                        help="Put common app routines in the retired Morse space and build the matching API 5 bundle")
    parser.add_argument("--resident-tx", action="store_true",
                        help="Enable resident beacon TX at the stock timed-beacon boundary")
    parser.add_argument("--far-menu", action="store_true",
                        help="Build the grouped menu in far flash with an 8-byte RAM trampoline")
    parser.add_argument("--radio-menu-preview", action="store_true",
                        help="Show stock radio labels in the grouped menu without setting handlers; offline only")
    parser.add_argument("--unified-menu", action="store_true",
                        help="Replace native Menu entry and include saved radio setting editors")
    parser.add_argument("--no-quick-change", action="store_true", help="Keep the stock Back and hold-# keypad actions")
    parser.add_argument("--no-33cm", action="store_true", help="Keep the factory frequency limits and omit the 900TX setting")
    parser.add_argument("--firmware-version", help="Override the default firmware version for this build")
    args = parser.parse_args()
    if args.resident_beacon and not (args.aprs_mute and args.disable_morse and args.dev_kiss):
        parser.error("--resident-beacon needs --aprs-mute, --disable-morse and --dev-kiss")
    if args.flash_shared and not args.resident_beacon:
        parser.error("--flash-shared needs --resident-beacon")
    if args.resident_tx and not (args.resident_beacon and args.flash_shared):
        parser.error("--resident-tx needs --resident-beacon and --flash-shared")
    if args.far_menu and not args.flash_shared:
        parser.error("--far-menu needs --flash-shared")
    if args.radio_menu_preview and not args.far_menu:
        parser.error("--radio-menu-preview needs --far-menu")
    if args.unified_menu and (not args.far_menu or args.radio_menu_preview):
        parser.error("--unified-menu needs --far-menu and excludes --radio-menu-preview")
    bundled = RESEARCH / "toolchain" / "jieli" / "jieli-linux-toolchains-20260730.1"
    toolchain = Path(os.environ.get("JIELI_TOOLCHAIN", bundled)).expanduser().resolve()
    if not (toolchain / "pi32v2").is_dir():
        raise SystemExit(f"No JieLi toolchain at {toolchain}: run sh firmware-research/toolchain/jieli/setup.sh")
    print(json.dumps(build(args.stock_image.resolve(), args.stock_package.resolve(), toolchain,
                           args.output.resolve(), args.aprs_mute, args.disable_morse,
                           args.dev_kiss, args.resident_beacon, flash_shared=args.flash_shared,
                           auto_tx=args.resident_tx, far_menu=args.far_menu,
                           radio_menu_preview=args.radio_menu_preview,
                           unified_menu=args.unified_menu, quick_change=not args.no_quick_change,
                           band_33cm=not args.no_33cm, firmware_version=args.firmware_version), indent=1))
    print("Offline build only; not hardware tested")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
