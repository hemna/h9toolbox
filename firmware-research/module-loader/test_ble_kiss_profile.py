"""Check the serialized ATT and advertising patches without a radio."""

from hashlib import sha256
from pathlib import Path
from struct import pack, unpack_from
import sys
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parent))
import ble_kiss_profile as profile
import build
from pi32v2isa import objdump, table


def assemble(source):
    obj = build.elf.read(build.asm.assemble_source(source))
    return bytes(next(section.data for section in obj.sections if section.name == ".text"))


def fixture():
    stock = bytearray(b"\xff" * profile.STOCK_PROFILE_END)
    for site in profile.PROFILE_POINTERS:
        stock[site:site + 4] = pack("<I", profile.APP_BASE + profile.STOCK_PROFILE_START)
    for site in profile.PROFILE_SIZE_FIELDS:
        stock[site:site + 2] = pack("<H", 333)
    start, end = profile.STOCK_PROFILE_START, profile.STOCK_PROFILE_END
    stock[start:end] = bytes(i % 256 for i in range(end - start))
    stock[0xA28A4:0xA28AA] = bytes.fromhex("24001f000000")
    stock[0xA28E0:0xA28E6] = bytes.fromhex("04030003c400")
    stock[profile.ADV_BUILD_START:profile.ADV_SUBMIT_CALL] = profile.STOCK_ADV_BUILD
    stock[profile.ADV_SUBMIT_CALL:profile.ADV_SUBMIT_CALL + 4] = bytes.fromhex("beea6e41")
    stock[profile.ADV_CONFIG_LENGTH:profile.ADV_CONFIG_LENGTH + 2] = bytes.fromhex("4227")
    return bytes(stock)


class BleKissProfile(unittest.TestCase):
    def test_service_has_standard_uuids_and_retains_stock_handles(self):
        packet = profile.packet_profile()
        service = bytes.fromhex("bb681f96b00149aec9462aba01000000")
        write = bytes.fromhex("bb681f96b00149aec9462aba02000000")
        notify = bytes.fromhex("bb681f96b00149aec9462aba03000000")
        cursor = 0
        for length, flags, handle, contents in (
            (24, 0x002, 0x15, bytes.fromhex("0028") + service),
            (27, 0x002, 0x16, bytes.fromhex("03280c1700") + write),
            (22, 0x30C, 0x17, write),
            (27, 0x002, 0x18, bytes.fromhex("0328101900") + notify),
            (22, 0x210, 0x19, notify),
            (10, 0x10A, 0x1A, bytes.fromhex("02290000")),
        ):
            self.assertEqual(unpack_from("<HHH", packet, cursor), (length, flags, handle))
            self.assertEqual(packet[cursor + 6:cursor + length], contents)
            cursor += length
        self.assertEqual(cursor, len(packet))
        self.assertEqual(profile.ADV_PACKET, bytes.fromhex("020106030330af1107") + service)

    def test_relocation_preserves_other_services_and_the_scan_response(self):
        stock = fixture()
        image = bytearray(stock)
        with patch.object(profile, "STOCK_SHA256", sha256(stock).hexdigest()):
            metadata = profile.apply(stock, image, assemble)

        start, end = profile.STOCK_PROFILE_START, profile.STOCK_PROFILE_END
        self.assertEqual(image[start:end], stock[start:end])
        length = metadata["profile_bytes"]
        self.assertEqual(length, 403)
        self.assertEqual(image[profile.PROFILE_START:profile.PROFILE_START + length],
                         stock[start:profile.STOCK_KISS_START] + profile.packet_profile()
                         + stock[profile.STOCK_KISS_END:end])
        for site in profile.PROFILE_POINTERS:
            self.assertEqual(unpack_from("<I", image, site)[0], profile.APP_BASE + profile.PROFILE_START)
        for site in profile.PROFILE_SIZE_FIELDS:
            self.assertEqual(unpack_from("<H", image, site)[0], length)

        length = metadata["advertising_bytes"]
        self.assertLessEqual(length, 31)
        self.assertEqual(image[profile.ADV_DATA:profile.ADV_DATA + length], profile.ADV_PACKET)
        self.assertEqual(image[profile.ADV_SUBMIT_CALL:0x4E2CC], stock[profile.ADV_SUBMIT_CALL:0x4E2CC])
        decode = objdump.decoder_for(table.load(), mcpu="r3").decode
        cursor, instructions = profile.ADV_BUILD_START, []
        while cursor < profile.ADV_SUBMIT_CALL:
            _, _, size, mnemonic = decode(image, cursor)
            instructions.append(mnemonic)
            cursor += size
        self.assertEqual(cursor, profile.ADV_SUBMIT_CALL)
        self.assertEqual(instructions[:6], [
            "r0 = r6 + 2024", f"r1 = {profile.APP_BASE + profile.ADV_DATA}", "r2 = 25",
            "r3 = 34678696", "call r3", "r3 = r6 + 2024",
        ])
        self.assertEqual(instructions[6:], [
            "r0 = 344", "r9 = 1", "b[r6+r0] = r9", "r10 = 6",
            "r0 = 3", "r1 = 2", "r2 = 25", "nop", "nop",
        ])
        self.assertEqual(decode(image, profile.ADV_CONFIG_LENGTH)[3], "r2 = 25")
        self.assertEqual(metadata["changed_flash_sectors"], ["0x29000", "0x53000", "0x54000", "0xac000"])

    def test_refuses_to_overwrite_a_changed_span(self):
        stock = fixture()
        for site in (profile.PROFILE_START, profile.PROFILE_POINTERS[0], profile.PROFILE_SIZE_FIELDS[0],
                     profile.STOCK_PROFILE_START, profile.ADV_DATA, profile.ADV_BUILD_START,
                     profile.ADV_SUBMIT_CALL, profile.ADV_CONFIG_LENGTH):
            with self.subTest(site=hex(site)), patch.object(profile, "STOCK_SHA256", sha256(stock).hexdigest()):
                image = bytearray(stock)
                image[site] ^= 1
                original = bytes(image)
                with self.assertRaises(ValueError):
                    profile.apply(stock, image, assemble)
                self.assertEqual(image, original)

    def test_rejects_unrecognized_firmware(self):
        stock = fixture()
        with self.assertRaisesRegex(ValueError, "exact factory"):
            profile.apply(stock, bytearray(stock), assemble)


if __name__ == "__main__":
    unittest.main()
