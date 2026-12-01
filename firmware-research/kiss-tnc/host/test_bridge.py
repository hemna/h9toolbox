import argparse
import asyncio
from contextlib import redirect_stderr
import getpass
import io
from pathlib import Path
from queue import Empty, Queue
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import AsyncMock, Mock, patch
import warnings
from ax25 import Frame, UI, kiss_frame
from bridge import KissFrames, KissTcpBridge, RadioPinError, kiss_payload, parse_args, prompt_radio_pin
from run_pat import run as run_pat


def packet(payload=b"A"):
    return kiss_frame(Frame("N0CALL-7", "N1TEST-10", UI, data=payload).encode())


class FramingTests(unittest.TestCase):
    def test_h9_profile_defaults(self):
        args = parse_args(["--device", "test"])
        self.assertFalse(args.allow_tx)
        self.assertEqual(args.tx_gap, 1.60)
        self.assertEqual(args.rx_guard, 0.70)
        self.assertEqual(args.service, "00000001-ba2a-46c9-ae49-01b0961f68bb")
        self.assertEqual(args.write_char, "00000002-ba2a-46c9-ae49-01b0961f68bb")
        self.assertEqual(args.notify_char, "00000003-ba2a-46c9-ae49-01b0961f68bb")
        self.assertEqual(args.max_frame_size, 505)
        self.assertFalse(args.legacy_af00)

    def test_legacy_profile_and_uuid_overrides(self):
        for selection in (["--legacy-af00"], ["--service", "af00"]):
            args = parse_args(["--device", "test", *selection])
            self.assertTrue(args.legacy_af00)
            self.assertEqual(args.write_char, "0000af01-0000-1000-8000-00805f9b34fb")
            self.assertEqual(args.notify_char, "0000af02-0000-1000-8000-00805f9b34fb")
        args = parse_args(["--device", "test", "--write-char", "ab01"])
        self.assertEqual(args.write_char, "0000ab01-0000-1000-8000-00805f9b34fb")

    def test_pin_option_requires_canonical_tx(self):
        self.assertTrue(parse_args(["--device", "test", "--allow-tx", "--radio-pin"]).radio_pin)
        for options in (["--device", "test"], ["--scan", "--allow-tx"],
                        ["--device", "test", "--allow-tx", "--legacy-af00"],
                        ["--device", "test", "--allow-tx", "--write-char", "1234"]):
            with redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
                parse_args([*options, "--radio-pin"])

    def test_usb_port_is_an_exclusive_transport(self):
        args = parse_args(["--usb-port", "COM4"])
        self.assertEqual(args.usb_port, "COM4")
        self.assertFalse(args.allow_tx)
        for other in (["--device", "test"], ["--scan"], ["--legacy-af00"],
                      ["--allow-tx", "--radio-pin"], ["--service", "af00"]):
            with redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
                parse_args(["--usb-port", "COM4", *other])

    def test_hidden_pin_prompt_validates_and_declines_echo_fallback(self):
        with patch("bridge.getpass.getpass", return_value="A1#z"):
            self.assertEqual(prompt_radio_pin(), b"A1#z")
        for invalid in ("123", "123456789", "abc d", "a1é3"):
            with patch("bridge.getpass.getpass", return_value=invalid), self.assertRaises(ValueError) as error:
                prompt_radio_pin()
            self.assertNotIn(invalid, str(error.exception))

        def echo_fallback(_prompt):
            warnings.warn("No hidden input", getpass.GetPassWarning)
            self.fail("Should stop before reading echoed input")

        with patch("bridge.getpass.getpass", side_effect=echo_fallback):
            with self.assertRaisesRegex(ValueError, "terminal with hidden input"):
                prompt_radio_pin()

    def test_tcp_boundaries_and_empty_delimiters(self):
        frame = bytes.fromhex('c0 00 41 db dc db dd c0')
        stream = b'noise\xc0\xc0' + frame + frame
        for split in range(len(stream) + 1):
            decoder = KissFrames()
            self.assertEqual(decoder.feed(stream[:split]) + decoder.feed(stream[split:]), [frame, frame])
        self.assertEqual(kiss_payload(frame), b'A\xc0\xdb')

    def test_oversize_recovers(self):
        decoder = KissFrames(8)
        self.assertEqual(decoder.feed(b'\xc0\x00' + b'x'*9 + b'\xc0\x00A\xc0'), [b'\xc0\x00A\xc0'])

    def test_reject_commands_ports_and_bad_escapes(self):
        for frame in [b'\xc0\xff\xc0', b'\xc0\x01A\xc0', b'\xc0\x10A\xc0', b'\xc0\x00\xdb\xc0',
                      b'\xc0\x00\xdbX\xc0', b'\xc0\x00A', b'\xc0\x00A\xc0B\xc0']:
            with self.assertRaises(ValueError):
                kiss_payload(frame)

