"""Preserve the pinned stock manual QR images losslessly in a compact palette."""
from hashlib import sha256
from pathlib import Path
import sys

STOCK_SHA256 = "11a07bc0b7f23ba809451256004f26e31547f1c251bbbc5f02ef905c968f9cd3"


def pack_bits(data):
    """Encode PackBits literal and repeat runs of at most 128 bytes."""
    packed = bytearray()
    at = 0
    while at < len(data):
        repeat = 1
        while repeat < 128 and at + repeat < len(data) and data[at + repeat] == data[at]:
            repeat += 1
        if repeat >= 3:
            packed.extend((257 - repeat, data[at]))
            at += repeat
        else:
            start = at
            while at < len(data) and at - start < 128:
                if at + 2 < len(data) and data[at] == data[at + 1] == data[at + 2]:
                    break
                at += 1
            packed.append(at - start - 1)
            packed.extend(data[start:at])
    return packed


def unpack_bits(data):
    unpacked = bytearray()
    at = 0
    while at < len(data):
        command = data[at]
        at += 1
        if command < 128:
            end = at + command + 1
            if end > len(data):
                raise ValueError("Truncated manual literal run")
            unpacked.extend(data[at:end])
            at = end
        elif command > 128:
            unpacked.extend(bytes((data[at],)) * (257 - command))
            at += 1
    return unpacked


def encode(image):
    colors = list(dict.fromkeys(int.from_bytes(image[i:i+2], "big") for i in range(0, len(image), 2)))
    bits = (len(colors) - 1).bit_length()
    packed = bytearray((len(image) // 2 * bits + 7) // 8)
    for pixel in range(len(image) // 2):
        index = colors.index(int.from_bytes(image[pixel*2:pixel*2+2], "big"))
        bit = pixel * bits
        packed[bit // 8] |= (index << (bit % 8)) & 255
        if bit % 8 + bits > 8: packed[bit // 8 + 1] |= index >> (8 - bit % 8)
    compressed = pack_bits(packed)
    decoded = unpack_bits(compressed)
    if decoded != packed:
        raise ValueError("Manual PackBits round trip failed")
    # Use the firmware's bit order and compare every pixel with the stock image.
    at = bucket = available = 0
    for pixel in range(0, len(image), 2):
        if available < bits:
            bucket |= decoded[at] << available
            at += 1
            available += 8
        index = bucket & ((1 << bits) - 1)
        if colors[index] != int.from_bytes(image[pixel:pixel+2], "big"):
            raise ValueError("Manual pixel round trip failed")
        bucket >>= bits
        available -= bits
    return colors, bits, compressed

def generate(stock):
    if sha256(stock).hexdigest() != STOCK_SHA256: raise ValueError("Expected pinned factory v1.0.38")
    lines = ['/* Generated from the three factory manual QR assets using PackBits. */',
             '#ifndef RADIO_MANUAL_IMAGES_H', '#define RADIO_MANUAL_IMAGES_H', '#include <stdint.h>']
    pages = [('GMRS MANUAL',0xA2EB2),('HAM MANUAL',0xA54FA),('VIDEO GUIDE',0xA7B42)]
    widths = []
    for n, (_, offset) in enumerate(pages):
        colors, bits, compressed = encode(stock[offset:offset+9800])
        widths.append(bits)
        lines.append(f'static const uint16_t manual_palette_{n}[] = {{'+','.join(hex(c) for c in colors)+'};')
        lines.append(f'static const uint8_t manual_pixels_{n}[] = {{')
        for at in range(0, len(compressed), 24): lines.append('    '+','.join(hex(c) for c in compressed[at:at+24])+',')
        lines.append('};')
    lines += ['struct radio_manual_image { const char *name; const uint16_t *palette; const uint8_t *pixels; unsigned bits; };',
              'static const struct radio_manual_image manual_images[] = {']
    for n, ((name, _), bits) in enumerate(zip(pages, widths)):
        lines.append(f'    {{"{name}", manual_palette_{n}, manual_pixels_{n}, {bits}}},')
    lines += ['};', '#endif', '']
    return '\n'.join(lines)

if __name__ == '__main__':
    Path(__file__).with_name('radio_manual_images.h').write_text(generate(Path(sys.argv[1]).read_bytes()), encoding='utf-8')
