"""Install the display mirror into a verified unified firmware image."""
from pathlib import Path

HERE = Path(__file__).resolve().parent
HEAP_END = 0x27000


def patch(app, loader, address, old, new):
    offset = address - loader.IMAGE_BASE
    if len(old) != len(new) or app[offset:offset + len(old)] != old:
        raise ValueError(f"Unexpected screenshot patch bytes at {address:#x}")
    app[offset:offset + len(old)] = new


def branch(loader, op, address, target):
    delta = target - address - 4
    obj = loader.asm.assemble_source(f"{op} {delta}\n")
    code = next(section.data for section in loader.elf.read(obj).sections if section.name == ".text")
    decoder = loader.objdump.decoder_for(loader.table.load(), mcpu="r3")
    actual = decoder.decode(code, 0)
    if len(code) != 4 or actual is None or actual[2:] != (4, f"{op} {delta}"):
        raise ValueError(f"Unexpected screenshot {op} encoding at {address:#x}")
    return code


def apply(app, loader, toolchain, out, transfer_submit, clone_reader, *, direct=False):
    start, end = loader.BLE_KISS_MODEM_SPILL_START, loader.BLE_KISS_MODEM_SPILL_END
    origin = loader.IMAGE_BASE + start
    if any(app[start:end]):
        raise ValueError("The screenshot window overlaps another main-flash payload")
    out = out / "screenshot"
    out.mkdir(exist_ok=True)
    objects = [loader.assemble(HERE / "hooks.s", out)]
    for name in ("screen", "native"):
        source = HERE / f"{name}.c"
        if direct:
            clang = toolchain / "pi32v2/bin/clang"
            obj = out / f"{name}.o"
            loader.run([str(clang), *loader.C_FLAGS, "-c", str(source), "-o", str(obj)])
        else:
            obj = loader.compile_c(source, out, toolchain)
        objects.append(obj)
    program = loader.link(objects, origin, "screen_lcd_hook", out, "screenshot",
                          keep=("screen_clone_hook",))
    code = bytearray(loader.text_of(program, origin))
    if len(code) > end - start:
        raise ValueError("Screenshot service exceeds the main-flash staging window")

    lcd_submit, clone_call = 0x01E4BEC4, 0x01E5D118
    for label, target in (("screen_lcd_resume", lcd_submit + 4), ("screen_clone_resume", clone_reader)):
        site = loader.symbol(program, label) - origin
        if code[site:site + 4] != bytes(4):
            raise ValueError(f"Invalid screenshot branch placeholder at {origin + site:#x}")
        code[site:site + 4] = branch(loader, "goto", origin + site, target)
    app[start:start + len(code)] = code
    lcd_prologue = bytes.fromhex("76042416")
    patch(app, loader, lcd_submit, lcd_prologue,
          branch(loader, "goto", lcd_submit, loader.symbol(program, "screen_lcd_hook")))
    patch(app, loader, transfer_submit, lcd_prologue,
          branch(loader, "goto", transfer_submit, lcd_submit))
    patch(app, loader, clone_call, branch(loader, "call", clone_call, clone_reader),
          branch(loader, "call", clone_call, loader.symbol(program, "screen_clone_hook")))
    heap = loader.IMAGE_BASE + loader.HEAP_END_SITE
    patch(app, loader, heap, b"\xc5\xff" + loader.BLE_KISS_RAM.to_bytes(4, "little"),
          b"\xc5\xff" + HEAP_END.to_bytes(4, "little"))
    sectors = {(site - loader.IMAGE_BASE + 0x5100) & ~0xfff for site in
               (lcd_submit, transfer_submit, clone_call, heap, origin, origin + len(code) - 1)}
    return {"app_offset": hex(start), "bytes": len(code), "heap_end": hex(HEAP_END),
            "changed_flash_sectors": sorted(map(hex, sectors))}
