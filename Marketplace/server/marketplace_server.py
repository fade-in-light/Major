#!/usr/bin/env python3
"""Portail Marketplace ScenoSuite — serveur HTTP stdlib.

Fonctions : authentification développeur/relecteur, upload signé, vérification
(signature Ed25519, SHA-256, compatibilité SDK, permissions, structure ZIP),
revue manuelle, publication, catalogue JSON, téléchargement, révocation.

Sécurité : les archives sont vérifiées avant stockage ; la signature est contrôlée
avec OpenSSL. Le « scan antivirus » est un scan structurel (chemins, liens, types de
fichiers) : ce n'est pas un moteur antivirus et il ne détecte pas de code malveillant
dans un binaire. La revue manuelle reste obligatoire avant publication.
"""

from __future__ import annotations

import argparse
import base64
import hashlib
import hmac
import html
import json
import os
import re
import secrets
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import urllib.parse
import zipfile
from dataclasses import dataclass, field
from datetime import datetime, timezone
from http import HTTPStatus
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from typing import Any

sys.path.insert(0, str(Path(__file__).resolve().parent))
from sign_manifest import PackagingError, signing_payload, verify_payload  # noqa: E402

KNOWN_PERMISSIONS = {
    "network.udp", "network.tcp", "filesystem.project", "filesystem.user",
    "process.spawn", "ui.panel", "render.shader", "protocol.raw",
}
SEMVER = re.compile(r"^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$")
PLUGIN_ID = re.compile(r"^[a-z0-9][a-z0-9._-]*\.[a-z0-9][a-z0-9._-]*$")
HASH_PATTERN = re.compile(r"^sha256:([0-9a-f]{64})$")
SIGNATURE_PATTERN = re.compile(r"^ed25519:([A-Za-z0-9+/]{86}==)$")
ENTRY_PATTERN = re.compile(r"^[A-Za-z0-9._-]+\.uplugin$")

MAX_ARCHIVE_BYTES = 64 * 1024 * 1024
MAX_UNCOMPRESSED_BYTES = 256 * 1024 * 1024
MAX_FILES = 512
MAX_SINGLE_FILE = 64 * 1024 * 1024

EXECUTABLE_SUFFIXES = {
    ".exe", ".dll", ".bat", ".cmd", ".ps1", ".scr", ".com", ".msi", ".vbs", ".js",
}
SUSPICIOUS_NAMES = {"autorun.inf", "setup.exe", "install.exe", "install.bat"}
COOKIE_NAME = "sceno_session"
SESSION_TTL = 8 * 3600


class VerificationError(RuntimeError):
    def __init__(self, code: str, message: str):
        super().__init__(message)
        self.code = code
        self.message = message


@dataclass
class Config:
    root: Path
    data_dir: Path
    public_key: Path
    sdk_version: str = "1.0.0"
    secret: bytes = b""
    dev_user: str = "dev"
    dev_password: str = ""
    admin_user: str = "reviewer"
    admin_password: str = ""
    host: str = "127.0.0.1"
    port: int = 8080
    max_upload: int = MAX_ARCHIVE_BYTES + 1024 * 1024

    @property
    def plugins_dir(self) -> Path:
        return self.data_dir / "plugins"

    @property
    def revocations_path(self) -> Path:
        return self.data_dir / "revocations.json"


@dataclass
class Verification:
    manifest: dict[str, Any]
    warnings: list[dict[str, str]] = field(default_factory=list)
    archive_hash: str = ""


def utc_now() -> str:
    return datetime.now(timezone.utc).replace(microsecond=0).isoformat()


def atomic_write(path: Path, data: bytes) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    fd, temporary = tempfile.mkstemp(prefix=".tmp-", dir=str(path.parent))
    try:
        with os.fdopen(fd, "wb") as handle:
            handle.write(data)
        os.replace(temporary, path)
    except BaseException:
        try:
            os.unlink(temporary)
        except OSError:
            pass
        raise


def atomic_write_json(path: Path, value: Any) -> None:
    atomic_write(path, (json.dumps(value, indent=2, ensure_ascii=False) + "\n").encode("utf-8"))


def version_key(value: str) -> tuple[int, int, int]:
    return tuple(int(part) for part in value.split("."))  # type: ignore[return-value]


def sdk_accepts(min_sdk: str, sdk_version: str) -> bool:
    minimum = version_key(min_sdk)
    sdk = version_key(sdk_version)
    return minimum[0] == sdk[0] and sdk >= minimum


def parse_manifest_shape(manifest: Any) -> dict[str, Any]:
    if not isinstance(manifest, dict):
        raise VerificationError("manifest.invalid", "le manifeste doit être un objet JSON")

    required = ["id", "name", "version", "minSdk", "author", "entry", "permissions", "signature", "hash"]
    missing = [name for name in required if name not in manifest]
    if missing:
        raise VerificationError("manifest.invalid", f"champs manquants : {', '.join(missing)}")

    for name in ["id", "name", "version", "minSdk", "author", "entry", "signature", "hash"]:
        if not isinstance(manifest[name], str):
            raise VerificationError("manifest.invalid", f"le champ '{name}' doit être une chaîne")

    if not PLUGIN_ID.match(manifest["id"]):
        raise VerificationError("manifest.invalid", "id invalide (inverse-DNS minuscule attendu)")
    if not 1 <= len(manifest["name"]) <= 120:
        raise VerificationError("manifest.invalid", "nom vide ou supérieur à 120 caractères")
    if not manifest["author"].strip() or len(manifest["author"]) > 120:
        raise VerificationError("manifest.invalid", "auteur vide ou supérieur à 120 caractères")
    if not SEMVER.match(manifest["version"]):
        raise VerificationError("manifest.invalid", f"version invalide : {manifest['version']}")
    if not SEMVER.match(manifest["minSdk"]):
        raise VerificationError("manifest.invalid", f"minSdk invalide : {manifest['minSdk']}")
    if not ENTRY_PATTERN.match(manifest["entry"]):
        raise VerificationError(
            "manifest.invalid",
            "entry doit être un nom de .uplugin à la racine de l'archive, sans chemin",
        )

    permissions = manifest["permissions"]
    if not isinstance(permissions, list) or not permissions:
        raise VerificationError("manifest.permissions", "permissions doit être une liste non vide")
    if any(not isinstance(item, str) for item in permissions):
        raise VerificationError("manifest.permissions", "les permissions doivent être des chaînes")
    if len(set(permissions)) != len(permissions):
        raise VerificationError("manifest.permissions", "permission dupliquée")
    unknown = sorted(set(permissions) - KNOWN_PERMISSIONS)
    if unknown:
        raise VerificationError("manifest.permissions", f"permissions inconnues : {', '.join(unknown)}")

    if not SIGNATURE_PATTERN.match(manifest["signature"]):
        raise VerificationError("manifest.signature", "signature ed25519 base64 de 64 octets attendue")
    if not HASH_PATTERN.match(manifest["hash"]):
        raise VerificationError("manifest.hash", "hash sha256: + 64 hexadécimaux minuscules attendu")

    if "description" in manifest:
        if not isinstance(manifest["description"], str) or len(manifest["description"]) > 2000:
            raise VerificationError("manifest.invalid", "description invalide (2000 caractères max)")
    return manifest


