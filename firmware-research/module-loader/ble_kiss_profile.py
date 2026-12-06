"""Expose the published Bluetooth LE KISS service on the pinned TD-H9 app."""

from hashlib import sha256
from struct import pack
from uuid import UUID


STOCK_SHA256 = "11a07bc0b7f23ba809451256004f26e31547f1c251bbbc5f02ef905c968f9cd3"
APP_BASE = 0x01E00100
APP_FLASH = 0x5100

STOCK_PROFILE_START, STOCK_PROFILE_END = 0xB5C9C, 0xB5DE9
STOCK_KISS_START, STOCK_KISS_END = 0xB5D6B, 0xB5DA9
PROFILE_POINTERS = (0x23FF6, 0x4FCEA)
PROFILE_SIZE_FIELDS = (0x4FCE2, 0x4FCF2)
# Unified menu draws its separately encoded, pixel-verified copies of the three
# manual images. Reserve part of the retired native HAM QR image here. The
# packet bridge can use app+0xA5504..0xA6F00 without overlapping this reservation.
PROFILE_START, PROFILE_LIMIT = 0xA6F00, 0xA7200
ADV_DATA = 0xA7094

ADV_BUILD_START, ADV_SUBMIT_CALL = 0x4E240, 0x4E272
STOCK_ADV_BUILD = bytes.fromhex(
    "03e1e867 52ee3080 49e00100 52ee3190 4ae00600 52ee32a0 bf43 bf44"
    " 682f b846 4830 40f05801 b845 d8ee6190 4023 4122 4227"
)
ADV_CONFIG_LENGTH = 0x4FCD0
ADV_MAX_LENGTH = 31
STOCK_ADV_SEND = bytes.fromhex("beea6e41")

SERVICE_UUID = UUID("00000001-ba2a-46c9-ae49-01b0961f68bb")
WRITE_UUID = UUID("00000002-ba2a-46c9-ae49-01b0961f68bb")
NOTIFY_UUID = UUID("00000003-ba2a-46c9-ae49-01b0961f68bb")
ADV_PACKET = bytes.fromhex("02 01 06 03 03 30 af 11 07") + SERVICE_UUID.bytes[::-1]


def att_record(handle: int, flags: int, attribute: int | UUID, value: bytes = b"") -> bytes:
    # JieLi's serialized ATT records are length, flags, handle, UUID and value.
    # Bit 9 selects a 128-bit attribute UUID (little-endian over the wire).
    if isinstance(attribute, UUID):
        flags |= 0x200
        encoded = attribute.bytes[::-1]
    else:
        encoded = pack("<H", attribute)
    return pack("<HHH", 6 + len(encoded) + len(value), flags, handle) + encoded + value


def packet_profile() -> bytes:
    """Use the stock KISS handles and standard UUIDs from BLE-KISS-API.md."""
    return b"".join((
        att_record(0x15, 0x02, 0x2800, SERVICE_UUID.bytes[::-1]),
        att_record(0x16, 0x02, 0x2803, b"\x0c\x17\x00" + WRITE_UUID.bytes[::-1]),
        att_record(0x17, 0x10c, WRITE_UUID),
        att_record(0x18, 0x02, 0x2803, b"\x10\x19\x00" + NOTIFY_UUID.bytes[::-1]),
        att_record(0x19, 0x10, NOTIFY_UUID),
        att_record(0x1A, 0x10a, 0x2902, b"\x00\x00"),
    ))


def profile_patches(stock: bytes) -> list[tuple[int, bytes, bytes]]:
    profile = (stock[STOCK_PROFILE_START:STOCK_KISS_START] + packet_profile()
               + stock[STOCK_KISS_END:STOCK_PROFILE_END])
    # custom_cfg_item_write(10) allows 0x300 payload bytes at app+0xA28E0.
    if stock[0xA28E0:0xA28E6] != pack("<HHH", 0x304, 0x300, 0xC4) or len(profile) > 0x300:
        raise ValueError("BLE KISS profile exceeds the pinned Bluetooth config slot")
    if PROFILE_START + len(profile) > ADV_DATA:
        raise ValueError("BLE KISS profile exceeds the reserved MAIN range")
    pointers = [(site, pack("<I", APP_BASE + STOCK_PROFILE_START), pack("<I", APP_BASE + PROFILE_START))
                for site in PROFILE_POINTERS]
    lengths = [(site, pack("<H", STOCK_PROFILE_END - STOCK_PROFILE_START), pack("<H", len(profile)))
               for site in PROFILE_SIZE_FIELDS]
    return [(PROFILE_START, stock[PROFILE_START:PROFILE_START + len(profile)], profile), *pointers, *lengths]