class ForwardTests(unittest.IsolatedAsyncioTestCase):
    def bridge(self, tx=True, *, legacy=False, capacity=182, pin=None):
        args = parse_args(["--device", "test", "--tx-gap", "0", "--rx-guard", "0"])
        args.allow_tx = tx
        args.legacy_af00 = legacy
        bridge = KissTcpBridge(args, pin)
        bridge.ble = argparse.Namespace(write_gatt_char=AsyncMock(), mtu_size=capacity + 3)
        bridge.write_characteristic = argparse.Namespace(max_write_without_response_size=capacity)
        return bridge

    async def test_one_write_per_complete_frame(self):
        bridge = self.bridge(legacy=True)
        frame = packet(b"A" * 90)
        await bridge.write_client_bytes_to_radio(frame)
        bridge.ble.write_gatt_char.assert_awaited_once_with(bridge.write_characteristic, frame, response=False)
        with self.assertRaises(ConnectionError):
            await bridge.write_client_bytes_to_radio(packet(b"A" * 180))

    async def test_canonical_fragments_follow_att_and_never_interleave(self):
        bridge = self.bridge()
        bridge.write_with_response = True
        bridge.ble.mtu_size = 23
        frame_a = packet(b"\xc0\xdb" * 30)
        frame_b = packet(b"B" * 50)
        self.assertEqual(bridge.capacity(), 505)
        self.assertEqual(bridge.chunk_capacity(), 20)

        async def yield_between_writes(*args, **kwargs):
            await asyncio.sleep(0)

        bridge.ble.write_gatt_char.side_effect = yield_between_writes
        pending = asyncio.create_task(bridge.write_client_bytes_to_radio(frame_a))
        self.assertTrue(await bridge.write_client_bytes_to_radio(frame_b))
        self.assertTrue(await pending)
        writes = bridge.ble.write_gatt_char.await_args_list
        self.assertTrue(all(len(call.args[1]) <= 20 and call.kwargs["response"] for call in writes))
        decoder = KissFrames()
        self.assertEqual([frame for call in writes for frame in decoder.feed(call.args[1])], [frame_b, frame_a])

    async def test_no_write_when_disabled_invalid_or_oversize(self):
        bridge = self.bridge(False)
        self.assertFalse(await bridge.write_client_bytes_to_radio(packet()))
        bridge.args.allow_tx = True
        for frame in (b'\xc0\xff\xc0', b'\xc0\x00A\xc0', packet(b'A' * 314), packet(b'\xc0' * 244)):
            self.assertFalse(await bridge.write_client_bytes_to_radio(frame))
        bridge.args.max_frame_size = 100
        with self.assertRaises(ConnectionError):
            await bridge.write_client_bytes_to_radio(packet(b"A" * 90))
        bridge.ble.write_gatt_char.assert_not_awaited()

    async def test_maximum_valid_escaped_frame_crosses_small_mtu(self):
        bridge = self.bridge(capacity=20)
        self.assertFalse(await bridge.write_client_bytes_to_radio(packet(b"A" * 139 + b"\xdb" * 174)))
        exact = packet(b"A" * 140 + b"\xdb" * 173)
        self.assertEqual(len(exact), 505)
        self.assertTrue(await bridge.write_client_bytes_to_radio(exact))
        self.assertEqual(b"".join(call.args[1] for call in bridge.ble.write_gatt_char.await_args_list), exact)
        self.assertTrue(bridge.fits_ax25(kiss_payload(exact)))
        self.assertFalse(bridge.fits_ax25(kiss_payload(packet(b"A" * 314))))

        legacy = self.bridge(legacy=True, capacity=512)
        self.assertEqual(legacy.capacity(), 249)
        self.assertFalse(await legacy.write_client_bytes_to_radio(packet(b"A" * 229 + b"\xdb")))
        self.assertTrue(await legacy.write_client_bytes_to_radio(packet(b"A" * 228 + b"\xdb")))

    async def test_failed_fragment_closes_session_before_another_frame(self):
        bridge = self.bridge(capacity=20)
        bridge.ble.write_gatt_char.side_effect = [None, OSError("dropped write")]
        with self.assertRaisesRegex(OSError, "dropped write"):
            await bridge.write_client_bytes_to_radio(packet(b"A" * 40))
        self.assertTrue(bridge.disconnected.is_set())
        with self.assertRaisesRegex(ConnectionError, "not connected"):
            await bridge.write_client_bytes_to_radio(packet(b"B" * 40))
        self.assertEqual(bridge.ble.write_gatt_char.await_count, 2)

    async def test_revoked_guard_closes_an_incomplete_frame(self):
        bridge = self.bridge(capacity=20)
        self.assertFalse(await bridge.write_client_bytes_to_radio(
            packet(b"A" * 40), valid=lambda: not bridge.ble.write_gatt_char.await_count))
        self.assertEqual(bridge.ble.write_gatt_char.await_count, 1)
        self.assertTrue(bridge.disconnected.is_set())

    async def test_pin_unlock_is_one_shot_and_serialized_with_each_frame(self):
        bridge = self.bridge(capacity=20, pin=b"A1#z")
        frame_a, frame_b = packet(b"A" * 50), packet(b"B" * 50)

        async def yield_on_write(*args, **kwargs):
            await asyncio.sleep(0)

        bridge.ble.write_gatt_char.side_effect = yield_on_write
        await asyncio.gather(*(bridge.write_client_bytes_to_radio(frame) for frame in (frame_a, frame_b)))
        writes = [call.args[1] for call in bridge.ble.write_gatt_char.await_args_list]
        unlock = b"\xc0\x06H9PUA1#z\xc0"
        decoder = KissFrames()
        self.assertEqual([frame for chunk in writes for frame in decoder.feed(chunk)],
                         [unlock, frame_a, unlock, frame_b])

    async def test_pin_rejection_blocks_retries_without_printing_pin(self):
        for status in (b"B", b"L", b"X"):
            bridge = self.bridge(capacity=20, pin=b"A1#z")

            async def reject_pin(*args, **kwargs):
                bridge.on_radio_bytes(None, b"\xc0\x06H9P")
                bridge.on_radio_bytes(None, b"R" + status + b"\xc0")

            bridge.ble.write_gatt_char.side_effect = reject_pin
            with self.assertLogs("h9-kiss-bridge", "WARNING") as log:
                for _ in range(2):
                    with self.assertRaises(RadioPinError):
                        await bridge.write_client_bytes_to_radio(packet())
            bridge.ble.write_gatt_char.assert_awaited_once()
            self.assertFalse(bridge.disconnected.is_set())
            self.assertNotIn("A1#z", str(log.output))

    async def test_pin_transport_error_does_not_disclose_the_write(self):
        bridge = self.bridge(capacity=20, pin=b"A1#z")
        bridge.ble.write_gatt_char.side_effect = OSError("failed write of H9PUA1#z")
        with self.assertRaisesRegex(ConnectionError, "Could not send the radio PIN unlock") as error:
            await bridge.write_client_bytes_to_radio(packet())
        self.assertNotIn("A1#z", str(error.exception))
        self.assertTrue(bridge.disconnected.is_set())
        bridge.ble.write_gatt_char.assert_awaited_once()

    async def test_pacing_respects_fresh_rx_and_previous_tx(self):
        bridge = self.bridge()
        bridge.args.tx_gap = 0.04
        bridge.args.rx_guard = 0.03
        loop = asyncio.get_running_loop()
        sent_at = []
        bridge.ble.write_gatt_char.side_effect = lambda *a, **kw: sent_at.append(loop.time())
        frame = packet()
        await bridge.write_client_bytes_to_radio(frame)
        pending = asyncio.create_task(bridge.write_client_bytes_to_radio(frame))
        await asyncio.sleep(0.02)
        bridge.on_radio_bytes(None, bytearray(frame))
        seen_at = bridge.last_rx
        await pending
        self.assertGreaterEqual(sent_at[1] - sent_at[0], bridge.args.tx_gap)
        self.assertGreaterEqual(sent_at[1] - seen_at, bridge.args.rx_guard)

    async def test_tcp_fragmented_tx_and_unchanged_rx(self):
        bridge = self.bridge()
        server = await asyncio.start_server(bridge.handle_tcp_client, '127.0.0.1', 0)
        async with server:
            reader, writer = await asyncio.open_connection('127.0.0.1', server.sockets[0].getsockname()[1])
            first, second = packet(b"ABC"), packet(b"DEF")
            writer.write(first[:6])
            await writer.drain()
            await asyncio.sleep(0.02)
            bridge.ble.write_gatt_char.assert_not_awaited()
            writer.write(first[6:] + second)
            await writer.drain()
            await asyncio.sleep(0.02)
            self.assertEqual([c.args[1] for c in bridge.ble.write_gatt_char.await_args_list], [first, second])
            bridge.on_radio_bytes(None, bytearray(b'\xc0\x00RX\xc0'))
            self.assertEqual(await asyncio.wait_for(reader.readexactly(5), 1), b'\xc0\x00RX\xc0')
            writer.close()
            await writer.wait_closed()
            await asyncio.sleep(0.02)


