"""Replace the pinned native root-menu function with the module loader entry."""
from hashlib import sha256

STOCK_SHA256 = "11a07bc0b7f23ba809451256004f26e31547f1c251bbbc5f02ef905c968f9cd3"
ROOT_START, ROOT_END = 0x6D326, 0x6D38E
IMAGE_BASE = 0x01E00100
HOME_DRAW = 0x55C44
CATEGORY_ENTRY, CATEGORY_END = 0x6ECAE, 0x6EEB2
SETTING_GETTER = 0x6F358
SPECTRUM_ENTRY, SPECTRUM_ENTRY_END = 0x876A0, 0x87710
SPECTRUM_RUN, SPECTRUM_RUN_END = 0x6F000, 0x6F03C
SPECTRUM_DRAW, SPECTRUM_DRAW_END = 0x84A82, 0x84AB4
SPECTRUM_POLL_CALL = 0x87764
SPECTRUM_BACK_CALL = 0x8493A
SPECTRUM_STOCK_CALLS = (
    (SPECTRUM_POLL_CALL, bytes.fromhex("bfea2ae4")),
    (SPECTRUM_BACK_CALL, bytes.fromhex("bfead9e7")),
)
REMOVED_UI = (
    ("list builder", 0x6811E, 0x682CC),
    ("root", ROOT_START, ROOT_END),
    ("category entry", CATEGORY_ENTRY, CATEGORY_END),
    ("setting getter", SETTING_GETTER, 0x70650),
    ("setting saver", 0x73496, 0x74C32),
)
UI_POINTERS = ((0xB6B88, HOME_DRAW), (0xB6BC4, ROOT_START), (0xB6C00, 0x6ECAE),
               (0xB6C3C, 0x6F358), (0xB6C60, 0x73496))


def spectrum_patches(stock, image, assembler):
    """Bridge the stock long-7 shortcut without restoring the retired menu."""
    for site, original in SPECTRUM_STOCK_CALLS:
        if stock[site:site + 4] != original or image[site:site + 4] != original:
            raise ValueError(f"Factory Spectrum call differs at app+{site:#x}")

    # The dispatcher already selected stock Scan row 5 and view 15.
    # With pending view 3, the list builder only clears the display.
    # Replay that clear and the Spectrum getter case, including its title
    # and footer draws. The getter tail was also reclaimed for the modem.
    enter = assembler(f"""
        r0 = 0xc3b5
        r0 = b[r0+0] (u)
        if (r0 != 28) goto toolbox_menu
        r0 = 0x11aac
        r1 = b[r0+0] (u)
        if (r1 != 3) goto toolbox_menu
        r1 = b[r0+4] (u)
        if (r1 != 4) goto toolbox_menu
        [--sp] = {{rets, r9-r4}}
        r4 = r0 + 36
        r3 = 0x01e50b7c
        call r3
        r0 = r4 + 4624
        r1 = 1
        r2 = 0
        b[r0+2] = r1
        [r0+4] = r2
        r2 = 14
        b[r0+3] = r2
        r0 = 1
        r3 = 0x01e6a934
        call r3
        r0 = 12
        h[r4+126] = r0
        r1 = 1
        r0 = 340
        [r4+r0<<2] = r1
        r0 = 257
        r1 = [r4+r0<<2]
        r0 = 5
        r3 = {IMAGE_BASE + SPECTRUM_DRAW:#x}
        goto r3
toolbox_menu:
        r3 = {IMAGE_BASE + ROOT_START:#x}
        goto r3
""")
    draw = assembler("""
        r1 = [r1+0]
        r0 = [r1+r0<<2]
        r3 = 0x01e68418
        call r3
        {rets, r9-r4} = [sp++]
        r3 = 0x01e6cd38
        goto r3
""")
    # OEM Back clears the sweep flag and falls through to native RF cleanup.
    # Consume Back there so the generic dispatcher cannot open a retired menu.
    # Change the home view only after the native Spectrum routine returns.
    run = assembler(f"""
        [--sp] = {{rets, r4}}
        r3 = 0x01e840bc
        call r3
        r4 = 0x11ad0
        r0 = 340
        r0 = [r4+r0<<2]
        if (r0 != 0) goto spectrum_return
        r1 = r4 + -32
        r0 = 1
        b[r1+0] = r0
        r0 = 0
        b[r4+54] = r0
        h[r4+126] = r0
        r0 = {IMAGE_BASE + HOME_DRAW:#x}
        [r4+524] = r0
        {{rets, r4}} = [sp++]
        goto r0
spectrum_return:
        {{pc, r4}} = [sp++]
""")
    patches = [(SPECTRUM_ENTRY, enter), (SPECTRUM_RUN, run), (SPECTRUM_DRAW, draw)]
    limits = (SPECTRUM_ENTRY_END, SPECTRUM_RUN_END, SPECTRUM_DRAW_END)
    for (start, code), limit in zip(patches, limits):
        if start + len(code) > limit:
            raise ValueError(f"Factory Spectrum helper at {start:#x} exceeds its cave ({len(code)} B)")
        if image[start:limit] != bytes(limit - start):
            raise ValueError(f"Factory Spectrum cave at {start:#x} is not empty")
    for site, target in ((SPECTRUM_POLL_CALL, SPECTRUM_RUN),
                         (SPECTRUM_BACK_CALL, 0x5E0CA)):
        call = assembler(f"call {target - site - 4}\n")
        if len(call) != 4:
            raise ValueError("Factory Spectrum hook must replace one stock call")
        patches.append((site, call))
    return patches


