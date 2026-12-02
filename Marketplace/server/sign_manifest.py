#!/usr/bin/env python3
"""Signature et packaging d'un plugin ScenoSuite (manifeste v1, Ed25519).

Le payload signé est du texte UTF-8, sans newline final :

    ScenoMarketManifest/1
    id=...
    name=...
    version=...
    minSdk=...
    author=...
    entry=...
    permissions=p1,p2
    hash=sha256:...

Il est identique à FScenoPluginManifest::BuildSigningPayload côté C++.
L'archive est un ZIP non compressé (contrainte du lecteur Unreal) et déterministe :
mêmes entrées, mêmes horodatages => même SHA-256.
"""

from __future__ import annotations

import argparse
import base64
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

KNOWN_PERMISSIONS = {
    "network.udp",
    "network.tcp",
    "filesystem.project",
    "filesystem.user",
    "process.spawn",
    "ui.panel",
    "render.shader",
    "protocol.raw",
}

SEMVER = re.compile(r"^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$")
PLUGIN_ID = re.compile(r"^[a-z0-9][a-z0-9._-]*\.[a-z0-9][a-z0-9._-]*$")
FIXED_DATE = (2020, 1, 1, 0, 0, 0)
EXCLUDED_PARTS = {"Intermediate", "Saved", "DerivedDataCache", ".git", ".svn", "__pycache__"}
EXCLUDED_SUFFIXES = {".pdb", ".lib", ".exp", ".obj", ".pyc"}


class PackagingError(RuntimeError):
    pass


def signing_payload(manifest: dict) -> bytes:
    """Payload texte exact, UTF-8, sans newline final."""
    lines = [
        "ScenoMarketManifest/1",
        f"id={manifest['id']}",
        f"name={manifest['name']}",
        f"version={manifest['version']}",
        f"minSdk={manifest['minSdk']}",
        f"author={manifest['author']}",
        f"entry={manifest['entry']}",
        f"permissions={','.join(manifest['permissions'])}",
        f"hash={manifest['hash']}",
    ]
    return "\n".join(lines).encode("utf-8")


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def _openssl(args: list[str], stdin: bytes | None = None) -> bytes:
    executable = shutil.which("openssl")
    if executable is None:
        raise PackagingError("openssl introuvable dans PATH")
    result = subprocess.run(
        [executable, *args],
        input=stdin,
        capture_output=True,
        check=False,
    )
    if result.returncode != 0:
        message = result.stderr.decode("utf-8", errors="replace").strip()
        raise PackagingError(f"openssl {' '.join(args)} a échoué : {message}")
    return result.stdout


def public_key_raw(private_key: Path) -> tuple[bytes, bytes]:
    """Retourne (clé brute 32 octets, SPKI DER) et vérifie que la clé est Ed25519."""
    der = _openssl(["pkey", "-in", str(private_key), "-pubout", "-outform", "DER"])
    prefix = bytes.fromhex("302a300506032b6570032100")
    if len(der) != 44 or not der.startswith(prefix):
        raise PackagingError("la clé privée n'est pas une clé Ed25519 (SPKI 44 octets attendu)")
    return der[len(prefix):], der


def sign_payload(private_key: Path, payload: bytes) -> bytes:
    with tempfile.TemporaryDirectory(prefix="sceno-sign-") as directory:
        message_path = Path(directory) / "payload.bin"
        signature_path = Path(directory) / "signature.bin"
        message_path.write_bytes(payload)
        _openssl([
            "pkeyutl", "-sign", "-inkey", str(private_key), "-rawin",
            "-in", str(message_path), "-out", str(signature_path),
        ])
        signature = signature_path.read_bytes()
    if len(signature) != 64:
        raise PackagingError(f"signature Ed25519 de {len(signature)} octets (64 attendus)")
    return signature


