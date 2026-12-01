#!/usr/bin/env python3
"""Bridge the TD-H9 Bluetooth or USB KISS stream to local KISS TCP and AGWPE."""

from __future__ import annotations

import argparse
import asyncio
import contextlib
import errno
import getpass
import logging
import math
import re
import warnings
from uuid import UUID

from agwpe import Agwpe
from ax25 import kiss_frame

LOG = logging.getLogger("h9-kiss-bridge")
MIN_TX_GAP = 1.60
RX_TX_GUARD = 0.70
USB_BAUD = 115200
USB_CHUNK = 256
CANONICAL_UUIDS = tuple(f"0000000{kind}-ba2a-46c9-ae49-01b0961f68bb" for kind in (1, 2, 3))
LEGACY_UUIDS = tuple(f"0000af0{kind}-0000-1000-8000-00805f9b34fb" for kind in (0, 1, 2))
CANONICAL_MODEM_LIMITS = (329, 511)  # Raw AX.25 bytes and complete modem frame bytes.
LEGACY_MODEM_LIMITS = (246, 255)
MODEM_FRAME_OVERHEAD = 9
KISS_FRAME_OVERHEAD = 3  # Open FEND, command and close FEND.
MAX_KISS_FRAME = CANONICAL_MODEM_LIMITS[1] - MODEM_FRAME_OVERHEAD + KISS_FRAME_OVERHEAD
PIN_REFUSALS = {
    ord("B"): "The radio rejected the PIN. Restart the bridge with the correct PIN.",
    ord("L"): "The radio requires a PIN. Restart the bridge with --allow-tx --radio-pin.",
    ord("X"): "The radio locked PIN attempts. Reset the lockout on the radio before trying again.",
}


class RadioPinError(ConnectionError):
    pass


def prompt_radio_pin() -> bytes:
    with warnings.catch_warnings():
        # Refuse getpass's fallback if this terminal cannot hide the input.
        warnings.simplefilter("error", getpass.GetPassWarning)
        try:
            pin = getpass.getpass("Radio PIN: ")
        except (getpass.GetPassWarning, EOFError):
            raise ValueError("--radio-pin needs a terminal with hidden input") from None
    if not re.fullmatch(r"[!-~]{4,8}", pin):
        raise ValueError("The radio PIN must be 4–8 printable ASCII characters without spaces")
    return pin.encode("ascii")


def bluetooth_uuid(value: str) -> str:
    """Normalize 16-bit, 32-bit, or full Bluetooth UUIDs for Bleak."""
    value = value.strip().lower()
    if re.fullmatch(r"[0-9a-f]{4}", value):
        value = f"0000{value}-0000-1000-8000-00805f9b34fb"
    elif re.fullmatch(r"[0-9a-f]{8}", value):
        value = f"{value}-0000-1000-8000-00805f9b34fb"
    try:
        return str(UUID(value))
    except ValueError as exc:
        raise argparse.ArgumentTypeError(f"Invalid Bluetooth UUID: {value}") from exc


