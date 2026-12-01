"""Install the percentage renderer in the pinned v1.0.38 status painter."""

from pathlib import Path

HOOK = 0x51396
SHIM_START, SHIM_END = 0x87DD0, 0x87E38
STOCK_HOOK = bytes.fromhex("42e000f8")
STOCK_RETURN = bytes.fromhex("02835c04")
HOOK_ASM = Path(__file__).resolve().parents[1] / "src" / "battery_status_hook.s"


def apply(stock, image, far_draw, assembler):
    if stock[HOOK:HOOK + 4] != STOCK_HOOK or image[HOOK:HOOK + 4] != STOCK_HOOK:
        raise ValueError("Battery painter hook differs from stock")
    if stock[0x51486:0x5148A] != STOCK_RETURN or image[0x51486:0x5148A] != STOCK_RETURN:
        raise ValueError("Battery painter return differs from stock")
    shim = assembler(f".equ BATTERY_FAR_DRAW, {far_draw:#x}\n" + HOOK_ASM.read_text())
    end = SHIM_START + len(shim)
    if not shim or end > SHIM_END or image[SHIM_START:end] != bytes(len(shim)):
        raise ValueError("Battery painter shim overlaps existing instructions")
    redirect = assembler(f"goto {SHIM_START - HOOK - 4}\n")
    if len(redirect) != 4:
        raise ValueError("Battery painter redirect differs from the stock instruction width")
    image[SHIM_START:end] = shim
    image[HOOK:HOOK + 4] = redirect
    return {"hook_app_offset": hex(HOOK), "shim_app_offset": hex(SHIM_START),
            "shim_bytes": len(shim), "far_draw": hex(far_draw),
            "changed_flash_sectors": [hex((site + 0x5100) & ~0xFFF) for site in (HOOK, SHIM_START)],
            "hardware_tested": False}