def safe_archive_names(archive_path: Path) -> tuple[list[zipfile.ZipInfo], list[dict[str, str]]]:
    warnings: list[dict[str, str]] = []
    try:
        archive = zipfile.ZipFile(archive_path, "r")
    except (zipfile.BadZipFile, OSError) as error:
        raise VerificationError("archive.invalid", f"archive ZIP illisible : {error}") from error

    with archive:
        infos = archive.infolist()
        if not infos:
            raise VerificationError("archive.invalid", "archive vide")
        if len(infos) > MAX_FILES:
            raise VerificationError("archive.too_large", f"plus de {MAX_FILES} entrées")

        total = 0
        for info in infos:
            name = info.filename
            if "\\" in name:
                raise VerificationError("archive.path", f"antislash interdit : {name}")
            if name.startswith("/") or re.match(r"^[A-Za-z]:", name):
                raise VerificationError("archive.path", f"chemin absolu interdit : {name}")
            parts = [part for part in name.split("/") if part not in ("", ".")]
            if ".." in parts:
                raise VerificationError("archive.path", f"chemin parent interdit : {name}")
            if not parts:
                continue

            mode = (info.external_attr >> 16) & 0o170000
            if mode == 0o120000:
                raise VerificationError("archive.symlink", f"lien symbolique interdit : {name}")
            if info.compress_type != zipfile.ZIP_STORED:
                raise VerificationError(
                    "archive.compression",
                    f"'{name}' est compressé : ZIP non compressé (ZIP_STORED) requis",
                )
            if info.is_dir():
                continue

            total += info.file_size
            if info.file_size > MAX_SINGLE_FILE:
                raise VerificationError("archive.too_large", f"fichier trop volumineux : {name}")
            if total > MAX_UNCOMPRESSED_BYTES:
                raise VerificationError("archive.too_large", "taille décompressée supérieure à la limite")

            suffix = Path(name).suffix.lower()
            if suffix in EXECUTABLE_SUFFIXES:
                warnings.append({
                    "severity": "review",
                    "code": "binary",
                    "message": f"binaire ou script à auditer : {name}",
                })
            if Path(name).name.lower() in SUSPICIOUS_NAMES:
                warnings.append({
                    "severity": "review",
                    "code": "installer",
                    "message": f"nom d'installeur à auditer : {name}",
                })
        return infos, warnings


def inspect_archive(archive_path: Path, entry: str) -> list[dict[str, str]]:
    infos, warnings = safe_archive_names(archive_path)
    names = {info.filename for info in infos}
    if entry not in names:
        raise VerificationError("archive.entry", f"descripteur '{entry}' absent de l'archive")
    if len({info.filename.lower() for info in infos}) != len(infos):
        warnings.append({
            "severity": "review",
            "code": "case_collision",
            "message": "noms de fichiers en collision de casse (Windows)",
        })
    return warnings


def load_revocations(config: Config) -> list[dict[str, Any]]:
    if not config.revocations_path.exists():
        return []
    try:
        value = json.loads(config.revocations_path.read_text(encoding="utf-8"))
        return value if isinstance(value, list) else []
    except (json.JSONDecodeError, OSError):
        return []


def is_revoked(config: Config, archive_hash: str) -> dict[str, Any] | None:
    normalized = archive_hash.removeprefix("sha256:").lower()
    for item in load_revocations(config):
        if str(item.get("hash", "")).removeprefix("sha256:").lower() == normalized:
            return item
    return None


def verify_package(manifest_value: Any, archive_path: Path, config: Config) -> Verification:
    manifest = parse_manifest_shape(manifest_value)

    if not config.public_key.is_file():
        raise VerificationError("server.key", f"clé publique absente : {config.public_key}")

    try:
        signature = base64.b64decode(manifest["signature"].split(":", 1)[1], validate=True)
    except (ValueError, KeyError) as error:
        raise VerificationError("manifest.signature", "signature base64 invalide") from error
    if len(signature) != 64:
        raise VerificationError("manifest.signature", "signature de 64 octets attendue")

    try:
        valid = verify_payload(config.public_key, signing_payload(manifest), signature)
    except PackagingError as error:
        raise VerificationError("manifest.signature", str(error)) from error
    if not valid:
        raise VerificationError("manifest.signature", "signature Ed25519 invalide")

    actual_hash = hashlib.sha256(archive_path.read_bytes()).hexdigest()
    declared_hash = HASH_PATTERN.match(manifest["hash"]).group(1)  # type: ignore[union-attr]
    if actual_hash != declared_hash:
        raise VerificationError(
            "archive.hash",
            f"hash différent : archive {actual_hash}, manifeste {declared_hash}",
        )

    if not sdk_accepts(manifest["minSdk"], config.sdk_version):
        raise VerificationError(
            "sdk.incompatible",
            f"SDK {manifest['minSdk']} requis, portail en {config.sdk_version} "
            "(même majeure exigée)",
        )

    revoked = is_revoked(config, manifest["hash"])
    if revoked is not None:
        raise VerificationError(
            "version.revoked",
            f"version révoquée : {revoked.get('reason', 'sans motif')}",
        )

    warnings = inspect_archive(archive_path, manifest["entry"])
    return Verification(manifest=manifest, warnings=warnings, archive_hash=actual_hash)


def version_dir(config: Config, plugin_id: str, version: str) -> Path:
    if not PLUGIN_ID.match(plugin_id) or not SEMVER.match(version):
        raise VerificationError("request.invalid", "identifiant ou version invalide")
    return config.plugins_dir / plugin_id / version


def read_json(path: Path) -> dict[str, Any] | None:
    try:
        value = json.loads(path.read_text(encoding="utf-8"))
        return value if isinstance(value, dict) else None
    except (OSError, json.JSONDecodeError):
        return None