def verify_payload(public_key_pem: Path, payload: bytes, signature: bytes) -> bool:
    with tempfile.TemporaryDirectory(prefix="sceno-verify-") as directory:
        message_path = Path(directory) / "payload.bin"
        signature_path = Path(directory) / "signature.bin"
        message_path.write_bytes(payload)
        signature_path.write_bytes(signature)
        result = subprocess.run(
            [
                shutil.which("openssl") or "openssl",
                "pkeyutl", "-verify", "-pubin", "-inkey", str(public_key_pem), "-rawin",
                "-in", str(message_path), "-sigfile", str(signature_path),
            ],
            capture_output=True,
            check=False,
        )
    return result.returncode == 0


def collect_plugin_files(plugin_dir: Path) -> list[Path]:
    plugin_dir = plugin_dir.resolve()
    if not plugin_dir.is_dir():
        raise PackagingError(f"répertoire de plugin introuvable : {plugin_dir}")

    files: list[Path] = []
    for root, directories, names in os.walk(plugin_dir):
        directories[:] = sorted(
            name for name in directories
            if name not in EXCLUDED_PARTS and not name.startswith(".tmp-")
        )
        for name in sorted(names):
            path = Path(root) / name
            relative = path.relative_to(plugin_dir)
            if any(part in EXCLUDED_PARTS for part in relative.parts):
                continue
            if path.suffix.lower() in EXCLUDED_SUFFIXES:
                continue
            if name.startswith(".") and name not in {".gitignore"}:
                continue
            files.append(path)
    if not files:
        raise PackagingError("aucun fichier à empaqueter")
    return files


def build_archive(plugin_dir: Path, archive_path: Path) -> Path:
    """ZIP_STORED déterministe, entrées triées, horodatage fixe."""
    plugin_dir = plugin_dir.resolve()
    archive_path.parent.mkdir(parents=True, exist_ok=True)
    if archive_path.exists():
        archive_path.unlink()

    with zipfile.ZipFile(archive_path, "w", compression=zipfile.ZIP_STORED) as archive:
        for path in collect_plugin_files(plugin_dir):
            relative = path.relative_to(plugin_dir).as_posix()
            info = zipfile.ZipInfo(relative, date_time=FIXED_DATE)
            info.compress_type = zipfile.ZIP_STORED
            info.external_attr = 0o644 << 16
            archive.writestr(info, path.read_bytes())
    return archive_path


def find_entry(plugin_dir: Path, entry: str | None) -> str:
    if entry:
        # Le client exige le .uplugin a la racine de l'archive : refuser tout sous-chemin.
        if "/" in entry or "\\" in entry or not entry.endswith(".uplugin"):
            raise PackagingError("entry doit etre un nom de .uplugin a la racine, sans chemin")
        candidate = plugin_dir / entry
        if not candidate.is_file():
            raise PackagingError(f"entrée '{entry}' introuvable dans {plugin_dir}")
        return Path(entry).as_posix()

    descriptors = sorted(plugin_dir.glob("*.uplugin"))
    if len(descriptors) != 1:
        raise PackagingError(
            f"un seul .uplugin à la racine est attendu, trouvé : {[p.name for p in descriptors]}"
        )
    return descriptors[0].name


