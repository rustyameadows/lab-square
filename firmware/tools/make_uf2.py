"""Wrap one ESP32-S3 application at OTA-relative offset zero for Adafruit TinyUF2."""
from pathlib import Path
import struct
import sys

image = Path(sys.argv[1]).read_bytes()
if len(image) < 32 or image[0] != 0xe9 or struct.unpack_from("<H", image, 12)[0] != 9:
    raise SystemExit("Expected an ESP32-S3 application image")
if image[32:36] != bytes.fromhex("3254cdab"):
    raise SystemExit("Expected an ESP-IDF application descriptor")
count = (len(image) + 255) // 256
with Path(sys.argv[2]).open("wb") as f:
    for i in range(count):
        header = struct.pack("<8I", 0x0a324655, 0x9e5d5157, 0x2000,
                             i * 256, 256, i, count, 0xc47e5767)
        data = image[i*256:(i+1)*256].ljust(256, b"\0")
        f.write(header + data + bytes(220) + struct.pack("<I", 0x0ab16f30))