def load_record(config: Config, plugin_id: str, version: str) -> dict[str, Any] | None:
    directory = version_dir(config, plugin_id, version)
    manifest = read_json(directory / "manifest.json")
    if manifest is None:
        return None
    return {
        "manifest": manifest,
        "review": read_json(directory / "review.json") or {"status": "pending"},
        "publication": read_json(directory / "publication.json"),
        "directory": directory,
    }


def all_records(config: Config) -> list[dict[str, Any]]:
    records: list[dict[str, Any]] = []
    if not config.plugins_dir.exists():
        return records
    for plugin_dir in sorted(config.plugins_dir.iterdir()):
        if not plugin_dir.is_dir() or not PLUGIN_ID.match(plugin_dir.name):
            continue
        for version_directory in sorted(plugin_dir.iterdir()):
            if not version_directory.is_dir() or not SEMVER.match(version_directory.name):
                continue
            record = load_record(config, plugin_dir.name, version_directory.name)
            if record is not None:
                records.append(record)
    return records


def published_records(config: Config) -> list[dict[str, Any]]:
    result = []
    for record in all_records(config):
        if record["review"].get("status") != "approved" or not record["publication"]:
            continue
        if is_revoked(config, record["manifest"].get("hash", "")) is not None:
            continue
        result.append(record)
    return result


def catalog_json(config: Config) -> dict[str, Any]:
    plugins = []
    for record in published_records(config):
        manifest = record["manifest"]
        publication = record["publication"] or {}
        plugins.append({
            "id": manifest["id"],
            "name": manifest["name"],
            "version": manifest["version"],
            "author": manifest["author"],
            "description": manifest.get("description", ""),
            "minSdk": manifest["minSdk"],
            "hash": manifest["hash"],
            "downloadUrl": f"/api/plugins/{manifest['id']}/{manifest['version']}/archive",
            "permissions": manifest["permissions"],
            "publishedAt": publication.get("published_at", ""),
            "notes": publication.get("notes", ""),
        })
    plugins.sort(key=lambda item: (item["id"], tuple(-part for part in version_key(item["version"]))))
    return {"sdkVersion": config.sdk_version, "plugins": plugins}


def revocations_json(config: Config) -> dict[str, Any]:
    return {"revocations": load_revocations(config)}


# --------------------------------------------------------------------------- sessions


def b64url(data: bytes) -> str:
    return base64.urlsafe_b64encode(data).decode("ascii").rstrip("=")


def unb64url(value: str) -> bytes:
    return base64.urlsafe_b64decode(value + "=" * (-len(value) % 4))


def create_session(config: Config, user: str, role: str) -> str:
    payload = {
        "u": user,
        "r": role,
        "csrf": secrets.token_urlsafe(24),
        "exp": int(time.time()) + SESSION_TTL,
    }
    body = b64url(json.dumps(payload, separators=(",", ":")).encode("utf-8"))
    signature = hmac.new(config.secret, body.encode("ascii"), hashlib.sha256).digest()
    return f"{body}.{b64url(signature)}"


def parse_session(config: Config, cookie: str | None) -> dict[str, Any] | None:
    if not cookie or "." not in cookie:
        return None
    body, signature = cookie.rsplit(".", 1)
    expected = hmac.new(config.secret, body.encode("ascii"), hashlib.sha256).digest()
    try:
        if not hmac.compare_digest(unb64url(signature), expected):
            return None
        payload = json.loads(unb64url(body))
    except (ValueError, json.JSONDecodeError):
        return None
    if not isinstance(payload, dict) or int(payload.get("exp", 0)) < time.time():
        return None
    return payload


def check_password(expected: str, provided: str) -> bool:
    return bool(expected) and hmac.compare_digest(expected.encode(), provided.encode())


# --------------------------------------------------------------------------- HTML


def page(title: str, body: str, session: dict[str, Any] | None, message: str = "") -> bytes:
    identity = ""
    if session:
        identity = (
            f"<span class=\"who\">{html.escape(session['u'])} · {html.escape(session['r'])}</span>"
            "<form method=\"post\" action=\"/logout\" class=\"inline\">"
            "<button type=\"submit\" class=\"link\">Déconnexion</button></form>"
        )
    alert = f"<div class=\"alert\">{html.escape(message)}</div>" if message else ""
    navigation = (
        "<nav><a href=\"/\">Catalogue</a>"
        + ("<a href=\"/developer\">Développeur</a>" if session and session["r"] == "developer" else "")
        + ("<a href=\"/review\">Revue</a>" if session and session["r"] == "admin" else "")
        + "</nav>"
    )
    document = f"""<!doctype html>
<html lang="fr"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>{html.escape(title)} · Sceno Marketplace</title>
<style>
:root {{ color-scheme: dark; --bg:#111318; --panel:#1a1e26; --line:#2b3140; --text:#e7e9ee;
  --muted:#98a0b3; --accent:#6cc4ff; --ok:#4fd18b; --warn:#ffc857; --bad:#ff6b6b; }}
* {{ box-sizing: border-box; }}
body {{ margin:0; background:var(--bg); color:var(--text); font:15px/1.5 system-ui, sans-serif; }}
header {{ display:flex; align-items:center; gap:24px; padding:16px 28px; border-bottom:1px solid var(--line); }}
header strong {{ font-size:18px; letter-spacing:.5px; }}
nav {{ display:flex; gap:18px; flex:1; }}
nav a {{ color:var(--muted); text-decoration:none; }}
nav a:hover {{ color:var(--accent); }}
.who {{ color:var(--muted); font-size:13px; }}
main {{ max-width:1100px; margin:0 auto; padding:32px 24px 80px; }}
h1 {{ font-size:28px; margin:0 0 8px; }}
h2 {{ font-size:20px; margin:28px 0 12px; }}
p.lead, .muted {{ color:var(--muted); }}
.grid {{ display:grid; grid-template-columns:repeat(auto-fill,minmax(290px,1fr)); gap:16px; }}
.card {{ background:var(--panel); border:1px solid var(--line); border-radius:10px; padding:18px; }}
.card h3 {{ margin:0 0 4px; font-size:17px; }}
.badge {{ display:inline-block; border:1px solid var(--line); border-radius:999px; padding:2px 9px;
  font-size:12px; color:var(--muted); margin:2px 4px 2px 0; }}
.badge.ok {{ color:var(--ok); border-color:var(--ok); }}
.badge.warn {{ color:var(--warn); border-color:var(--warn); }}
.badge.bad {{ color:var(--bad); border-color:var(--bad); }}
a.button, button {{ background:var(--accent); color:#07131c; border:0; border-radius:7px;
  padding:9px 14px; font-weight:600; text-decoration:none; cursor:pointer; display:inline-block; }}
button.secondary {{ background:transparent; color:var(--text); border:1px solid var(--line); }}
button.link {{ background:none; color:var(--muted); padding:0; font-weight:400; }}
form.inline {{ display:inline; }}
input, textarea, select {{ width:100%; background:#0e1117; color:var(--text);
  border:1px solid var(--line); border-radius:7px; padding:9px 11px; font:inherit; }}
textarea {{ min-height:180px; font-family:ui-monospace, monospace; font-size:12px; }}
label {{ display:block; margin:12px 0 4px; color:var(--muted); font-size:13px; }}
table {{ width:100%; border-collapse:collapse; }}
th, td {{ text-align:left; padding:10px 8px; border-bottom:1px solid var(--line); vertical-align:top; }}
th {{ color:var(--muted); font-size:12px; text-transform:uppercase; letter-spacing:.5px; }}
.alert {{ background:#2a1e1e; border:1px solid var(--bad); color:#ffd7d7; padding:11px 14px;
  border-radius:8px; margin:16px 0; }}
.okbox {{ background:#12251c; border:1px solid var(--ok); color:#c9f5dd; padding:11px 14px;
  border-radius:8px; margin:16px 0; }}
code {{ background:#0e1117; border:1px solid var(--line); padding:1px 5px; border-radius:4px; font-size:12px; }}
.check {{ display:flex; gap:8px; align-items:center; margin:8px 0; color:var(--text); }}
.check input {{ width:auto; }}
footer {{ color:var(--muted); font-size:12px; border-top:1px solid var(--line); padding:18px 28px; }}
</style></head><body>
<header><strong>SCENO · MARKETPLACE</strong>{navigation}{identity}</header>
<main>{alert}{body}</main>
<footer>Manifestes signés Ed25519 · archives SHA-256 · SDK {html.escape('1.0.0')}</footer>
</body></html>"""
    return document.encode("utf-8")