def make_package(
    *,
    plugin_dir: Path,
    private_key: Path,
    plugin_id: str,
    name: str,
    version: str,
    min_sdk: str,
    author: str,
    permissions: list[str],
    description: str = "",
    entry: str | None = None,
    output_dir: Path | None = None,
) -> dict:
    """Construit l'archive, le manifeste signé et la clé publique, puis vérifie la signature."""
    if not PLUGIN_ID.match(plugin_id):
        raise PackagingError(f"identifiant invalide : {plugin_id} (inverse-DNS minuscule attendu)")
    if not SEMVER.match(version):
        raise PackagingError(f"version invalide : {version}")
    if not SEMVER.match(min_sdk):
        raise PackagingError(f"minSdk invalide : {min_sdk}")
    normalized_permissions = list(dict.fromkeys(permissions))
    if not normalized_permissions:
        raise PackagingError("au moins une permission est requise")
    unknown = set(normalized_permissions) - KNOWN_PERMISSIONS
    if unknown:
        raise PackagingError(f"permissions inconnues : {sorted(unknown)}")

    entry_name = find_entry(plugin_dir, entry)
    output_dir = (output_dir or (plugin_dir.parent / "dist")).resolve()
    output_dir.mkdir(parents=True, exist_ok=True)
    stem = f"{plugin_id}-{version}"
    archive_path = output_dir / f"{stem}.zip"
    manifest_path = output_dir / f"{stem}.manifest.json"

    build_archive(plugin_dir, archive_path)
    archive_hash = sha256_file(archive_path)

    manifest = {
        "id": plugin_id,
        "name": name,
        "version": version,
        "minSdk": min_sdk,
        "author": author,
        "entry": entry_name,
        "permissions": normalized_permissions,
        "signature": "",
        "hash": f"sha256:{archive_hash}",
    }
    if description:
        manifest["description"] = description

    signature = sign_payload(private_key, signing_payload(manifest))
    manifest["signature"] = "ed25519:" + base64.b64encode(signature).decode("ascii")

    raw_public, der_public = public_key_raw(private_key)
    public_pem = output_dir / f"{stem}.public.pem"
    public_b64 = output_dir / f"{stem}.public.b64"
    public_pem.write_bytes(
        _openssl(["pkey", "-in", str(private_key), "-pubout"])
    )
    public_b64.write_text(base64.b64encode(raw_public).decode("ascii") + "\n", encoding="ascii")

    del der_public
    if not verify_payload(public_pem, signing_payload(manifest), signature):
        raise PackagingError("la signature produite ne se vérifie pas avec la clé publique")

    manifest_path.write_text(
        json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8"
    )
    manifest["_paths"] = {
        "archive": str(archive_path),
        "manifest": str(manifest_path),
        "public_key_pem": str(public_pem),
        "public_key_b64": str(public_b64),
    }
    return manifest


def parse_permissions(value: str) -> list[str]:
    permissions = [item.strip() for item in value.split(",") if item.strip()]
    if not permissions:
        raise argparse.ArgumentTypeError("liste de permissions vide")
    return permissions


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Signe et empaquette un plugin ScenoSuite pour le Marketplace."
    )
    parser.add_argument("--plugin-dir", required=True, type=Path, help="répertoire du plugin")
    parser.add_argument("--private-key", required=True, type=Path, help="clé privée Ed25519 PEM")
    parser.add_argument("--id", required=True, dest="plugin_id", help="identifiant inverse-DNS")
    parser.add_argument("--name", required=True, help="nom affiché")
    parser.add_argument("--version", required=True, help="MAJOR.MINOR.PATCH")
    parser.add_argument("--min-sdk", default="1.0.0", help="version minimale du SDK")
    parser.add_argument("--author", required=True)
    parser.add_argument(
        "--permissions", required=True, type=parse_permissions,
        help="liste séparée par des virgules, ex. filesystem.project,network.udp",
    )
    parser.add_argument("--description", default="")
    parser.add_argument("--entry", default=None, help="descripteur .uplugin à la racine")
    parser.add_argument("--out", type=Path, default=None, help="répertoire de sortie")
    args = parser.parse_args(argv)

    try:
        manifest = make_package(
            plugin_dir=args.plugin_dir,
            private_key=args.private_key,
            plugin_id=args.plugin_id,
            name=args.name,
            version=args.version,
            min_sdk=args.min_sdk,
            author=args.author,
            permissions=args.permissions,
            description=args.description,
            entry=args.entry,
            output_dir=args.out,
        )
    except PackagingError as error:
        print(f"ERREUR : {error}", file=sys.stderr)
        return 1

    paths = manifest.pop("_paths")
    print(json.dumps({"manifest": manifest, **paths}, indent=2, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
