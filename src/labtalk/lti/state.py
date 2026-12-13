"""Where the tool keeps its keys and records: outside the repo, never in git.

Windows: %LOCALAPPDATA%\\x64base\\lti      WSL/Linux: ~/.x64base/lti
Override with X64BASE_LTI_HOME. The private key and the Flask session secret
are written with mode 0600 where the OS supports it. (DPAPI encryption of the
key on Windows, ruling L-h, is a later slice.)
"""

from __future__ import annotations

import hashlib
import json
import os
import secrets
import time
from datetime import UTC, datetime
from pathlib import Path
from typing import Any

from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric import rsa
from jwcrypto import jwk


def default_home() -> Path:
    env = os.environ.get("X64BASE_LTI_HOME")
    if env:
        return Path(env)
    if os.name == "nt" and os.environ.get("LOCALAPPDATA"):
        return Path(os.environ["LOCALAPPDATA"]) / "x64base" / "lti"
    return Path.home() / ".x64base" / "lti"


def _write_private(path: Path, data: bytes) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    fd = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
    with os.fdopen(fd, "wb") as fh:
        fh.write(data)
    try:
        os.chmod(path, 0o600)
    except OSError:
        pass


class ToolState:
    PRIVATE = "tool_private.pem"
    PUBLIC = "tool_public.pem"
    SECRET = "flask_secret"
    PLATFORMS = "platforms.json"
    LAUNCHES = "launches.jsonl"

    def __init__(self, home: Path | None = None) -> None:
        self.home = Path(home) if home else default_home()

    # -- keys ---------------------------------------------------------------
    def ensure_keys(self) -> tuple[str, str]:
        priv, pub = self.home / self.PRIVATE, self.home / self.PUBLIC
        if not priv.exists():
            key = rsa.generate_private_key(public_exponent=65537, key_size=2048)
            _write_private(priv, key.private_bytes(
                serialization.Encoding.PEM,
                serialization.PrivateFormat.PKCS8,
                serialization.NoEncryption(),
            ))
            pub.write_bytes(key.public_key().public_bytes(
                serialization.Encoding.PEM,
                serialization.PublicFormat.SubjectPublicKeyInfo,
            ))
        return priv.read_text(), pub.read_text()

    @property
    def public_key_path(self) -> Path:
        return self.home / self.PUBLIC

    def kid(self) -> str:
        _, pub = self.ensure_keys()
        return jwk.JWK.from_pem(pub.encode()).thumbprint()

    def jwks(self) -> dict[str, Any]:
        _, pub = self.ensure_keys()
        key = jwk.JWK.from_pem(pub.encode())
        data = json.loads(key.export_public())
        data.update({"kid": key.thumbprint(), "alg": "RS256", "use": "sig"})
        return {"keys": [data]}

    def flask_secret(self) -> bytes:
        path = self.home / self.SECRET
        if not path.exists():
            _write_private(path, secrets.token_hex(32).encode())
        return path.read_bytes().strip()

    # -- platform registrations ---------------------------------------------
    def platforms(self) -> dict[str, Any]:
        path = self.home / self.PLATFORMS
        return json.loads(path.read_text()) if path.exists() else {}

    def save_platform(self, reg: dict[str, Any]) -> None:
        """Store one LTIREG record (from register_lti_tool.php)."""
        needed = ("issuer", "client_id", "deployment_id", "auth_login_url",
                  "auth_token_url", "key_set_url")
        missing = [k for k in needed if not reg.get(k)]
        if missing:
            raise ValueError(f"registration is missing {', '.join(missing)}")
        data = self.platforms()
        data[reg["issuer"]] = reg
        self.home.mkdir(parents=True, exist_ok=True)
        (self.home / self.PLATFORMS).write_text(json.dumps(data, indent=2) + "\n")

    def pylti_config(self) -> dict[str, Any]:
        """The ToolConfDict shape PyLTI1p3 wants: one client per issuer."""
        return {
            iss: {
                "default": True,
                "client_id": r["client_id"],
                "auth_login_url": r["auth_login_url"],
                "auth_token_url": r["auth_token_url"],
                "auth_audience": None,
                "key_set_url": r["key_set_url"],
                "key_set": None,
                "deployment_ids": [str(r["deployment_id"])],
            }
            for iss, r in self.platforms().items()
        }

    # -- single-use nonces ----------------------------------------------------
    # PyLTI1p3 2.0.0 only checks that a nonce was issued; it never retires it,
    # and Flask's session is a client-side cookie, so a captured id_token +
    # state + cookie replays cleanly (measured 2026-12-13, finding F5). The
    # tool therefore keeps its own server-side single-use store. One file per
    # nonce, created with O_EXCL, is atomic across processes. (x64 table
    # LTINONCE per ruling L-f replaces this folder in a later slice.)
    NONCES = "nonces"
    NONCE_TTL = 3600

    def consume_nonce(self, iss: str, nonce: str) -> bool:
        """True the first time (iss, nonce) is seen; False on any replay."""
        d = self.home / self.NONCES
        d.mkdir(parents=True, exist_ok=True)
        now = time.time()
        for old in d.iterdir():
            try:
                if now - old.stat().st_mtime > self.NONCE_TTL:
                    old.unlink()
            except OSError:
                pass
        name = hashlib.sha256(f"{iss}\n{nonce}".encode()).hexdigest()
        try:
            fd = os.open(d / name, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
        except FileExistsError:
            return False
        os.close(fd)
        return True

    # -- launch records (interim; x64 tables LTILAUNCH per ruling L-f later) --
    def record_launch(self, row: dict[str, Any]) -> None:
        self.home.mkdir(parents=True, exist_ok=True)
        row = {"at": datetime.now(UTC).isoformat(timespec="seconds"), **row}
        with (self.home / self.LAUNCHES).open("a", encoding="utf-8") as fh:
            fh.write(json.dumps(row, sort_keys=True) + "\n")
