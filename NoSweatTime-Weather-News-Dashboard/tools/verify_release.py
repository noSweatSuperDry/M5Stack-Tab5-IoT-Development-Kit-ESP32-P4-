"""Verify packaged hashes, flash ranges, merged bytes, and app partition fit."""
import hashlib
import json
from pathlib import Path
import struct

root=Path(__file__).resolve().parents[1]
version=json.loads((root/'build'/'project_description.json').read_text())['project_version']
out = root / 'release' / version
manifest = json.loads((out / 'flasher_args.json').read_text())
assert manifest['extra_esptool_args']['chip'] == 'esp32p4'
assert manifest['flash_settings']['flash_size'] == '16MB'
merged = (out / f'nosweat_dashboard-{version}-merged.bin').read_bytes()
ranges = []
for offset, name in manifest['flash_files'].items():
    data = (out / name).read_bytes()
    start = int(offset, 0)
    assert data and start + len(data) <= 16 * 1024 * 1024, name
    assert merged[start:start + len(data)] == data, f'Merged mismatch: {name}'
    ranges.append((start, start + len(data)))
for a, b in zip(sorted(ranges), sorted(ranges)[1:]):
    assert a[1] <= b[0], 'Overlapping flash ranges'
partition_data = (out / manifest['partition-table']['file']).read_bytes()
app = (out / manifest['app']['file']).read_bytes()
found = False
for i in range(0, len(partition_data), 32):
    magic, kind, subtype, offset, size, label, flags = struct.unpack('<HBBII16sI', partition_data[i:i+32])
    if magic != 0x50AA:
        break
    if kind == 0 and subtype == 0:
        assert offset == int(manifest['app']['offset'], 0)
        assert len(app) <= size, 'Application does not fit factory partition'
        found = True
assert found, 'Factory app partition missing'
assert app[0] == 0xE9, 'Invalid ESP image magic'
for line in (out / 'SHA256SUMS').read_text().splitlines():
    expected, name = line.split('  ', 1)
    assert hashlib.sha256((out / name).read_bytes()).hexdigest() == expected, name
print(f'PASS: hashes, ESP32-P4 flash map, non-overlap, merged image bytes, partition fit ({len(app)} bytes)')