class FakeSerial:
    in_waiting = 256

    def __init__(self):
        self.incoming, self.outgoing = Queue(), Queue()
        self.closed = False

    def __enter__(self):
        return self

    def __exit__(self, *args):
        self.closed = True

    def read(self, size):
        try:
            value = self.incoming.get(timeout=0.01)
        except Empty:
            return b""
        if isinstance(value, Exception):
            raise value
        return value

    def write(self, data):
        self.outgoing.put(data)
        return len(data)


class UsbTests(unittest.IsolatedAsyncioTestCase):
    async def test_usb_serial_forwards_kiss_both_ways_and_closes_on_unplug(self):
        args = parse_args(["--usb-port", "COM4", "--allow-tx", "--agwpe-port", "0",
                           "--tx-gap", "0", "--rx-guard", "0"])
        bridge = KissTcpBridge(args)
        fake = FakeSerial()
        serial = argparse.Namespace(Serial=Mock(return_value=fake))
        start_server = asyncio.start_server
        listener = asyncio.get_running_loop().create_future()

        async def bind_ephemeral(handle, *, host, port):
            server = await start_server(handle, host=host, port=0)
            listener.set_result(server.sockets[0].getsockname()[1])
            return server

        with patch.dict(sys.modules, {"serial": serial}), patch("bridge.asyncio.start_server", bind_ephemeral):
            task = asyncio.create_task(bridge.run())
            self.addAsyncCleanup(self.stop_bridge, task)
            port = await asyncio.wait_for(listener, 1)
            reader, writer = await asyncio.open_connection("127.0.0.1", port)
            self.addAsyncCleanup(writer.wait_closed)
            self.addCleanup(writer.close)
            frame = packet(b"A" * 313)
            writer.write(frame)
            await writer.drain()
            writes = [await asyncio.to_thread(fake.outgoing.get, True, 1) for _ in range(2)]
            self.assertEqual(writes, [frame[:256], frame[256:]])

            response = packet(b"\xc0\xdb")
            fake.incoming.put(response[:-3])
            fake.incoming.put(response[-3:])
            self.assertEqual(await asyncio.wait_for(reader.readexactly(len(response)), 1), response)

            fake.incoming.put(OSError("USB device removed"))
            self.assertEqual(await asyncio.wait_for(reader.read(), 1), b"")
            with self.assertRaisesRegex(OSError, "USB device removed"):
                await asyncio.wait_for(task, 1)
        serial.Serial.assert_called_once_with("COM4", 115200, timeout=0.1, write_timeout=2)
        self.assertTrue(fake.closed)

    async def stop_bridge(self, task):
        if not task.done():
            task.cancel()
            await asyncio.gather(task, return_exceptions=True)

    async def test_short_usb_write_stops_the_link_before_another_frame(self):
        bridge = KissTcpBridge(parse_args(["--usb-port", "COM4", "--allow-tx"]))
        port = bridge.serial_port = argparse.Namespace(write=Mock(return_value=4))
        frame = packet()
        with self.assertRaisesRegex(ConnectionError, "only part"):
            await bridge.write_client_bytes_to_radio(frame)
        with self.assertRaisesRegex(ConnectionError, "not connected"):
            await bridge.write_client_bytes_to_radio(frame)
        port.write.assert_called_once_with(frame)