def advertising_patches(stock: bytes, assembler) -> list[tuple[int, bytes, bytes]]:
    length = len(ADV_PACKET)
    # Replace the seven-byte advertisement with the same flags and short
    # service plus BLE KISS. The stock transport still reads RAM at 0x122B8.
    # The separate 31-byte scan response at 0x122D7 keeps FF00 and the name.
    adv_slot = stock[0xA28A4:0xA28AA]
    if (adv_slot != pack("<HHH", 0x24, ADV_MAX_LENGTH, 0)
            or length > ADV_MAX_LENGTH or ADV_DATA + length > PROFILE_LIMIT):
        raise ValueError("BLE KISS UUID exceeds its advertising reservation")
    # The stock scan-response path already uses this memcpy at app+0x4E2B6.
    # Replay the active-advertisement flag and the call arguments in r0..r3.
    # The following scan-response construction also expects r9=1 and r10=6.
    builder = assembler(f"""
        r0 = r6 + 2024
        r1 = {APP_BASE + ADV_DATA:#x}
        r2 = {length}
        r3 = 0x021127A8
        call r3
        r3 = r6 + 2024
        r0 = 344
        r9 = 1
        b[r6+r0] = r9
        r10 = 6
        r0 = 3
        r1 = 2
        r2 = {length}
    """)
    span = ADV_SUBMIT_CALL - ADV_BUILD_START
    if len(builder) % 2 or len(builder) > span:
        raise ValueError("BLE KISS advertising builder exceeds the stock instruction span")
    config_length = assembler(f"r2 = {length}\n")
    # The config export keeps its original active-advertising check and uses
    # the same RAM packet as the live sender. Preserve the inactive length 0.
    return [
        (ADV_DATA, stock[ADV_DATA:ADV_DATA + length], ADV_PACKET),
        (ADV_BUILD_START, STOCK_ADV_BUILD, builder.ljust(span, b"\x00")),
        (ADV_CONFIG_LENGTH, bytes.fromhex("4227"), config_length),
    ]


def apply(stock: bytes, image: bytearray, assembler) -> dict:
    """Patch a unified-menu build after its original QR assets are retired."""
    if sha256(stock).hexdigest() != STOCK_SHA256 or len(image) != len(stock):
        raise ValueError("BLE KISS profile requires the exact factory v1.0.38 app")
    if image[STOCK_PROFILE_START:STOCK_PROFILE_END] != stock[STOCK_PROFILE_START:STOCK_PROFILE_END]:
        raise ValueError("BLE KISS profile conflicts with an existing ATT edit")
    if image[ADV_SUBMIT_CALL:ADV_SUBMIT_CALL + len(STOCK_ADV_SEND)] != STOCK_ADV_SEND:
        raise ValueError("BLE KISS profile conflicts with the stock advertising sender")

    edits = profile_patches(stock) + advertising_patches(stock, assembler)
    sectors = set()
    for site, before, after in edits:
        end = site + len(before)
        if len(before) != len(after) or stock[site:end] != before or image[site:end] != before:
            raise ValueError(f"BLE KISS profile overlaps an edit or differs from stock at app+{site:#x}")
        sectors.update((APP_FLASH + site + i) & ~0xFFF
                       for i, (a, b) in enumerate(zip(before, after)) if a != b)
    for site, before, after in edits:
        image[site:site + len(before)] = after
    return {
        "service_uuid": str(SERVICE_UUID),
        "write_uuid": str(WRITE_UUID),
        "notify_uuid": str(NOTIFY_UUID),
        "profile_app_offset": hex(PROFILE_START),
        "profile_bytes": len(edits[0][2]),
        "advertising_bytes": len(ADV_PACKET),
        "changed_flash_sectors": sorted(map(hex, sectors)),
        "hardware_tested": False,
    }
