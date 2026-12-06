"""Test stock pixel reuse and RX hook destinations with the production ISA."""

from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from build import asm, elf, objdump, table
from radio_rx_options_patch import apply, START, HOOKS, REPLY_SLEEP_HOOK


def assemble(source):
    obj = asm.assemble_source('    .section .text,"ax",@progbits\n' + source)
    return next(bytes(s.data) for s in elf.read(bytes(obj)).sections if s.name == ".text")


class RadioRxPatch(unittest.TestCase):
    def setUp(self):
        self.code = bytes(range(256)) * 3
        stock = bytearray(START + len(self.code))
        stock[START:] = bytes([0xff]) * len(self.code)
        for site, expected, name in HOOKS:
            stock[site:site + len(expected)] = expected
        self.stock = bytes(stock)
        self.image = stock
        self.targets = {name: START + i * 16 for i, (_, _, name) in enumerate(HOOKS)}

    def test_exact_span(self):
        result = apply(self.stock, self.image, self.code, self.targets, assemble)
        self.assertEqual(result["shim_bytes"], len(self.code))
        self.assertEqual(self.image[START:], self.code)
        d = objdump.decoder_for(table.load(), mcpu="r3")
        expected = bytearray(self.stock)
        expected[START:] = self.code
        for site, old, name in HOOKS:
            self.assertEqual(d.decode(self.image, site)[2:], (4, f"goto {self.targets[name] - site - 4}"))
            if len(old) == 6:
                self.assertEqual(d.decode(self.image, site + 4)[2:], (2, "nop"))
            expected[site:site + len(old)] = self.image[site:site + len(old)]
        self.assertEqual(self.image, expected)

    def test_reply_build_redirects_only_the_verified_saver_edge(self):
        site, original, name = REPLY_SLEEP_HOOK
        self.image[site:site + len(original)] = original
        self.stock = bytes(self.image)
        self.targets[name] = START + 96
        report = apply(self.stock, self.image, self.code, self.targets, assemble)
        self.assertIn(hex(site), report["hook_sites"])
        decode = objdump.decoder_for(table.load(), mcpu="r3").decode
        self.assertEqual(decode(self.image, site)[2:], (4, f"goto {self.targets[name]-site-4}"))

        damaged = bytearray(self.stock)
        damaged[site] ^= 1
        before = bytes(damaged)
        with self.assertRaisesRegex(ValueError, "differs from stock"):
            apply(self.stock, damaged, self.code, self.targets, assemble)
        self.assertEqual(bytes(damaged), before)

    def test_overlap_is_rejected(self):
        self.image[START + len(self.code) - 1] = 0
        before = bytes(self.image)
        with self.assertRaisesRegex(ValueError, "overlaps"):
            apply(self.stock, self.image, self.code, self.targets, assemble)
        self.assertEqual(self.image, before)


if __name__ == "__main__":
    unittest.main()