def status_badge(record: dict[str, Any], config: Config) -> str:
    if is_revoked(config, record["manifest"].get("hash", "")):
        return '<span class="badge bad">révoquée</span>'
    if record["publication"]:
        return '<span class="badge ok">publiée</span>'
    status = record["review"].get("status", "pending")
    if status == "approved":
        return '<span class="badge warn">approuvée, non publiée</span>'
    if status == "rejected":
        return '<span class="badge bad">refusée</span>'
    return '<span class="badge warn">en revue</span>'


def catalog_page(config: Config, session: dict[str, Any] | None) -> bytes:
    records = published_records(config)
    by_plugin: dict[str, list[dict[str, Any]]] = {}
    for record in records:
        by_plugin.setdefault(record["manifest"]["id"], []).append(record)

    cards = []
    for plugin_id, versions in sorted(by_plugin.items()):
        latest = max(versions, key=lambda item: version_key(item["manifest"]["version"]))
        manifest = latest["manifest"]
        permissions = "".join(
            f'<span class="badge">{html.escape(permission)}</span>'
            for permission in manifest["permissions"]
        )
        cards.append(f"""<article class="card">
<h3>{html.escape(manifest['name'])}</h3>
<div class="muted">{html.escape(manifest['id'])} · v{html.escape(manifest['version'])} · {html.escape(manifest['author'])}</div>
<p>{html.escape(manifest.get('description', ''))}</p>
<div>{permissions}</div>
<p><a class="button" href="/plugin/{html.escape(plugin_id)}">Voir &amp; installer</a></p>
</article>""")

    body = """<h1>Catalogue des plugins</h1>
<p class="lead">Extensions, shaders, protocoles et bibliothèques GDTF signés pour ScenoSuite.
L'installation côté client vérifie la même signature Ed25519 et le même SHA-256.</p>"""
    if not cards:
        body += """<div class="card"><h3>Aucun plugin publié</h3>
<p class="muted">Le catalogue se remplit après upload signé, revue et publication.</p></div>"""
    else:
        body += '<div class="grid">' + "".join(cards) + "</div>"

    body += """<h2>Installation côté client</h2>
<p>Le client télécharge l'archive non compressée et son manifeste, puis vérifie signature,
hash, compatibilité SDK et permissions avant extraction. Exemple de commande éditeur :</p>
<p><code>Sceno.Market.InstallFromPortal &lt;id&gt; &lt;version&gt; &lt;url-de-base&gt;</code></p>"""
    return page("Catalogue", body, session)


def plugin_page(config: Config, plugin_id: str, session: dict[str, Any] | None) -> bytes:
    if not PLUGIN_ID.match(plugin_id):
        raise VerificationError("request.invalid", "identifiant invalide")
    records = [record for record in published_records(config) if record["manifest"]["id"] == plugin_id]
    if not records:
        raise VerificationError("not_found", "plugin introuvable ou non publié")

    records.sort(key=lambda item: version_key(item["manifest"]["version"]), reverse=True)
    manifest = records[0]["manifest"]
    rows = []
    for record in records:
        entry = record["manifest"]
        rows.append(f"""<tr><td><strong>{html.escape(entry['version'])}</strong></td>
<td>{html.escape(entry.get('description', ''))}</td>
<td>{html.escape(entry['hash'][:23])}…</td>
<td><a href="/api/plugins/{html.escape(plugin_id)}/{html.escape(entry['version'])}/archive">archive</a>
· <a href="/api/plugins/{html.escape(plugin_id)}/{html.escape(entry['version'])}/manifest">manifeste</a></td>
<td>{html.escape((record['publication'] or {}).get('notes', ''))}</td></tr>""")

    permissions = "".join(
        f'<span class="badge">{html.escape(permission)}</span>' for permission in manifest["permissions"]
    )
    body = f"""<p class="muted"><a href="/">← Catalogue</a></p>
<h1>{html.escape(manifest['name'])}</h1>
<p class="lead">{html.escape(manifest['id'])} · {html.escape(manifest['author'])} · SDK ≥ {html.escape(manifest['minSdk'])}</p>
<p>{html.escape(manifest.get('description', ''))}</p>
<h2>Permissions déclarées</h2><div>{permissions}</div>
<h2>Versions publiées</h2>
<table><thead><tr><th>Version</th><th>Notes de version</th><th>SHA-256</th><th>Téléchargement</th><th>Publication</th></tr></thead>
<tbody>{''.join(rows)}</tbody></table>
<h2>Vérification manuelle</h2>
<p>Archive non compressée, hash <code>{html.escape(manifest['hash'])}</code>.
Signature : <code>{html.escape(manifest['signature'][:34])}…</code></p>
<p class="muted">La permission non déclarée est bloquée à l'exécution par la garde du client ;
elle ne peut pas être ajoutée après installation.</p>"""
    return page(manifest["name"], body, session)


