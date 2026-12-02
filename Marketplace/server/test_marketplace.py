#!/usr/bin/env python3
"""Tests HTTP du portail Marketplace (bibliothèque standard uniquement).

Lance un vrai serveur sur 127.0.0.1 avec une clé Ed25519 temporaire, puis couvre :
signature, hash, SDK, permissions, traversal, revue, publication, catalogue,
téléchargement, révocation, CSRF et origine étrangère.
"""

from __future__ import annotations

import base64
import hashlib
import http.cookiejar
import io
import json
import os
import re
import shutil
import subprocess
import tempfile
import threading
import unittest
import urllib.error
import urllib.parse
import urllib.request
import uuid
import zipfile
from pathlib import Path

import sign_manifest
import marketplace_server as portal


def openssl(*args: str) -> bytes:
    result = subprocess.run(["openssl", *args], capture_output=True, check=False)
    if result.returncode != 0:
        raise RuntimeError(result.stderr.decode(errors="replace"))
    return result.stdout


class PortalTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.temp = tempfile.mkdtemp(prefix="sceno-market-test-")
        cls.root = Path(cls.temp)
        cls.private_key = cls.root / "private.pem"
        cls.private_key.write_bytes(openssl("genpkey", "-algorithm", "ED25519"))

        cls.plugin_dir = cls.root / "ScenoSamplePlugin"
        (cls.plugin_dir / "Source").mkdir(parents=True)
        (cls.plugin_dir / "ScenoSamplePlugin.uplugin").write_text(
            json.dumps({
                "FileVersion": 3,
                "Version": 1,
                "VersionName": "1.0.0",
                "FriendlyName": "Sceno Sample Plugin",
                "ExplicitlyLoaded": True,
                "Modules": [{
                    "Name": "ScenoSamplePlugin",
                    "Type": "Runtime",
                    "LoadingPhase": "Default",
                }],
            }, indent=2),
            encoding="utf-8",
        )
        (cls.plugin_dir / "Source" / "README.md").write_text(
            "# Sample\n\nPlugin de démonstration du SDK Sceno.\n", encoding="utf-8"
        )
        (cls.plugin_dir / "Binaries" / "Win64").mkdir(parents=True)
        (cls.plugin_dir / "Binaries" / "Win64" / "ScenoSamplePlugin.dll").write_bytes(b"MZ demo")

        cls.package = sign_manifest.make_package(
            plugin_dir=cls.plugin_dir,
            private_key=cls.private_key,
            plugin_id="com.studio.sample",
            name="Sample Plugin",
            version="1.0.0",
            min_sdk="1.0.0",
            author="Studio X",
            permissions=["filesystem.project"],
            description="Plugin de test",
            output_dir=cls.root / "dist",
        )
        cls.package_catalog = dict(cls.package)
        cls.package_paths = cls.package_catalog.pop("_paths")
        cls.archive = Path(cls.package_paths["archive"])
        cls.manifest_json = json.loads(Path(cls.package_paths["manifest"]).read_text(encoding="utf-8"))
        cls.public_key = Path(cls.package_paths["public_key_pem"])

        cls.config = portal.Config(
            root=cls.root,
            data_dir=cls.root / "data",
            public_key=cls.public_key,
            sdk_version="1.0.0",
            secret=b"test-secret-not-for-production",
            dev_user="dev",
            dev_password="dev-password",
            admin_user="reviewer",
            admin_password="admin-password",
            host="127.0.0.1",
            port=0,
        )
        cls.config.data_dir.mkdir(parents=True)
        cls.config.plugins_dir.mkdir(parents=True)
        cls.server = portal.create_server(cls.config)
        cls.thread = threading.Thread(target=cls.server.serve_forever, daemon=True)
        cls.thread.start()
        cls.base = f"http://127.0.0.1:{cls.server.server_address[1]}"

    @classmethod
    def tearDownClass(cls) -> None:
        cls.server.shutdown()
        cls.server.server_close()
        cls.thread.join(timeout=5)
        shutil.rmtree(cls.temp, ignore_errors=True)

    # -- helpers ---------------------------------------------------------

    def opener(self) -> urllib.request.OpenerDirector:
        jar = http.cookiejar.CookieJar()
        return urllib.request.build_opener(urllib.request.HTTPCookieProcessor(jar))

    def request(self, opener, path: str, data: bytes | None = None,
                headers: dict[str, str] | None = None) -> tuple[int, bytes, dict[str, str]]:
        request = urllib.request.Request(self.base + path, data=data, headers=headers or {})
        try:
            with opener.open(request, timeout=10) as response:
                return response.status, response.read(), dict(response.headers)
        except urllib.error.HTTPError as error:
            return error.code, error.read(), dict(error.headers)

    def login(self, user: str, password: str) -> urllib.request.OpenerDirector:
        opener = self.opener()
        body = urllib.parse.urlencode({"user": user, "password": password}).encode()
        status, content, _ = self.request(
            opener, "/login", body,
            {"Content-Type": "application/x-www-form-urlencoded"},
        )
        self.assertEqual(status, 200, content.decode(errors="replace"))
        self.assertIn("Déconnexion".encode(), content)
        return opener

    def csrf(self, opener, path: str) -> str:
        status, content, _ = self.request(opener, path)
        self.assertEqual(status, 200)
        match = re.search(rb'name="csrf" value="([^"]+)"', content)
        self.assertIsNotNone(match, content.decode(errors="replace")[:2000])
        return match.group(1).decode()

    def upload(self, opener, manifest: dict, archive: bytes,
               csrf: str | None = None, origin: str | None = None) -> tuple[int, bytes]:
        token = csrf or self.csrf(opener, "/developer")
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
        body = b"".join(chunks)
        headers = {"Content-Type": f"multipart/form-data; boundary={boundary}"}
        if origin:
            headers["Origin"] = origin
        status, content, _ = self.request(opener, "/developer/upload", body, headers)
        return status, content

    def approve_and_publish(self, plugin_id: str, version: str) -> None:
        admin = self.login("reviewer", "admin-password")
        review_path = f"/review/{plugin_id}/{version}"
        token = self.csrf(admin, "/review")
        body = urllib.parse.urlencode({
            "csrf": token,
            "decision": "approve",
            "security": "on",
            "performance": "on",
            "quality": "on",
            "notes": "Revue automatisée de test : signature, permissions et archive vérifiées.",
        }).encode()
        status, content, _ = self.request(
            admin, review_path, body, {"Content-Type": "application/x-www-form-urlencoded"}
        )
        self.assertEqual(status, 200, content.decode(errors="replace"))

        token = self.csrf(admin, "/review")
        body = urllib.parse.urlencode({
            "csrf": token,
            "notes": "Publication de test.",
        }).encode()
        status, content, _ = self.request(
            admin, review_path + "/publish", body,
            {"Content-Type": "application/x-www-form-urlencoded"},
        )
        self.assertEqual(status, 200, content.decode(errors="replace"))

    # -- tests -----------------------------------------------------------

    def test_01_health_and_login_required(self) -> None:
        status, content, _ = self.request(self.opener(), "/health")
        self.assertEqual(status, 200)
        self.assertEqual(json.loads(content)["sdkVersion"], "1.0.0")

        status, content, _ = self.request(self.opener(), "/developer")
        self.assertEqual(status, 200)
        self.assertIn(b"Connexion", content)

        opener = self.opener()
        body = urllib.parse.urlencode({"user": "dev", "password": "wrong"}).encode()
        status, _, _ = self.request(
            opener, "/login", body, {"Content-Type": "application/x-www-form-urlencoded"}
        )
        self.assertEqual(status, 401)

    def test_02_upload_review_publish_download(self) -> None:
        dev = self.login("dev", "dev-password")
        status, content = self.upload(dev, self.manifest_json, self.archive.read_bytes())
        self.assertEqual(status, 200, content.decode(errors="replace"))
        self.assertIn(b"Espace d", content)

        # Pas encore publié : le catalogue doit rester vide.
        status, content, _ = self.request(dev, "/api/catalog")
        self.assertEqual(status, 200)
        self.assertEqual(json.loads(content)["plugins"], [])

        self.approve_and_publish("com.studio.sample", "1.0.0")

        status, content, _ = self.request(dev, "/api/catalog")
        self.assertEqual(status, 200)
        catalog = json.loads(content)
        self.assertEqual(len(catalog["plugins"]), 1)
        entry = catalog["plugins"][0]
        self.assertEqual(entry["id"], "com.studio.sample")
        self.assertEqual(entry["hash"], self.manifest_json["hash"])
        self.assertEqual(entry["permissions"], ["filesystem.project"])

        status, archive, headers = self.request(dev, entry["downloadUrl"])
        self.assertEqual(status, 200)
        self.assertEqual(headers.get("Content-Type", ""), "application/zip")
        self.assertEqual(hashlib.sha256(archive).hexdigest(), self.manifest_json["hash"].split(":", 1)[1])

        status, manifest_body, _ = self.request(
            dev, "/api/plugins/com.studio.sample/1.0.0/manifest"
        )
        self.assertEqual(status, 200)
        self.assertEqual(json.loads(manifest_body)["signature"], self.manifest_json["signature"])

        status, page, _ = self.request(dev, "/plugin/com.studio.sample")
        self.assertEqual(status, 200)
        self.assertIn(b"Sample Plugin", page)
        self.assertIn(b"filesystem.project", page)

        # Version déjà publiée : nouvel upload de la même version refusé.
        status, content = self.upload(dev, self.manifest_json, self.archive.read_bytes())
        self.assertIn(b"existe", content)

    def test_03_invalid_signature_refused(self) -> None:
        dev = self.login("dev", "dev-password")
        manifest = dict(self.manifest_json)
        manifest["version"] = "1.1.0"
        manifest["signature"] = "ed25519:" + base64.b64encode(b"\x00" * 64).decode()
        status, content = self.upload(dev, manifest, self.archive.read_bytes())
        self.assertEqual(status, 400)
        self.assertIn(b"signature Ed25519 invalide", content)

    def test_04_hash_mismatch_refused(self) -> None:
        dev = self.login("dev", "dev-password")
        manifest = dict(self.manifest_json)
        manifest["version"] = "1.1.1"
        signature = sign_manifest.sign_payload(
            self.private_key, sign_manifest.signing_payload(manifest)
        )
        manifest["signature"] = "ed25519:" + base64.b64encode(signature).decode()
        tampered = bytearray(self.archive.read_bytes())
        tampered[-20] ^= 0xFF
        status, content = self.upload(dev, manifest, bytes(tampered))
        self.assertEqual(status, 400)
        self.assertIn(b"hash diff", content)

    def test_05_sdk_incompatible_refused(self) -> None:
        dev = self.login("dev", "dev-password")
        manifest = dict(self.manifest_json)
        manifest["version"] = "1.1.2"
        manifest["minSdk"] = "2.0.0"
        signature = sign_manifest.sign_payload(
            self.private_key, sign_manifest.signing_payload(manifest)
        )
        manifest["signature"] = "ed25519:" + base64.b64encode(signature).decode()
        status, content = self.upload(dev, manifest, self.archive.read_bytes())
        self.assertEqual(status, 400)
        self.assertIn(b"SDK 2.0.0 requis", content)

    def test_06_unknown_permission_refused(self) -> None:
        dev = self.login("dev", "dev-password")
        manifest = dict(self.manifest_json)
        manifest["version"] = "1.1.3"
        manifest["permissions"] = ["kernel.root"]
        signature = sign_manifest.sign_payload(
            self.private_key, sign_manifest.signing_payload(manifest)
        )
        manifest["signature"] = "ed25519:" + base64.b64encode(signature).decode()
        status, content = self.upload(dev, manifest, self.archive.read_bytes())
        self.assertEqual(status, 400)
        self.assertIn(b"permissions inconnues", content)

    def test_07_archive_traversal_refused(self) -> None:
        dev = self.login("dev", "dev-password")
        buffer = io.BytesIO()
        with zipfile.ZipFile(buffer, "w", compression=zipfile.ZIP_STORED) as archive:
            archive.writestr("ScenoSamplePlugin.uplugin", b"{}")
            archive.writestr("../evil.txt", b"oops")
        archive_bytes = buffer.getvalue()
        manifest = dict(self.manifest_json)
        manifest["version"] = "1.1.4"
        manifest["hash"] = "sha256:" + hashlib.sha256(archive_bytes).hexdigest()
        signature = sign_manifest.sign_payload(
            self.private_key, sign_manifest.signing_payload(manifest)
        )
        manifest["signature"] = "ed25519:" + base64.b64encode(signature).decode()
        status, content = self.upload(dev, manifest, archive_bytes)
        self.assertEqual(status, 400)
        self.assertIn(b"chemin parent interdit", content)

    def test_08_foreign_origin_and_csrf_refused(self) -> None:
        dev = self.login("dev", "dev-password")
        status, content = self.upload(
            dev, self.manifest_json, self.archive.read_bytes(),
            origin="http://evil.example",
        )
        self.assertEqual(status, 400)
        self.assertIn(b"origine", content.lower())

        status, content = self.upload(dev, self.manifest_json, self.archive.read_bytes(), csrf="bad")
        self.assertEqual(status, 400)
        self.assertIn(b"CSRF", content)

    def test_09_revocation(self) -> None:
        admin = self.login("reviewer", "admin-password")
        token = self.csrf(admin, "/review")
        body = urllib.parse.urlencode({
            "csrf": token,
            "hash": self.manifest_json["hash"],
            "reason": "Faille de sécurité de test",
        }).encode()
        status, content, _ = self.request(
            admin, "/admin/revoke", body, {"Content-Type": "application/x-www-form-urlencoded"}
        )
        self.assertEqual(status, 200, content.decode(errors="replace"))

        status, content, _ = self.request(admin, "/api/catalog")
        self.assertEqual(status, 200)
        self.assertEqual(json.loads(content)["plugins"], [])

        status, content, _ = self.request(admin, "/api/revocations")
        self.assertEqual(status, 200)
        self.assertEqual(len(json.loads(content)["revocations"]), 1)


if __name__ == "__main__":
    unittest.main(verbosity=2)
