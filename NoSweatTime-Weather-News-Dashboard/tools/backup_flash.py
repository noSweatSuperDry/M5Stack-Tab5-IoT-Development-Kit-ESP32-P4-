"""Read a full Tab5 flash backup in retryable blocks, then verify its digest."""
import argparse
import hashlib
from pathlib import Path
import subprocess
import sys

parser = argparse.ArgumentParser()
parser.add_argument('--port', required=True)
parser.add_argument('--output', required=True)
args = parser.parse_args()
output = Path(args.output)
output.parent.mkdir(parents=True, exist_ok=True)
base = [sys.executable, '-m', 'esptool', '--chip', 'esp32p4', '--port', args.port, '--baud', '460800']
parts = []
for index in range(16):
    part = output.with_suffix(f'.block{index:02d}')
    parts.append(part)
    if part.exists() and part.stat().st_size == 0x100000:
        print(f'Block {index + 1}/16 already saved', flush=True)
        continue
    for attempt in range(3):
        result = subprocess.run(base + ['read_flash', '--no-progress', hex(index * 0x100000), '0x100000', str(part)], capture_output=True, text=True)
        if result.returncode == 0 and part.stat().st_size == 0x100000:
            print(f'Block {index + 1}/16 saved', flush=True)
            break
        print(f'Block {index + 1}/16 retry {attempt + 1}: {result.stdout[-400:]} {result.stderr[-400:]}', flush=True)
    else:
        raise RuntimeError(f'Unable to read block {index}; saved blocks retained')
with output.open('wb') as destination:
    for part in parts:
        destination.write(part.read_bytes())
subprocess.run(base + ['verify_flash', '0x0', str(output)], check=True)
output.with_suffix('.sha256').write_text(hashlib.sha256(output.read_bytes()).hexdigest() + '  ' + output.name + '\n')
for part in parts:
    part.unlink()
print(f'Full 16 MiB backup verified: {output}', flush=True)