def login_page(session: dict[str, Any] | None, message: str = "") -> bytes:
    body = """<h1>Connexion</h1>
<p class="lead">Compte développeur pour publier, compte relecteur pour approuver.</p>
<form method="post" action="/login">
<label for="user">Identifiant</label><input id="user" name="user" autocomplete="username" required>
<label for="password">Mot de passe</label><input id="password" name="password" type="password" autocomplete="current-password" required>
<p><button type="submit">Se connecter</button></p></form>"""
    return page("Connexion", body, session, message)


def developer_page(config: Config, session: dict[str, Any]) -> bytes:
    own = [
        record for record in all_records(config)
        if session["r"] == "admin" or record["manifest"].get("author") == session["u"]
    ]
    own.sort(key=lambda item: (item["manifest"]["id"], version_key(item["manifest"]["version"])), reverse=True)
    rows = []
    for record in own:
        manifest = record["manifest"]
        rows.append(f"""<tr><td>{html.escape(manifest['id'])}</td><td>{html.escape(manifest['version'])}</td>
<td>{status_badge(record, config)}</td><td>{html.escape(record['review'].get('reviewer', '—'))}</td>
<td>{html.escape(record['review'].get('notes', ''))}</td></tr>""")

    body = f"""<h1>Espace développeur</h1>
<p class="lead">Uploadez une archive ZIP non compressée et son manifeste signé Ed25519.
Le portail recalcule le SHA-256, vérifie la signature, les permissions et la compatibilité SDK.</p>
<form method="post" action="/developer/upload" enctype="multipart/form-data">
<input type="hidden" name="csrf" value="{html.escape(session['csrf'])}">
<label for="manifest">Manifeste JSON</label>
<textarea id="manifest" name="manifest" required placeholder='{{"id": "com.studio.pack", ...}}'></textarea>
<label for="archive">Archive ZIP non compressée</label>
<input id="archive" name="archive" type="file" accept=".zip" required>
<p><button type="submit">Vérifier et soumettre</button></p></form>
<h2>Mes soumissions</h2>
<table><thead><tr><th>Plugin</th><th>Version</th><th>État</th><th>Relecteur</th><th>Notes</th></tr></thead>
<tbody>{''.join(rows) or '<tr><td colspan="5" class="muted">Aucune soumission.</td></tr>'}</tbody></table>
<h2>Signer localement</h2>
<p><code>python Marketplace/server/sign_manifest.py --plugin-dir ... --private-key ... --id ... --version ... --author ... --permissions filesystem.project</code></p>"""
    return page("Développeur", body, session)


def review_page(config: Config, session: dict[str, Any]) -> bytes:
    records = all_records(config)
    records.sort(key=lambda item: (item["review"].get("status") != "pending", item["manifest"]["id"]))
    cards = []
    for record in records:
        manifest = record["manifest"]
        review = record["review"]
        directory = record["directory"]
        warnings = review.get("warnings", [])
        warning_html = "".join(
            f'<div class="badge warn">{html.escape(item.get("message", ""))}</div>' for item in warnings
        ) or '<span class="muted">Aucun avertissement structurel.</span>'
        actions = ""
        if review.get("status") == "pending":
            actions = f"""<form method="post" action="/review/{html.escape(manifest['id'])}/{html.escape(manifest['version'])}">
<input type="hidden" name="csrf" value="{html.escape(session['csrf'])}">
<label class="check"><input type="checkbox" name="security" required> Sécurité : permissions justifiées, aucun binaire suspect</label>
<label class="check"><input type="checkbox" name="performance" required> Performance : pas de boucle bloquante, budget respecté</label>
<label class="check"><input type="checkbox" name="quality" required> Qualité : documentation, version, entry valides</label>
<label for="notes-{html.escape(manifest['version'])}">Notes de revue</label>
<textarea id="notes-{html.escape(manifest['version'])}" name="notes" required></textarea>
<p><button name="decision" value="approve" type="submit">Approuver</button>
<button class="secondary" name="decision" value="reject" type="submit">Refuser</button></p></form>"""
        elif review.get("status") == "approved" and not record["publication"]:
            actions = f"""<form method="post" action="/review/{html.escape(manifest['id'])}/{html.escape(manifest['version'])}/publish">
<input type="hidden" name="csrf" value="{html.escape(session['csrf'])}">
<label for="notes-{html.escape(manifest['version'])}">Notes de publication</label>
<textarea id="notes-{html.escape(manifest['version'])}" name="notes" required></textarea>
<p><button type="submit">Publier</button></p></form>"""
        elif record["publication"]:
            actions = f"""<p class="muted">Publiée le {html.escape(record['publication'].get('published_at', ''))}</p>"""

        cards.append(f"""<article class="card" style="margin-bottom:16px">
<h3>{html.escape(manifest['name'])} <span class="muted">v{html.escape(manifest['version'])}</span> {status_badge(record, config)}</h3>
<div class="muted">{html.escape(manifest['id'])} · {html.escape(manifest['author'])} · SDK ≥ {html.escape(manifest['minSdk'])}</div>
<p>Permissions : {''.join(f'<span class="badge">{html.escape(p)}</span>' for p in manifest['permissions'])}</p>
<div><strong>Avertissements structurels</strong><br>{warning_html}</div>
<p class="muted">Archive : {html.escape(manifest['hash'])}<br>
Dossier : {html.escape(str(directory))}</p>
{actions}
</article>""")

    body = f"""<h1>File de revue</h1>
<p class="lead">Checklist obligatoire avant publication. Les avertissements structurels
ne remplacent pas un audit humain du code et des binaires.</p>
{''.join(cards) or '<div class="card">Aucune soumission.</div>'}
<h2>Révocation</h2>
<form method="post" action="/admin/revoke">
<input type="hidden" name="csrf" value="{html.escape(session['csrf'])}">
<label for="hash">Hash SHA-256 de l'archive</label>
<input id="hash" name="hash" placeholder="sha256:..." required>
<label for="reason">Motif</label><input id="reason" name="reason" required>
<p><button type="submit">Révoquer</button></p></form>
<p class="muted">Une révocation retire la version du catalogue ; le client la refuse
s'il reçoit la liste de révocation.</p>"""
    return page("Revue", body, session)


def error_page(status: HTTPStatus, message: str, session: dict[str, Any] | None) -> bytes:
    body = f"<h1>{status.value} · {html.escape(status.phrase)}</h1><p>{html.escape(message)}</p><p><a href=\"/\">Catalogue</a></p>"
    return page(status.phrase, body, session, message)