def parse_args(argv=None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Connect or monitor the H9 through local KISS TCP or AGWPE."
    )
    target = parser.add_mutually_exclusive_group(required=True)
    target.add_argument("--scan", action="store_true", help="List nearby Bluetooth LE device identifiers")
    target.add_argument(
        "--device",
        help="Exact BLE device address or platform identifier shown by Bleak",
    )
    target.add_argument("--usb-port", help="Radio USB serial port such as COM4 or /dev/cu.usbmodem101")
    parser.add_argument("--legacy-af00", action="store_true",
                        help="Use the older AF00 service and send each frame in one write")
    parser.add_argument("--service", type=bluetooth_uuid, help="Override the BLE service UUID")
    parser.add_argument("--write-char", type=bluetooth_uuid, help="Override the BLE write UUID")
    parser.add_argument("--notify-char", type=bluetooth_uuid, help="Override the BLE notification UUID")
    parser.add_argument(
        "--port", type=int, default=8100, help="Loopback KISS TCP port (default: 8100)"
    )
    parser.add_argument("--agwpe-port", type=int,
                        help="Loopback Pat and Paracon port (default 8000; 0 disables AGWPE)")
    parser.add_argument("--max-frame-size", type=int, default=MAX_KISS_FRAME,
                        help=f"Maximum encoded KISS frame size in bytes (default {MAX_KISS_FRAME})")
    parser.add_argument("--tx-gap", type=float, default=MIN_TX_GAP,
                        help="Minimum quiet seconds between complete frames (default 1.60)")
    parser.add_argument("--rx-guard", type=float, default=RX_TX_GUARD,
                        help="Minimum quiet seconds after incoming radio bytes before a write (default 0.70)")
    parser.add_argument(
        "--allow-tx",
        action="store_true",
        help="Forward bytes from the local KISS client to the radio; may transmit over RF",
    )
    parser.add_argument("--radio-pin", action="store_true",
                        help="Prompt for the existing radio PIN for canonical BLE transmission")
    args = parser.parse_args(argv)
    if args.usb_port is not None and (args.legacy_af00 or args.radio_pin or args.service or
                                     args.write_char or args.notify_char):
        parser.error("--usb-port cannot be combined with BLE UUID, legacy AF00 or radio PIN options")
    args.legacy_af00 |= args.service == LEGACY_UUIDS[0]
    service, write, notify = LEGACY_UUIDS if args.legacy_af00 else CANONICAL_UUIDS
    args.service = args.service or service
    args.write_char = args.write_char or write
    args.notify_char = args.notify_char or notify
    if args.radio_pin and (args.scan or not args.allow_tx or args.legacy_af00 or
                           (args.service, args.write_char, args.notify_char) != CANONICAL_UUIDS):
        parser.error("--radio-pin requires --device, --allow-tx and the canonical BLE profile")
    if not 1 <= args.port <= 65535:
        parser.error("--port must be between 1 and 65535")
    if args.agwpe_port is None:
        args.agwpe_port = 0 if args.port == 8000 else 8000
    if not 0 <= args.agwpe_port <= 65535 or args.agwpe_port == args.port:
        parser.error("--agwpe-port must be zero or an unused port distinct from --port")
    if not 3 <= args.max_frame_size <= 512:
        parser.error("--max-frame-size must be between 3 and 512")
    if any(not math.isfinite(delay) or delay < 0 for delay in (args.tx_gap, args.rx_guard)):
        parser.error("--tx-gap and --rx-guard must be finite and nonnegative")
    return args


class KissFrames:
    """Bounded streaming framer; preserves encoded escapes and discards empty frames."""
    def __init__(self, limit: int = 4096) -> None:
        self.limit = limit
        self.buffer: bytearray | None = None

    def feed(self, data: bytes) -> list[bytes]:
        frames = []
        for byte in data:
            if byte == 0xC0:
                if self.buffer:
                    frames.append(b"\xc0" + bytes(self.buffer) + b"\xc0")
                self.buffer = bytearray()
            elif self.buffer is not None:
                self.buffer.append(byte)
                if len(self.buffer) + 2 > self.limit:
                    LOG.error("Discarded oversized KISS frame (limit %d)", self.limit)
                    self.buffer = None
        return frames


def kiss_payload(frame: bytes) -> bytes:
    if len(frame) < 3 or frame[0] != 0xC0 or frame[-1] != 0xC0:
        raise ValueError("Incomplete KISS frame")
    decoded = bytearray()
    escape = False
    for byte in frame[1:-1]:
        if escape:
            if byte not in (0xDC, 0xDD):
                raise ValueError("Invalid KISS escape")
            decoded.append(0xC0 if byte == 0xDC else 0xDB)
            escape = False
        elif byte == 0xDB:
            escape = True
        elif byte == 0xC0:
            raise ValueError("Unexpected KISS delimiter")
        else:
            decoded.append(byte)
    if escape:
        raise ValueError("Incomplete KISS escape")
    if not decoded or decoded[0] != 0:
        raise ValueError("Only KISS port-0 data is supported; configuration/exit blocked")
    if len(decoded) < 2:
        raise ValueError("Empty KISS data payload")
    return bytes(decoded[1:])


def modem_kiss_size(raw: bytes, limits: tuple[int, int]) -> int:
    raw_limit, modem_limit = limits
    if len(raw) > raw_limit:
        raise ValueError("AX.25 frame exceeds the H9 modem's raw transmit limit")
    stuffed_bytes = len(raw) + raw.count(b"\xc0") + raw.count(b"\xdb")
    if stuffed_bytes + MODEM_FRAME_OVERHEAD > modem_limit:
        raise ValueError("AX.25 frame exceeds the H9 modem's escaped transmit limit")
    if len(raw) < 15 or raw[6] & 1 or not any(
        raw[end] & 1 for end in range(13, min(70, len(raw) - 1), 7)
    ):
        raise ValueError("AX.25 needs a destination, a source and a control byte, with up to eight digipeaters")
    return stuffed_bytes + KISS_FRAME_OVERHEAD