class LaunchTests(unittest.TestCase):
    def test_pat_passes_pin_prompt_flag_to_bridge(self):
        self.assertEqual(self.bridge_command(device="test", usb_port=None, radio_pin=True),
                         ["--device", "test", "--allow-tx", "--radio-pin"])

    def test_pat_passes_usb_port_to_bridge(self):
        self.assertEqual(self.bridge_command(device=None, usb_port="COM4", radio_pin=False),
                         ["--usb-port", "COM4", "--allow-tx"])

    def bridge_command(self, **target):
        with (
            TemporaryDirectory() as folder,
            patch("run_pat.verify_ports"),
            patch("run_pat.shutil.which", return_value="pat"),
            patch("run_pat.subprocess.Popen") as start,
            patch("run_pat.wait_for_radio", side_effect=RuntimeError("ready")),
        ):
            config = Path(folder) / "pat.json"
            config.write_text('{"mycall": "N0CALL"}', encoding="utf-8")
            start.return_value.poll.return_value = 0
            args = argparse.Namespace(pat="pat", pat_config=config, gateway=None,
                                      legacy_af00=False, allow_tx=True, **target)
            with self.assertRaisesRegex(RuntimeError, "ready"):
                run_pat(args)
        start.assert_called_once()
        return start.call_args.args[0][3:]


if __name__ == '__main__':
    unittest.main()