def apply(stock: bytes, image: bytearray, entry: int, crc_entry: int,
          far_address: int, far_length: int, far_crc: int, assembler, *, preceding_patches=()) -> dict:
    if sha256(stock).hexdigest() != STOCK_SHA256:
        raise ValueError("Native menu replacement requires factory 1.0.38")
    for site, target in UI_POINTERS:
        if int.from_bytes(stock[site:site + 4], "little") != IMAGE_BASE + target:
            raise ValueError("Native menu dispatch record changed")
    expected = bytearray(stock)
    for site, old, new in preceding_patches:
        if len(old) != len(new) or stock[site:site+len(old)] != old:
            raise ValueError("Unverified preceding menu patch")
        expected[site:site+len(old)] = new
    for name, start, end in REMOVED_UI:
        if image[start:end] != expected[start:end]:
            raise ValueError(f"Native {name} replacement overlaps an existing patch")
    spectrum = spectrum_patches(stock, image, assembler)
    # The stock dispatcher sets the current view and its draw callback before
    # calling the root. Use the same view/callback update as the stock
    # dispatcher (app+0x82466–0x82480), then draw view zero (home).
    code = assembler(f"""
        [--sp] = {{rets, r4}}
        r0 = {far_address:#x}
        r1 = {far_length}
        r4 = {crc_entry:#x}
        call r4
        r1 = {far_crc}
        if (r0 != r1) goto menu_recovery
        r4 = {entry:#x}
        call r4
        r4 = 0x11ad0
        r0 = 0
        b[r4+54] = r0
        r0 = {IMAGE_BASE + HOME_DRAW:#x}
        [r4+524] = r0
        {{rets, r4}} = [sp++]
        goto r0
menu_recovery:
        r4 = 0x02000d68
        call r4
menu_recovery_wait:
        goto menu_recovery_wait
""")
    if len(code) > ROOT_END - ROOT_START:
        raise ValueError("Native menu entry exceeds the removed root function")
    image[ROOT_START:ROOT_END] = code + bytes(ROOT_END - ROOT_START - len(code))
    redirect = assembler(f"r3 = {IMAGE_BASE + ROOT_START:#x}\n goto r3\n")
    spectrum_redirect = assembler(f"r3 = {IMAGE_BASE + SPECTRUM_ENTRY:#x}\n goto r3\n")
    removed = []
    for name, start, end in REMOVED_UI:
        if start != ROOT_START:
            trampoline = spectrum_redirect if start == SETTING_GETTER else redirect
            image[start:end] = trampoline + bytes(end - start - len(trampoline))
        removed.append({"name": name, "app_start": hex(start), "app_end": hex(end),
                        "bytes": end - start, "original_sha256": sha256(stock[start:end]).hexdigest()})
    for site, patch in spectrum:
        image[site:site + len(patch)] = patch
    return {"spectrum_hook_sites": [hex(site) for site, _ in SPECTRUM_STOCK_CALLS],
            "removed_app_start": hex(ROOT_START), "removed_app_end": hex(ROOT_END),
            "root_removed_bytes": ROOT_END - ROOT_START, "removed_bytes": sum(end-start for _,start,end in REMOVED_UI),
            "removed_functions": removed, "entry": hex(entry),
            "far_crc16": hex(far_crc), "guard_bytes": len(code),
            "bad_far_payload": "USB update recovery", "hardware_tested": False}