class KissTcpBridge:
    def __init__(self, args: argparse.Namespace, radio_pin: bytes | None = None) -> None:
        self.args = args
        self.serial_port = None
        self.ble = None
        self.write_characteristic = None
        self.write_with_response = False
        self.disconnected = asyncio.Event()
        self.radio_queue: asyncio.Queue[bytes] | None = None
        self.client_active = False
        self.client_writer = None
        self.last_tx = self.last_rx = -math.inf
        self.tx_lock = asyncio.Lock()
        self.rx_frames = KissFrames()
        self.agw = None
        self._unlock = b"\xc0\x06H9PU" + radio_pin + b"\xc0" if radio_pin else None
        self.pin_refusal = None

    def on_radio_bytes(self, _characteristic: object, data: bytes | bytearray) -> None:
        """Forward the radio byte stream and assemble complete KISS frames for AGWPE."""
        self.last_rx = asyncio.get_running_loop().time()
        LOG.debug("Radio RX, %d bytes", len(data))
        queue = self.radio_queue
        if queue is not None:
            try:
                queue.put_nowait(bytes(data))
            except asyncio.QueueFull:
                LOG.error("RX queue full; dropping %d radio bytes", len(data))
        if self.agw is not None or self.args.service == CANONICAL_UUIDS[0]:
            for frame in self.rx_frames.feed(data):
                if len(frame) == 8 and frame[1:6] == b"\x06H9PR":
                    reason = PIN_REFUSALS.get(frame[6])
                    if reason and not self.pin_refusal:
                        self.pin_refusal = reason
                        LOG.warning("%s", reason)
                    continue
                if self.agw is None:
                    continue
                try:
                    raw = kiss_payload(frame)
                except ValueError:
                    continue
                self.agw.receive(raw)

    async def forward_radio_to_client(
        self, queue: asyncio.Queue[bytes], writer: asyncio.StreamWriter
    ) -> None:
        while True:
            data = await queue.get()
            writer.write(data)
            await writer.drain()

    def chunk_capacity(self):
        if self.serial_port is not None:
            return USB_CHUNK
        size = self.write_characteristic.max_write_without_response_size
        if self.write_with_response:
            return min(size, self.ble.mtu_size - 3)
        return size

    def modem_limits(self):
        return LEGACY_MODEM_LIMITS if self.args.legacy_af00 else CANONICAL_MODEM_LIMITS

    def capacity(self):
        wire_limit = self.modem_limits()[1] - MODEM_FRAME_OVERHEAD + KISS_FRAME_OVERHEAD
        size = min(self.args.max_frame_size, wire_limit)
        return min(size, self.chunk_capacity()) if self.args.legacy_af00 else size

    def fits_ax25(self, raw: bytes):
        try:
            return modem_kiss_size(raw, self.modem_limits()) <= self.capacity()
        except ValueError:
            return False

    async def send_ax25(self, raw, valid):
        return await self.write_client_bytes_to_radio(kiss_frame(raw), valid=valid)

    def check_tx_link(self):
        if self.pin_refusal:
            raise RadioPinError(self.pin_refusal)
        if self.disconnected.is_set():
            raise ConnectionError("Radio is not connected")

    async def wait_for_tx(self, valid):
        loop = asyncio.get_running_loop()
        while self.args.allow_tx and valid():
            self.check_tx_link()
            delay = max(self.last_tx + self.args.tx_gap, self.last_rx + self.args.rx_guard) - loop.time()
            if delay <= 0:
                return True
            await asyncio.sleep(delay)
        return False

    async def write_wire(self, data: bytes) -> None:
        if self.serial_port is None:
            await self.ble.write_gatt_char(self.write_characteristic, data,
                                           response=self.write_with_response)
            return
        if await asyncio.to_thread(self.serial_port.write, data) != len(data):
            raise ConnectionError("USB serial accepted only part of a KISS write")

    async def write_client_bytes_to_radio(self, frame: bytes, *, valid=lambda: True) -> bool:
        try:
            modem_kiss_size(kiss_payload(frame), self.modem_limits())
        except ValueError as exc:
            LOG.warning("Dropped KISS frame: %s", exc)
            return False
        if not self.args.allow_tx:
            LOG.warning("TX blocked; dropped %d-byte complete KISS frame", len(frame))
            return False
        if self.serial_port is None and (self.ble is None or self.write_characteristic is None):
            raise ConnectionError("Radio is not connected")
        capacity = self.capacity()
        if len(frame) > capacity:
            raise ConnectionError(
                f"Complete KISS frame is {len(frame)} bytes; limit is {capacity}. "
                "Reduce AX.25 packet length.")
        async with self.tx_lock:
            loop = asyncio.get_running_loop()
            chunk_size = self.chunk_capacity()
            if chunk_size < 1 or (self.args.legacy_af00 and len(frame) > chunk_size):
                raise ConnectionError("BLE write capacity is too small for this KISS frame")
            if self._unlock and len(self._unlock) > chunk_size:
                raise ConnectionError("BLE write capacity is too small for the radio PIN unlock")
            fragmented = len(frame) > chunk_size
            unlock_started = started = False
            try:
                if self._unlock:
                    if not await self.wait_for_tx(valid):
                        return False
                    # H9PU has no success reply. It permits one data frame,
                    # so write it immediately before that frame under the same lock.
                    unlock_started = True
                    try:
                        await self.write_wire(self._unlock)
                    except Exception:
                        raise ConnectionError("Could not send the radio PIN unlock") from None
                for offset in range(0, len(frame), chunk_size):
                    if not await self.wait_for_tx(valid):
                        if unlock_started or started:
                            self.disconnected.set()
                        return False
                    started = True
                    await self.write_wire(frame[offset:offset + chunk_size])
            except RadioPinError:
                if started and fragmented:
                    self.disconnected.set()
                raise
            except (Exception, asyncio.CancelledError):
                # Close an interrupted transaction so no later write can
                # finish a partial frame or use a leftover authorization.
                if unlock_started or (started and (fragmented or self.serial_port is not None)):
                    self.disconnected.set()
                raise
            self.last_tx = loop.time()
            self.check_tx_link()
        LOG.debug("Radio TX handed off %d encoded bytes", len(frame))
        return True

    async def handle_tcp_client(
        self, reader: asyncio.StreamReader, writer: asyncio.StreamWriter
    ) -> None:
        if self.client_active or (self.agw is not None and self.agw.link is not None):
            LOG.warning("KISS TCP client rejected: another client is using the radio")
            writer.close()
            await writer.wait_closed()
            return

        self.client_active = True
        self.client_writer = writer
        queue: asyncio.Queue[bytes] = asyncio.Queue(maxsize=256)
        self.radio_queue = queue
        pump = asyncio.create_task(self.forward_radio_to_client(queue, writer))
        peer = writer.get_extra_info("peername")
        LOG.info("KISS TCP client connected: %s", peer)
        framer = KissFrames()
        try:
            while data := await reader.read(4096):
                for frame in framer.feed(data):
                    await self.write_client_bytes_to_radio(frame)
        except (ConnectionError, OSError) as exc:
            LOG.warning("KISS forwarding stopped: %s", exc)
        finally:
            if self.radio_queue is queue:
                self.radio_queue = None
            pump.cancel()
            with contextlib.suppress(asyncio.CancelledError, ConnectionError, OSError):
                await pump
            writer.close()
            with contextlib.suppress(ConnectionError, OSError):
                await writer.wait_closed()
            self.client_active = False
            self.client_writer = None
            LOG.info("KISS TCP client disconnected")

    async def run(self) -> None:
        if self.args.usb_port is not None:
            await self.run_usb()
        else:
            await self.run_ble()

    async def read_usb(self, port) -> None:
        def read_available():
            return port.read(min(USB_CHUNK, port.in_waiting) or 1)

        try:
            while not self.disconnected.is_set():
                data = await asyncio.to_thread(read_available)
                if data:
                    self.on_radio_bytes(None, data)
        finally:
            self.disconnected.set()

    async def run_usb(self) -> None:
        try:
            import serial
        except ImportError:
            raise RuntimeError("Install the USB serial dependency with python -m pip install pyserial") from None

        with serial.Serial(self.args.usb_port, USB_BAUD, timeout=0.1, write_timeout=2) as port:
            self.serial_port = port
            LOG.info("Opened USB serial %s at %d baud", self.args.usb_port, USB_BAUD)
            LOG.info("On the radio, enable Radio Tools → USB KISS and return to the channel screen")
            receiver = asyncio.create_task(self.read_usb(port))
            try:
                await self.serve_clients()
            finally:
                self.disconnected.set()
                await receiver

    async def run_ble(self) -> None:
        from bleak import BleakClient, BleakScanner

        if self._unlock:
            logging.getLogger("bleak").setLevel(logging.WARNING)
        device = await BleakScanner.find_device_by_address(self.args.device, timeout=15)
        if device is None:
            raise RuntimeError(f"BLE device not found: {self.args.device}")

        async with BleakClient(device, disconnected_callback=lambda _: self.disconnected.set()) as ble:
            self.ble = ble
            service = ble.services.get_service(self.args.service)
            if service is None:
                raise RuntimeError(f"BLE service not found: {self.args.service}")

            write_char = service.get_characteristic(self.args.write_char)
            notify_char = service.get_characteristic(self.args.notify_char)
            if write_char is None:
                raise RuntimeError(f"Writable characteristic not found: {self.args.write_char}")
            if notify_char is None:
                raise RuntimeError(f"Notification characteristic not found: {self.args.notify_char}")

            write_properties = set(write_char.properties)
            self.write_with_response = not self.args.legacy_af00 and "write" in write_properties
            if not self.write_with_response and "write-without-response" not in write_properties:
                raise RuntimeError("Selected BLE characteristic does not support the required write method")
            if not ({"notify", "indicate"} & set(notify_char.properties)):
                raise RuntimeError("Selected BLE characteristic does not support notifications or indications")

            self.write_characteristic = write_char
            LOG.info("BLE MTU=%d; write payload=%d; KISS frame limit=%d",
                     ble.mtu_size, self.chunk_capacity(), self.capacity())
            await ble.start_notify(notify_char, self.on_radio_bytes)
            LOG.info("BLE connected on %s", self.args.service)
            if self._unlock:
                LOG.info("Radio PIN unlock is enabled for each outgoing frame")
            await self.serve_clients()

    async def serve_clients(self) -> None:
        if self.args.agwpe_port:
            self.agw = Agwpe(send_raw=self.send_ax25, fits_raw=self.fits_ax25,
                             raw_in_use=lambda: self.client_active, allow_tx=self.args.allow_tx)
        LOG.info("TX ENABLED" if self.args.allow_tx else "Receive-only (default)")
        LOG.info("TX spacing %.2f s, RX-to-TX guard %.2f s", self.args.tx_gap, self.args.rx_guard)

        server = await asyncio.start_server(
            self.handle_tcp_client, host="127.0.0.1", port=self.args.port
        )
        async with server:
            LOG.info("KISS TCP on 127.0.0.1:%d", self.args.port)
            if self.agw is None:
                await self.wait_for_disconnect()
            else:
                try:
                    agw_server = await asyncio.start_server(
                        self.agw.handle, host="127.0.0.1", port=self.args.agwpe_port)
                    async with agw_server:
                        LOG.info("AGWPE on 127.0.0.1:%d, radio port 0", self.args.agwpe_port)
                        await self.wait_for_disconnect()
                except OSError as error:
                    if error.errno != errno.EADDRINUSE:
                        raise
                    LOG.warning("AGWPE port %d is busy. KISS TCP is still available.", self.args.agwpe_port)
                    await self.agw.close()
                    self.agw = None
                    await self.wait_for_disconnect()
        raise ConnectionError("Radio disconnected; stopped local listeners")

    async def wait_for_disconnect(self) -> None:
        try:
            await self.disconnected.wait()
        finally:
            if self.client_writer is not None:
                self.client_writer.close()
            if self.agw is not None:
                await self.agw.close()


async def scan() -> None:
    from bleak import BleakScanner

    devices = await BleakScanner.discover(timeout=8, return_adv=True)
    for address, (device, adv) in sorted(devices.items()):
        name = adv.local_name or device.name or "(unnamed)"
        print(f"{address}  {name}")


def main() -> None:
    logging.basicConfig(
        level=logging.INFO,
        format="%(asctime)s %(levelname)s %(message)s",
    )
    args = parse_args()
    try:
        pin = prompt_radio_pin() if args.radio_pin else None
        asyncio.run(scan() if args.scan else KissTcpBridge(args, pin).run())
    except KeyboardInterrupt:
        LOG.info("Stopped")
    except ImportError as exc:
        LOG.error("Install the Bluetooth dependency with python -m pip install -r requirements.txt")
        raise SystemExit(1) from exc
    except Exception as exc:
        LOG.error("Bridge stopped: %s", exc)
        raise SystemExit(1) from exc


if __name__ == "__main__":
    main()
