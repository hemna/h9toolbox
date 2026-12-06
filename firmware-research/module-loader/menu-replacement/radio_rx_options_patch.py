"""Install the native scan and RX settings in the pinned v1.0.38 main image."""

from pathlib import Path

# The verified BLE advertising reservation ends here in the retired manual image.
START, END = 0xA7200, 0xA77F0
HOOKS = (
    (0x05060A, bytes.fromhex("76041416"), "ml_rx_register_write"),
    (0x07B394, bytes.fromhex("03ff02107e01"), "ml_rx_close"),
    (0x07E218, bytes.fromhex("75040216"), "ml_pf_short"),
    (0x07E2F6, bytes.fromhex("74040416"), "ml_pf_long"),
    (0x089608, bytes.fromhex("501658ed0614"), "ml_rx_scan_counter"),
)
REPLY_SLEEP_HOOK = (0x07BACC, bytes.fromhex("50ee4914"), "ml_reply_sleep")
SOURCE = Path(__file__).resolve().parents[1] / "src" / "radio_rx_hooks.s"


def assembly():
    constants = {}
    names = ("RADIO_RX_OPTIONS_STATE", "RADIO_RX_SCAN_MASK")
    for line in Path(__file__).with_name("radio_rx_options.h").read_text().splitlines():
        fields = line.split()
        if len(fields) == 3 and fields[0] == "#define" and fields[1] in names:
            constants[fields[1]] = int(fields[2], 0)
    return "".join(f".equ {name}, {constants[name]:#x}\n" for name in names) + SOURCE.read_text()


def apply(stock, image, code, targets, assembler):
    """`targets` contains app offsets for each of the linked Pi32 hooks."""
    end = START + len(code)
    if not code or end > END or image[START:end] != stock[START:end]:
        raise ValueError("RX options shim overlaps existing instructions")
    redirects = []
    hooks = (*HOOKS, REPLY_SLEEP_HOOK) if REPLY_SLEEP_HOOK[2] in targets else HOOKS
    for site, expected, name in hooks:
        stop = site + len(expected)
        if stock[site:stop] != expected or image[site:stop] != expected:
            raise ValueError(f"RX options hook at {site:#x} differs from stock")
        target = targets[name]
        if not START <= target < end or target & 1:
            raise ValueError(f"RX options hook {name} is not in linked code")
        redirect = assembler(f"goto {target - site - 4}\n" + "nop\n" * ((len(expected) - 4) // 2))
        if len(redirect) != len(expected):
            raise ValueError("RX options redirect has the wrong instruction width")
        redirects.append((site, stop, redirect))
    for site, stop, redirect in redirects:
        image[site:stop] = redirect
    image[START:end] = code
    changed = {((site + 0x5100) & ~0xFFF) for site, _, _ in hooks}
    changed.update(range((START + 0x5100) & ~0xFFF, ((end - 1 + 0x5100) & ~0xFFF) + 1, 0x1000))
    return {"hook_sites": [hex(site) for site, _, _ in hooks], "shim_app_offset": hex(START),
            "shim_bytes": len(code), "changed_flash_sectors": [hex(sector) for sector in sorted(changed)],
            "hardware_tested": False}
