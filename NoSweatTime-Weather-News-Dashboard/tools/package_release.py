"""Package the exact build's flash map and verified hashes; never guess offsets."""
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
import zipfile

root = Path(__file__).resolve().parents[1]
build = root / 'build'
version=json.loads((build/'project_description.json').read_text())['project_version']
out = root / 'release' / version
out.mkdir(parents=True,exist_ok=True)
flash = json.loads((build / 'flasher_args.json').read_text())
cmd = [sys.executable, '-m', 'esptool', '--chip', 'esp32p4', 'merge_bin',
       '-o', str(out / f'nosweat_dashboard-{version}-merged.bin')]
settings = flash['flash_settings']
for key in ('flash_mode', 'flash_freq', 'flash_size'):
    cmd += ['--' + key, settings[key]]
for offset, filename in flash['flash_files'].items():
    src = build / filename
    if not src.is_file():
        raise FileNotFoundError(src)
    cmd += [offset, str(src)]
    dest = out / filename
    dest.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(src, dest)
subprocess.run(cmd, check=True, cwd=build)
for name in ('flasher_args.json', 'flash_args', 'nosweat_dashboard.elf'):
    shutil.copy2(build / name, out / name)
shutil.copy2(root / 'dependencies.lock', out / 'dependencies.lock')
shutil.copy2(root / 'sdkconfig', out / 'sdkconfig')
shutil.copy2(root / 'docs' / 'test-report.md', out / 'test-report.md')
with zipfile.ZipFile(out / 'source.zip', 'w', zipfile.ZIP_DEFLATED) as archive:
    for name in ('CMakeLists.txt', 'sdkconfig.defaults', 'partitions.csv',
                 'dependencies.lock', 'README.md', 'instructions.md.md', '.gitignore', '.clang-format',
                 'main', 'components', 'docs', 'tools', 'tests'):
        path = root / name
        for source in ([path] if path.is_file() else sorted(path.rglob('*'))):
            if source.is_file() and source.suffix != '.ppm' and '__pycache__' not in source.parts:
                archive.write(source, source.relative_to(root))
files = sorted(p for p in out.rglob('*') if p.is_file() and p.name != 'SHA256SUMS')
(out / 'SHA256SUMS').write_text(''.join(
    f'{hashlib.sha256(p.read_bytes()).hexdigest()}  {p.relative_to(out).as_posix()}\n'
    for p in files))
print(f'Packaged {len(files)} files in {out}')