# --------------------------------------------------------------------------- multipart


def parse_multipart(content_type: str, body: bytes) -> dict[str, Any]:
    match = re.search(r"boundary=(?:\"([^\"]+)\"|([^;]+))", content_type)
    if not match:
        raise VerificationError("request.invalid", "boundary multipart absent")
    boundary = (match.group(1) or match.group(2)).strip().encode("ascii")
    delimiter = b"--" + boundary
    fields: dict[str, Any] = {}
    for chunk in body.split(delimiter):
        if chunk.startswith(b"\r\n"):
            chunk = chunk[2:]
        if chunk.endswith(b"\r\n"):
            chunk = chunk[:-2]
        if not chunk or chunk == b"--":
            continue
        if b"\r\n\r\n" not in chunk:
            continue
        raw_headers, value = chunk.split(b"\r\n\r\n", 1)
        headers = {}
        for line in raw_headers.decode("utf-8", errors="replace").split("\r\n"):
            if ":" in line:
                key, _, item = line.partition(":")
                headers[key.strip().lower()] = item.strip()
        disposition = headers.get("content-disposition", "")
        name_match = re.search(r'name="([^"]+)"', disposition)
        if not name_match:
            continue
        name = name_match.group(1)
        filename_match = re.search(r'filename="([^"]*)"', disposition)
        if filename_match:
            fields[name] = {"filename": filename_match.group(1), "data": value}
        else:
            fields[name] = value.decode("utf-8", errors="replace")
    return fields


# --------------------------------------------------------------------------- HTTP


