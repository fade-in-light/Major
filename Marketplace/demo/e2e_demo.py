#!/usr/bin/env python3
"""Bout en bout Marketplace : upload -> revue -> publication -> telechargement -> installation.

Le paquet ScenoMarketDemo est produit par package_demo.py. Le test C++
Sceno.Market.Install.HotLoad recoit l'archive telle que telechargee depuis le portail.
"""

from __future__ import annotations

import hashlib
import http.cookiejar
import os
import json
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import urllib.error
import urllib.parse
import urllib.request
import uuid
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SERVER = ROOT / "Marketplace/server"
sys.path.insert(0, str(SERVER))

import marketplace_server as portal  # noqa: E402

PACKAGE = ROOT / "Saved/ScenoMarketDemo"
ARCHIVE = PACKAGE / "dist/com.sceno.demo-1.0.0.zip"
MANIFEST = PACKAGE / "dist/com.sceno.demo-1.0.0.manifest.json"
PUBLIC_B64 = PACKAGE / "demo_public.b64"
PUBLIC_PEM = PACKAGE / "dist/com.sceno.demo-1.0.0.public.pem"
UNREAL = Path("C:/Program Files/Epic Games/UE_5.5/Engine/Binaries/Win64/UnrealEditor-Cmd.exe")
UPROJECT = ROOT / "ScenoSuite.uproject"


class Client:
    def __init__(self, base: str) -> None:
        self.base = base
        self.opener = urllib.request.build_opener(
            urllib.request.HTTPCookieProcessor(http.cookiejar.CookieJar())
        )

    def request(self, path: str, data: bytes | None = None,
                headers: dict[str, str] | None = None) -> tuple[int, bytes, dict[str, str]]:
        request = urllib.request.Request(self.base + path, data=data, headers=headers or {})
        try:
            with self.opener.open(request, timeout=20) as response:
                return response.status, response.read(), dict(response.headers)
        except urllib.error.HTTPError as error:
            return error.code, error.read(), dict(error.headers)

    def login(self, user: str, password: str) -> None:
        body = urllib.parse.urlencode({"user": user, "password": password}).encode()
        status, content, _ = self.request(
            "/login", body, {"Content-Type": "application/x-www-form-urlencoded"}
        )
        if status != 200:
            raise SystemExit(f"connexion {user} refusee : {status} {content[:300]!r}")

    def csrf(self, path: str) -> str:
        status, content, _ = self.request(path)
        if status != 200:
            raise SystemExit(f"page {path} indisponible : {status}")
        match = re.search(rb'name="csrf" value="([^"]+)"', content)
        if not match:
            raise SystemExit(f"jeton CSRF absent de {path}")
        return match.group(1).decode()

    def upload(self, manifest: dict, archive: bytes) -> tuple[int, bytes]:
        token = self.csrf("/developer")
        boundary = "----sceno" + uuid.uuid4().hex
        chunks = []
        for name, value in (
            ("csrf", token),
            ("manifest", json.dumps(manifest, ensure_ascii=False)),
        ):
            chunks.append(
                f"--{boundary}\r\nContent-Disposition: form-data; name=\"{name}\"\r\n"
                f"Content-Type: text/plain; charset=utf-8\r\n\r\n{value}\r\n".encode("utf-8")
            )
        chunks.append(
            f"--{boundary}\r\nContent-Disposition: form-data; name=\"archive\"; "
            f"filename=\"package.zip\"\r\nContent-Type: application/zip\r\n\r\n".encode("ascii")
        )
        chunks.append(archive)
        chunks.append(f"\r\n--{boundary}--\r\n".encode("ascii"))
        return self.request(
            "/developer/upload", b"".join(chunks),
            {"Content-Type": f"multipart/form-data; boundary={boundary}"},
        )[0:2]


def review_and_publish(admin: Client, plugin_id: str, version: str) -> None:
    path = f"/review/{plugin_id}/{version}"
    token = admin.csrf("/review")
    body = urllib.parse.urlencode({
        "csrf": token,
        "decision": "approve",
        "security": "on",
        "performance": "on",
        "quality": "on",
        "notes": "Revue de demonstration : signature, permissions et archive verifiees.",
    }).encode()
    status, content, _ = admin.request(
        path, body, {"Content-Type": "application/x-www-form-urlencoded"}
    )
    if status != 200:
        raise SystemExit(f"revue refusee : {status} {content[:500]!r}")

    token = admin.csrf("/review")
    body = urllib.parse.urlencode({"csrf": token, "notes": "Publication de demonstration."}).encode()
    status, content, _ = admin.request(
        path + "/publish", body, {"Content-Type": "application/x-www-form-urlencoded"}
    )
    if status != 200:
        raise SystemExit(f"publication refusee : {status} {content[:500]!r}")


