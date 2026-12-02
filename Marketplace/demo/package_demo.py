#!/usr/bin/env python3
"""Empaquette et signe ScenoMarketDemo pour le test d'installation a chaud.

La cle privee vit dans Saved/ScenoMarketDemo/keys (jamais livree dans le paquet).
Sortie : Saved/ScenoMarketDemo/dist + last_package.json.
"""

from __future__ import annotations

import json
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DEMO = ROOT / "Marketplace/demo/ScenoMarketDemo"
WORK = ROOT / "Saved/ScenoMarketDemo"
KEYS = WORK / "keys"
DIST = WORK / "dist"
PRIVATE = KEYS / "demo_private.pem"
PUBLIC = WORK / "demo_public.b64"


def main() -> int:
    dll = DEMO / "Binaries/Win64/UnrealEditor-ScenoMarketDemo.dll"
    if not dll.is_file():
        raise SystemExit(f"binaire absent : {dll} (compiler le plugin demo d'abord)")

    KEYS.mkdir(parents=True, exist_ok=True)
    if not PRIVATE.is_file():
        subprocess.run(
            ["openssl", "genpkey", "-algorithm", "ED25519", "-out", str(PRIVATE)],
            check=True,
        )
        print(f"cle generee : {PRIVATE}")

    import sys
    sys.path.insert(0, str(ROOT / "Marketplace/server"))
    from sign_manifest import make_package

    result = make_package(
        plugin_dir=DEMO,
        private_key=PRIVATE,
        plugin_id="com.sceno.demo",
        name="Sceno Market Demo",
        version="1.0.0",
        min_sdk="1.0.0",
        author="ScenoSuite",
        permissions=["filesystem.project"],
        description="Plugin de demonstration installe depuis le Marketplace signe.",
        output_dir=DIST,
    )
    paths = result.pop("_paths")
    public_b64 = Path(paths["public_key_b64"]).read_text(encoding="ascii").strip()
    PUBLIC.write_text(public_b64 + "\n", encoding="ascii")
    record = {
        "archive": paths["archive"],
        "manifest": paths["manifest"],
        "public_key": str(PUBLIC),
        "public_key_pem": paths["public_key_pem"],
        "id": result["id"],
        "version": result["version"],
        "hash": result["hash"],
    }
    (WORK / "last_package.json").write_text(json.dumps(record, indent=2), encoding="utf-8")
    print(json.dumps(record, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