class MarketplaceHandler(BaseHTTPRequestHandler):
    config: Config
    server_version = "ScenoMarketplace/1.0"
    sys_version = ""

    def log_message(self, fmt: str, *args: Any) -> None:
        sys.stderr.write("%s - %s\n" % (self.address_string(), fmt % args))

    # -- helpers ---------------------------------------------------------

    def session(self) -> dict[str, Any] | None:
        cookies = self.headers.get("Cookie", "")
        for part in cookies.split(";"):
            key, _, value = part.strip().partition("=")
            if key == COOKIE_NAME:
                return parse_session(self.config, value)
        return None

    def send_body(self, status: HTTPStatus, body: bytes, content_type: str,
                  extra_headers: dict[str, str] | None = None) -> None:
        self.send_response(status)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("X-Content-Type-Options", "nosniff")
        self.send_header("Referrer-Policy", "no-referrer")
        self.send_header("X-Frame-Options", "DENY")
        self.send_header(
            "Content-Security-Policy",
            "default-src 'none'; style-src 'unsafe-inline'; img-src 'self' data:; "
            "form-action 'self'; base-uri 'none'; frame-ancestors 'none'",
        )
        for key, value in (extra_headers or {}).items():
            self.send_header(key, value)
        self.end_headers()
        if self.command != "HEAD":
            self.wfile.write(body)

    def send_html(self, status: HTTPStatus, body: bytes,
                  session: dict[str, Any] | None = None, cookie: str | None = None) -> None:
        headers = {"Cache-Control": "no-store"}
        if cookie is not None:
            headers["Set-Cookie"] = f"{COOKIE_NAME}={cookie}; HttpOnly; SameSite=Lax; Path=/"
        self.send_body(status, body, "text/html; charset=utf-8", headers)

    def send_json(self, status: HTTPStatus, value: Any, cache: bool = False) -> None:
        body = (json.dumps(value, indent=2, ensure_ascii=False) + "\n").encode("utf-8")
        self.send_body(
            status, body, "application/json; charset=utf-8",
            {"Cache-Control": "public, max-age=60" if cache else "no-store"},
        )

    def redirect(self, location: str, cookie: str | None = None) -> None:
        headers = {"Location": location, "Cache-Control": "no-store"}
        if cookie is not None:
            headers["Set-Cookie"] = f"{COOKIE_NAME}={cookie}; HttpOnly; SameSite=Lax; Path=/"
        self.send_body(HTTPStatus.SEE_OTHER, b"", "text/plain", headers)

    def read_body(self) -> bytes:
        try:
            length = int(self.headers.get("Content-Length", "0"))
        except ValueError:
            length = 0
        if length <= 0 or length > self.config.max_upload:
            raise VerificationError("request.too_large", "corps de requête vide ou trop volumineux")
        return self.rfile.read(length)

    def same_origin(self) -> bool:
        origin = self.headers.get("Origin")
        if not origin:
            return True
        parsed = urllib.parse.urlparse(origin)
        host = self.headers.get("Host", "")
        return parsed.netloc == host and parsed.scheme in ("http", "https")

    def require_csrf(self, session: dict[str, Any], fields: dict[str, Any]) -> None:
        token = fields.get("csrf")
        if not isinstance(token, str) or not hmac.compare_digest(token, session.get("csrf", "")):
            raise VerificationError("request.csrf", "jeton CSRF invalide ou absent")

    # -- verbs -----------------------------------------------------------

    def do_HEAD(self) -> None:
        self.do_GET()

    def do_GET(self) -> None:
        session = self.session()
        try:
            parsed = urllib.parse.urlparse(self.path)
            path = urllib.parse.unquote(parsed.path)
            query = urllib.parse.parse_qs(parsed.query)
            if path == "/health":
                self.send_json(HTTPStatus.OK, {"status": "ok", "sdkVersion": self.config.sdk_version})
            elif path == "/api/catalog":
                self.send_json(HTTPStatus.OK, catalog_json(self.config), cache=True)
            elif path == "/api/revocations":
                self.send_json(HTTPStatus.OK, revocations_json(self.config), cache=True)
            elif path == "/api/plugins":
                self.send_json(HTTPStatus.OK, catalog_json(self.config), cache=True)
            elif path.startswith("/api/plugins/"):
                parts = [part for part in path.split("/") if part]
                # api / plugins / <id> / <version> / <artifact>
                if len(parts) == 5 and parts[4] in ("archive", "manifest"):
                    plugin_id, version, artifact = parts[2], parts[3], parts[4]
                    record = load_record(self.config, plugin_id, version)
                    if record is None or record["review"].get("status") != "approved" or not record["publication"]:
                        raise VerificationError("not_found", "version non publiée")
                    if is_revoked(self.config, record["manifest"]["hash"]):
                        raise VerificationError("not_found", "version révoquée")
                    directory = record["directory"]
                    if artifact == "manifest":
                        body = (directory / "manifest.json").read_bytes()
                        self.send_body(HTTPStatus.OK, body, "application/json; charset=utf-8",
                                       {"Cache-Control": "public, max-age=60"})
                    else:
                        body = (directory / "archive.zip").read_bytes()
                        self.send_body(HTTPStatus.OK, body, "application/zip", {
                            "Content-Disposition": f'attachment; filename="{plugin_id}-{version}.zip"',
                            "Cache-Control": "public, max-age=60",
                        })
                else:
                    raise VerificationError("not_found", "route API inconnue")
            elif path == "/":
                self.send_html(HTTPStatus.OK, catalog_page(self.config, session), session)
            elif path == "/login":
                self.send_html(HTTPStatus.OK, login_page(session), session)
            elif path == "/logout":
                self.redirect("/", cookie="")
            elif path == "/developer":
                if not session or session["r"] not in ("developer", "admin"):
                    self.redirect("/login")
                    return
                self.send_html(HTTPStatus.OK, developer_page(self.config, session), session)
            elif path == "/review":
                if not session or session["r"] != "admin":
                    self.redirect("/login")
                    return
                self.send_html(HTTPStatus.OK, review_page(self.config, session), session)
            elif path.startswith("/plugin/"):
                plugin_id = path.split("/", 2)[2]
                self.send_html(HTTPStatus.OK, plugin_page(self.config, plugin_id, session), session)
            else:
                raise VerificationError("not_found", "page introuvable")
        except VerificationError as error:
            status = HTTPStatus.NOT_FOUND if error.code == "not_found" else HTTPStatus.BAD_REQUEST
            self.send_html(status, error_page(status, error.message, session), session)
        except Exception as error:  # noqa: BLE001 - journaliser sans fuiter la pile au client
            self.log_error("erreur interne : %r", error)
            self.send_html(HTTPStatus.INTERNAL_SERVER_ERROR,
                           error_page(HTTPStatus.INTERNAL_SERVER_ERROR, "erreur interne", session), session)

    def do_POST(self) -> None:
        session = self.session()
        try:
            if not self.same_origin():
                raise VerificationError("request.origin", "origine étrangère refusée")
            parsed = urllib.parse.urlparse(self.path)
            path = urllib.parse.unquote(parsed.path)
            body = self.read_body()

            if path == "/login":
                fields = urllib.parse.parse_qs(body.decode("utf-8", errors="replace"))
                user = (fields.get("user") or [""])[0]
                password = (fields.get("password") or [""])[0]
                if check_password(self.config.dev_password, password) and hmac.compare_digest(
                    user.encode(), self.config.dev_user.encode()
                ):
                    self.redirect("/developer", cookie=create_session(self.config, user, "developer"))
                elif check_password(self.config.admin_password, password) and hmac.compare_digest(
                    user.encode(), self.config.admin_user.encode()
                ):
                    self.redirect("/review", cookie=create_session(self.config, user, "admin"))
                else:
                    self.send_html(HTTPStatus.UNAUTHORIZED,
                                   login_page(session, "Identifiants invalides."), session)
                return

            if path == "/logout":
                self.redirect("/", cookie="")
                return

            if not session:
                self.redirect("/login")
                return

            if path == "/developer/upload":
                if session["r"] not in ("developer", "admin"):
                    raise VerificationError("request.forbidden", "compte développeur requis")
                fields = parse_multipart(self.headers.get("Content-Type", ""), body)
                self.require_csrf(session, fields)
                self.handle_upload(fields)
                return

            if path.startswith("/review/") and path.endswith("/publish"):
                if session["r"] != "admin":
                    raise VerificationError("request.forbidden", "compte relecteur requis")
                parts = [part for part in path.split("/") if part]
                if len(parts) != 4:
                    raise VerificationError("request.invalid", "route de publication invalide")
                fields = urllib.parse.parse_qs(body.decode("utf-8", errors="replace"))
                self.require_csrf(session, {key: value[0] for key, value in fields.items()})
                self.handle_publish(parts[1], parts[2], fields, session)
                return

            if path.startswith("/review/"):
                if session["r"] != "admin":
                    raise VerificationError("request.forbidden", "compte relecteur requis")
                parts = [part for part in path.split("/") if part]
                if len(parts) != 3:
                    raise VerificationError("request.invalid", "route de revue invalide")
                fields = urllib.parse.parse_qs(body.decode("utf-8", errors="replace"))
                self.require_csrf(session, {key: value[0] for key, value in fields.items()})
                self.handle_review(parts[1], parts[2], fields, session)
                return

            if path == "/admin/revoke":
                if session["r"] != "admin":
                    raise VerificationError("request.forbidden", "compte relecteur requis")
                fields = urllib.parse.parse_qs(body.decode("utf-8", errors="replace"))
                self.require_csrf(session, {key: value[0] for key, value in fields.items()})
                self.handle_revoke(fields, session)
                return

            raise VerificationError("not_found", "route POST inconnue")
        except VerificationError as error:
            status = (
                HTTPStatus.FORBIDDEN if error.code == "request.forbidden"
                else HTTPStatus.PAYLOAD_TOO_LARGE if error.code == "request.too_large"
                else HTTPStatus.BAD_REQUEST
            )
            self.send_html(status, error_page(status, error.message, session), session)
        except Exception as error:  # noqa: BLE001
            self.log_error("erreur interne POST : %r", error)
            self.send_html(HTTPStatus.INTERNAL_SERVER_ERROR,
                           error_page(HTTPStatus.INTERNAL_SERVER_ERROR, "erreur interne", session), session)

    # -- actions ---------------------------------------------------------

    def handle_upload(self, fields: dict[str, Any]) -> None:
        manifest_value = fields.get("manifest")
        archive_field = fields.get("archive")
        if not isinstance(manifest_value, str) or not isinstance(archive_field, dict):
            raise VerificationError("request.invalid", "manifeste et archive requis")
        try:
            manifest = json.loads(manifest_value)
        except json.JSONDecodeError as error:
            raise VerificationError("manifest.invalid", f"JSON invalide : {error.msg}") from error

        # Valider la forme AVANT de construire un chemin de stockage.
        manifest = parse_manifest_shape(manifest)
        directory = self.config.plugins_dir / manifest["id"] / manifest["version"]
        if directory.exists():
            raise VerificationError("version.exists", "cette version existe déjà ; incrémentez la version")

        with tempfile.TemporaryDirectory(prefix="sceno-upload-") as temporary:
            archive_path = Path(temporary) / "archive.zip"
            archive_path.write_bytes(archive_field["data"])
            verification = verify_package(manifest, archive_path, self.config)

            try:
                directory.mkdir(parents=True, exist_ok=False)
            except FileExistsError as error:
                raise VerificationError("version.exists", "cette version existe déjà") from error
            (directory / "archive.zip").write_bytes(archive_field["data"])
            atomic_write_json(directory / "manifest.json", verification.manifest)
            atomic_write_json(directory / "review.json", {
                "status": "pending",
                "warnings": verification.warnings,
                "uploaded_at": utc_now(),
                "uploaded_by": self.session()["u"] if self.session() else "",
                "original_filename": archive_field.get("filename", ""),
            })

        self.redirect("/developer")

    def handle_review(self, plugin_id: str, version: str,
                      fields: dict[str, list[str]], session: dict[str, Any]) -> None:
        record = load_record(self.config, plugin_id, version)
        if record is None:
            raise VerificationError("not_found", "version introuvable")
        if record["review"].get("status") != "pending":
            raise VerificationError("review.final", "cette version a déjà été revue")

        decision = (fields.get("decision") or [""])[0]
        if decision not in ("approve", "reject"):
            raise VerificationError("review.invalid", "décision approve ou reject attendue")
        notes = (fields.get("notes") or [""])[0].strip()
        if len(notes) < 10:
            raise VerificationError("review.invalid", "notes de revue trop courtes (10 caractères minimum)")

        checklist = {
            "security": bool(fields.get("security")),
            "performance": bool(fields.get("performance")),
            "quality": bool(fields.get("quality")),
        }
        if decision == "approve" and not all(checklist.values()):
            raise VerificationError("review.invalid", "les trois points de la checklist sont obligatoires")

        review = dict(record["review"])
        review.update({
            "status": "approved" if decision == "approve" else "rejected",
            "reviewer": session["u"],
            "reviewed_at": utc_now(),
            "notes": notes,
            "checklist": checklist,
        })
        atomic_write_json(record["directory"] / "review.json", review)
        self.redirect("/review")

    def handle_publish(self, plugin_id: str, version: str,
                       fields: dict[str, list[str]], session: dict[str, Any]) -> None:
        record = load_record(self.config, plugin_id, version)
        if record is None:
            raise VerificationError("not_found", "version introuvable")
        if record["review"].get("status") != "approved":
            raise VerificationError("review.required", "la version doit être approuvée avant publication")
        if record["publication"]:
            raise VerificationError("review.final", "version déjà publiée")

        notes = (fields.get("notes") or [""])[0].strip()
        if len(notes) < 3:
            raise VerificationError("review.invalid", "notes de publication requises")
        screenshots = [
            line.strip() for line in (fields.get("screenshots") or [""])[0].splitlines()
            if line.strip()
        ]
        atomic_write_json(record["directory"] / "publication.json", {
            "published_at": utc_now(),
            "published_by": session["u"],
            "notes": notes,
            "screenshots": screenshots,
        })
        self.redirect(f"/plugin/{plugin_id}")

    def handle_revoke(self, fields: dict[str, list[str]], session: dict[str, Any]) -> None:
        raw_hash = (fields.get("hash") or [""])[0].strip().lower()
        reason = (fields.get("reason") or [""])[0].strip()
        if not HASH_PATTERN.match(raw_hash):
            raise VerificationError("review.invalid", "hash sha256:... attendu")
        if len(reason) < 3:
            raise VerificationError("review.invalid", "motif de révocation requis")
        revocations = load_revocations(self.config)
        if not any(item.get("hash") == raw_hash for item in revocations):
            revocations.append({
                "hash": raw_hash,
                "reason": reason,
                "revoked_at": utc_now(),
                "revoked_by": session["u"],
            })
            atomic_write_json(self.config.revocations_path, revocations)
        self.redirect("/review")


