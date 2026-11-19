"""Scan the Firmware folder and write Firmware/firmware.json for the web flasher.

Each subfolder of Firmware/ is one build. Offsets come from the folder's
flasher_args.json (copied from an ESP-IDF build directory) when present,
otherwise from the file names:

  *bootloader*.bin      -> 0x2000   (ESP32-P4)
  *partition*.bin       -> 0x8000
  *merged* / *factory*  -> 0x0
  any other .bin        -> 0x10000  (application)

An optional info.json in the build folder sets name, version, date, chip and notes.

Usage:  python make-catalog.py
        python make-catalog.py --add-build D:\\Tab5\\NoSweatTime-Weather-News-Dashboard\\build --name "My build"
"""
import argparse
import datetime
import hashlib
import json
import shutil
from pathlib import Path

ROOT = Path(__file__).resolve().parent
FIRMWARE = ROOT / "Firmware"
DEFAULT = {"bootloader": 0x2000, "partitions": 0x8000, "merged": 0x0, "app": 0x10000}


def role_of(name: str) -> str:
    n = name.lower()
    if "merged" in n or "factory" in n:
        return "merged"
    if "bootloader" in n:
        return "bootloader"
    if "partition" in n:
        return "partitions"
    return "app"


def offsets_from_flasher_args(folder: Path) -> dict:
    args = folder / "flasher_args.json"
    if not args.exists():
        return {}
    data = json.loads(args.read_text(encoding="utf-8-sig"))
    # Keys are hex offsets, values are paths relative to the build dir; match by file name.
    return {Path(path).name: int(offset, 16) for offset, path in data.get("flash_files", {}).items()}


def scan_build(folder: Path):
    bins = sorted(folder.glob("*.bin"))
    if not bins:
        return None
    from_args = offsets_from_flasher_args(folder)
    parts = []
    for path in bins:
        role = role_of(path.name)
        data = path.read_bytes()
        parts.append({
            "role": role,
            "file": path.name,
            "offset": from_args.get(path.name, DEFAULT[role]),
            "size": len(data),
            "sha256": hashlib.sha256(data).hexdigest(),
        })
    parts.sort(key=lambda p: p["offset"])
    info = {}
    if (folder / "info.json").exists():
        info = json.loads((folder / "info.json").read_text(encoding="utf-8-sig"))
    newest = max(p.stat().st_mtime for p in bins)
    return {
        "folder": folder.name,
        "name": info.get("name", folder.name),
        "version": info.get("version", ""),
        "date": info.get("date", datetime.date.fromtimestamp(newest).isoformat()),
        "chip": info.get("chip", "ESP32-P4"),
        "notes": info.get("notes", ""),
        "parts": parts,
        "_mtime": newest,
    }


def add_build(build_dir: Path, name: str, notes: str) -> None:
    """Copy bootloader, partition table and app from an ESP-IDF build directory."""
    args = json.loads((build_dir / "flasher_args.json").read_text(encoding="utf-8-sig"))
    project = json.loads((build_dir / "project_description.json").read_text(encoding="utf-8-sig"))
    version = project.get("project_version", "")
    stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M")
    target = FIRMWARE / f"{project.get('project_name', 'firmware')}-{version}-{stamp}"
    target.mkdir(parents=True, exist_ok=False)
    for path in args["flash_files"].values():
        shutil.copy2(build_dir / path, target / Path(path).name)
    shutil.copy2(build_dir / "flasher_args.json", target / "flasher_args.json")
    (target / "info.json").write_text(json.dumps({
        "name": name or f"{project.get('project_name', 'Firmware')} {version}",
        "version": version,
        "date": datetime.date.today().isoformat(),
        "chip": args.get("extra_esptool_args", {}).get("chip", "esp32p4").upper().replace("ESP32P4", "ESP32-P4"),
        "notes": notes,
    }, indent=2), encoding="utf-8")
    print(f"Added {target.relative_to(ROOT)}")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--add-build", type=Path, help="ESP-IDF build directory to copy into Firmware/")
    parser.add_argument("--name", default="", help="display name for --add-build")
    parser.add_argument("--notes", default="", help="notes for --add-build")
    args = parser.parse_args()
    FIRMWARE.mkdir(exist_ok=True)
    if args.add_build:
        add_build(args.add_build, args.name, args.notes)
    builds = [b for b in (scan_build(f) for f in sorted(FIRMWARE.iterdir()) if f.is_dir()) if b]
    builds.sort(key=lambda b: b.pop("_mtime"), reverse=True)  # newest first
    (FIRMWARE / "firmware.json").write_text(json.dumps({
        "generated": datetime.datetime.now().isoformat(timespec="seconds"),
        "builds": builds,
    }, indent=2), encoding="utf-8")
    print(f"Firmware list: {len(builds)} build(s)")
    for b in builds:
        print(f"  {b['name']}: " + ", ".join(f"{p['file']} @ {p['offset']:#x}" for p in b["parts"]))


if __name__ == "__main__":
    main()