def main() -> int:
    for required in (ARCHIVE, MANIFEST, PUBLIC_B64, PUBLIC_PEM, UNREAL, UPROJECT):
        if not required.is_file():
            raise SystemExit(f"fichier requis absent : {required} (executer package_demo.py)")

    manifest = json.loads(MANIFEST.read_text(encoding="utf-8"))
    archive_bytes = ARCHIVE.read_bytes()

    temp = tempfile.mkdtemp(prefix="sceno-market-e2e-")
    root = Path(temp)
    config = portal.Config(
        root=root,
        data_dir=root / "data",
        public_key=PUBLIC_PEM,
        sdk_version="1.0.0",
        secret=b"e2e-demo-secret-not-for-production",
        dev_user="dev",
        dev_password="dev-password",
        admin_user="reviewer",
        admin_password="admin-password",
        host="127.0.0.1",
        port=0,
    )
    config.data_dir.mkdir(parents=True)
    config.plugins_dir.mkdir(parents=True)
    server = portal.create_server(config)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    base = f"http://127.0.0.1:{server.server_address[1]}"
    log_path = ROOT / "Saved/Logs/ScenoMarketE2E.log"

    try:
        developer = Client(base)
        developer.login("dev", "dev-password")
        status, content = developer.upload(manifest, archive_bytes)
        if status != 200:
            raise SystemExit(f"upload refuse : {status} {content[:500]!r}")

        admin = Client(base)
        admin.login("reviewer", "admin-password")
        review_and_publish(admin, manifest["id"], manifest["version"])

        status, catalog_body, _ = developer.request("/api/catalog")
        if status != 200:
            raise SystemExit(f"catalogue indisponible : {status}")
        catalog = json.loads(catalog_body)
        entries = [entry for entry in catalog["plugins"]
                   if entry["id"] == manifest["id"] and entry["version"] == manifest["version"]]
        if len(entries) != 1:
            raise SystemExit(f"paquet absent du catalogue : {entries!r}")
        entry = entries[0]
        status, downloaded, headers = developer.request(entry["downloadUrl"])
        if status != 200 or headers.get("Content-Type") != "application/zip":
            raise SystemExit(f"telechargement refuse : {status} {headers}")
        digest = hashlib.sha256(downloaded).hexdigest()
        if digest != manifest["hash"].split(":", 1)[1]:
            raise SystemExit("hash telecharge different du manifeste")

        status, manifest_body, _ = developer.request(
            f"/api/plugins/{manifest['id']}/{manifest['version']}/manifest"
        )
        if status != 200:
            raise SystemExit(f"manifeste indisponible : {status}")
        downloaded_manifest = json.loads(manifest_body)
        downloaded_archive = root / "downloaded.zip"
        downloaded_manifest_path = root / "downloaded.manifest.json"
        downloaded_archive.write_bytes(downloaded)
        downloaded_manifest_path.write_text(json.dumps(downloaded_manifest), encoding="utf-8")

        environment = dict(os.environ)
        environment.update({
            "SCENO_MARKET_DEMO_ARCHIVE": str(downloaded_archive),
            "SCENO_MARKET_DEMO_MANIFEST": str(downloaded_manifest_path),
            "SCENO_MARKET_DEMO_PUBKEY": str(PUBLIC_B64),
        })
        command = [
            str(UNREAL),
            str(UPROJECT),
            "/Game/Maps/L_ScenoLaserTest",
            "-game", "-RenderOffscreen", "-ResX=640", "-ResY=360",
            '-ExecCmds=Automation RunTests Sceno.Market.Install.HotLoad',
            '-TestExit=Automation Test Queue Empty',
            "-ScenoExitWhenDone", "-unattended", "-nopause", "-nosplash",
            "-log", f"-abslog={log_path}",
        ]
        result = subprocess.run(command, env=environment, capture_output=True, check=False)
        log = log_path.read_text(encoding="utf-8", errors="replace")
        passed = (
            "Test Completed. Result={Success} Name={HotLoad}" in log
            and "ScenoMarketDemo actif sans redemarrage" in log
            and "Extension 'ScenoMarketDemo' dechargee" in log
        )
        print(f"upload={manifest['id']} {manifest['version']}")
        print(f"catalogue={len(catalog['plugins'])} paquet(s), hash telecharge={digest}")
        print(f"unreal_exit={result.returncode} hotload={'PASS' if passed else 'FAIL'}")
        print(f"log={log_path}")
        return 0 if passed else 1
    finally:
        server.shutdown()
        server.server_close()
        thread.join(timeout=5)
        shutil.rmtree(temp, ignore_errors=True)


if __name__ == "__main__":
    raise SystemExit(main())