def create_server(config: Config) -> ThreadingHTTPServer:
    handler = type("ConfiguredMarketplaceHandler", (MarketplaceHandler,), {"config": config})
    server = ThreadingHTTPServer((config.host, config.port), handler)
    server.daemon_threads = True
    return server


def config_from_env(root: Path) -> Config:
    dev_password = os.environ.get("SCENO_MARKET_DEV_PASSWORD", "")
    admin_password = os.environ.get("SCENO_MARKET_ADMIN_PASSWORD", "")
    secret = os.environ.get("SCENO_MARKET_SECRET", "")
    if not dev_password or not admin_password or not secret:
        raise SystemExit(
            "Variables requises : SCENO_MARKET_DEV_PASSWORD, SCENO_MARKET_ADMIN_PASSWORD, "
            "SCENO_MARKET_SECRET (voir Marketplace/README.md)."
        )
    config = Config(
        root=root,
        data_dir=Path(os.environ.get("SCENO_MARKET_DATA", root / "Marketplace" / "data")),
        public_key=Path(os.environ.get("SCENO_MARKET_PUBLIC_KEY", root / "Marketplace" / "keys" / "public.pem")),
        sdk_version=os.environ.get("SCENO_MARKET_SDK_VERSION", "1.0.0"),
        secret=secret.encode("utf-8"),
        dev_user=os.environ.get("SCENO_MARKET_DEV_USER", "dev"),
        dev_password=dev_password,
        admin_user=os.environ.get("SCENO_MARKET_ADMIN_USER", "reviewer"),
        admin_password=admin_password,
        host=os.environ.get("SCENO_MARKET_HOST", "127.0.0.1"),
        port=int(os.environ.get("SCENO_MARKET_PORT", "8080")),
    )
    if not SEMVER.match(config.sdk_version):
        raise SystemExit("SCENO_MARKET_SDK_VERSION invalide")
    if not config.public_key.is_file():
        raise SystemExit(f"Clé publique absente : {config.public_key}")
    return config


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Portail Marketplace ScenoSuite")
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[2])
    parser.add_argument("--host", default=None)
    parser.add_argument("--port", type=int, default=None)
    parser.add_argument("--data", type=Path, default=None)
    parser.add_argument("--public-key", type=Path, default=None)
    args = parser.parse_args(argv)

    config = config_from_env(args.root)
    if args.host is not None:
        config.host = args.host
    if args.port is not None:
        config.port = args.port
    if args.data is not None:
        config.data_dir = args.data
    if args.public_key is not None:
        config.public_key = args.public_key
    config.data_dir.mkdir(parents=True, exist_ok=True)
    config.plugins_dir.mkdir(parents=True, exist_ok=True)

    server = create_server(config)
    print(f"Marketplace ScenoSuite : http://{config.host}:{server.server_address[1]}/", flush=True)
    print(f"Données : {config.data_dir}", flush=True)
    print(f"SDK : {config.sdk_version} · clé : {config.public_key}", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("Arrêt.", flush=True)
    finally:
        server.server_close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
