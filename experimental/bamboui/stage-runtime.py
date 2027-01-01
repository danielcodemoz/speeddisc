#!/usr/bin/env python3
"""Stage known RC2 runtime files, or verify a prepared payload. No downloads."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil

def digest(path):
    if not path.is_file() or path.is_symlink():
        raise ValueError(f"not an ordinary file: {path}")
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()

def require_exact(path, record):
    if digest(path) != record["sha256"] or path.stat().st_size != record["bytes"]:
        raise ValueError(f"digest or size mismatch: {path.name}")

def run(args, manifest):
    payload = args.payload.resolve(strict=True)
    records = {record["name"]: record for record in manifest["payload"]}
    staged = [record for record in records.values() if record["stage"] != "build"]
    if args.runtime_dir:
        source = args.runtime_dir.resolve(strict=True)
        if source == payload:
            raise ValueError("runtime source and payload must be separate")
        # Preflight every input and every existing destination before any copy.
        for record in staged:
            require_exact(source / record["name"], record)
            target = payload / record["name"]
            if target.exists() or target.is_symlink():
                require_exact(target, record)
        for record in staged:
            target = payload / record["name"]
            if not target.exists():
                # Exclusive create: never overwrite an existing file.
                with (source / record["name"]).open("rb") as inp, target.open("xb") as out:
                    shutil.copyfileobj(inp, out)
    # SDK DLL and runtime/notice files are pinned for this producer snapshot.
    # Freshly rebuilt EXEs, artwork and README may differ: emit their actual hashes.
    results = []
    for record in records.values():
        path = payload / record["name"]
        if args.exact_rc2 or record["stage"] != "build" or record["name"] in ("bamboo.dll", "BamboUI-LICENSE.txt"):
            require_exact(path, record)
        actual = digest(path)
        if not path.stat().st_size:
            raise ValueError(f"empty payload file: {path.name}")
        results.append({"name": path.name, "bytes": path.stat().st_size, "sha256": actual})
    if getattr(args, "enhanced", False) and "SpeedDisc-Focus-Update.exe" not in records:
        if args.exact_rc2:
            raise ValueError("enhanced payload is a new candidate, not exact RC2 snapshot")
        updater = payload / "SpeedDisc-Focus-Update.exe"
        if not updater.stat().st_size:
            raise ValueError("empty update helper")
        results.append({"name": updater.name, "bytes": updater.stat().st_size, "sha256": digest(updater)})
    if args.setup:
        setup = args.setup.resolve(strict=True)
        if args.exact_rc2:
            require_exact(setup, manifest["candidate"])
        results.append({"name": setup.name, "bytes": setup.stat().st_size, "sha256": digest(setup)})
    # Output only; keep any new inventory alongside the candidate if desired.
    return results

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--payload", type=Path, required=True)
    parser.add_argument("--runtime-dir", type=Path, help="separate verified folder containing all eleven runtime/notice files")
    parser.add_argument("--exact", "--exact-rc2", dest="exact_rc2", action="store_true", help="require every byte digest from the chosen producer manifest")
    parser.add_argument("--manifest", type=Path, default=Path(__file__).with_name("payload-rc2.json"), help="chosen producer payload manifest")
    parser.add_argument("--enhanced", action="store_true", help="require the new Focus updater helper")
    parser.add_argument("--setup", type=Path, help="optional setup file to hash (exact digest required with --exact-rc2)")
    args = parser.parse_args()
    manifest = json.loads(args.manifest.read_text(encoding="utf-8"))
    try:
        print(json.dumps(run(args, manifest), indent=2))
    except (OSError, ValueError) as exc:
        parser.exit(1, f"preflight failed: {exc}\n")

if __name__ == "__main__":
    main()
