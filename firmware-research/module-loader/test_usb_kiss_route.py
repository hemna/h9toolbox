"""Check the linked USB KISS route and the unmodified clone fallback."""

from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import unittest

ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT))
import build
from pi32v2isa import objdump, table


class UsbKissRoute(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.origin = 0x01EA5700
        with TemporaryDirectory() as directory:
            out = Path(directory)
            fixture = out / "ingress.s"
            fixture.write_text('.section .text,"ax",@progbits\n.globl h9_usb_kiss_ingress\n'
                               'h9_usb_kiss_ingress:\nr0 = 0\nrts\n', encoding="ascii")
            route = build.assemble(ROOT / "src" / "usb_kiss_route.s", out)
            ingress = build.assemble(fixture, out)
            cls.program = build.link([route, ingress], cls.origin, "h9_usb_kiss_route", out, "usb_kiss_route")
            cls.code = build.text_of(cls.program, cls.origin)
        cls.decoder = objdump.decoder_for(table.load(), mcpu="r3")

    def address(self, name):
        return build.symbol(self.program, name)

    def instructions(self, begin, end):
        at = self.address(begin) - self.origin
        limit = self.address(end) - self.origin
        while at < limit:
            _, _, size, mnemonic = self.decoder.decode(self.code, at)
            yield self.origin + at, size, mnemonic
            at += size
        self.assertEqual(at, limit)

    def test_clone_route_bypasses_kplug_and_restores_cdc_arguments(self):
        self.assertEqual(build.call_bytes(0x78A6A, 0x78BAA), bytes.fromhex("bfea5eff"))
        ops = list(self.instructions("h9_usb_kiss_route", "h9_usb_kiss_write"))
        self.assertEqual([op for _, _, op in ops[1:4]], ["[--sp] = {rets, r5, r4}", "r4 = r0", "r5 = r1"])
        self.assertEqual([op for _, _, op in ops[6:]], [
            "r0 = r4", "r1 = r5", "r2 = 1", "{rets, r5, r4} = [sp++]",
            f"r3 = {0x01E78B6A}", "goto r3", "{pc, r5, r4} = [sp++]",
        ])
        for i, prefix, target in (
            (0, "if (r2 != 1) goto ", ops[10][0]),
            (4, "call ", self.address("h9_usb_kiss_ingress")),
            (5, "if (r0 != 0) goto ", ops[12][0]),
        ):
            at, size, op = ops[i]
            self.assertTrue(op.startswith(prefix), op)
            self.assertEqual(at + size + int(op[len(prefix):]), target)

    def test_write_preserves_stock_prefix_count(self):
        ops = self.instructions("h9_usb_kiss_write", "h9_usb_kiss_available")
        self.assertEqual([op for _, _, op in ops], [
            "[--sp] = {rets, r14-r4}", "r2 = r1", "r1 = r0", "r0 = 0",
            f"r3 = {0x01E5EE0C}", "call r3", "{pc, r14-r4} = [sp++]",
        ])

    def test_readiness_uses_stock_transport_cdc_object_and_flags(self):
        ops = list(self.instructions("h9_usb_kiss_available", "h9_usb_kiss_ingress"))
        self.assertEqual([op for _, _, op in ops], [
            "r0 = 0", f"r1 = {0xB864}", "r1 = b[r1+0] (u)", "if (r1 != 1) goto 28",
            f"r1 = {0x11C40}", "r1 = [r1+0]", "if (r1 == 0) goto 18",
            f"r1 = {0x1DDA8}", "r1 = b[r1+0] (u)", "r1 = r1 & 0x12", "if (r1 != 18) goto 2",
            "r0 = 1", "rts",
        ])


if __name__ == "__main__":
    unittest.main()
