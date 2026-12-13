"""Durable, provider-neutral message pipe for future LMS integrations.

This module deliberately does not contact an LMS. It establishes the message
and transport boundaries and supplies a local outbox that can be exercised
before a Moodle site, credentials, and approved operation mappings exist.
"""

from __future__ import annotations

import json
import os
import time
from dataclasses import asdict, dataclass, field
from datetime import UTC, datetime
from pathlib import Path
from typing import Any, Protocol
from uuid import uuid4


SCHEMA_VERSION = "labtalk.lms.message.v1"
MESSAGE_DIRECTIONS = frozenset({"outbound", "inbound"})


class TransportNotConfigured(RuntimeError):
    """Raised when live LMS delivery is attempted before it is configured."""


class DeliveryFailed(RuntimeError):
    """Raised by a transport when the provider did not accept a message.

    retryable=True (network error, timeout, HTTP 429/5xx) keeps the message
    queued for the next delivery pass; retryable=False (the provider refused
    it, HTTP 4xx) moves it to failed/ at once. The text must already be
    redacted: no tokens, no secrets.
    """

    def __init__(self, reason: str, retryable: bool = True) -> None:
        super().__init__(reason)
        self.retryable = retryable


@dataclass(frozen=True)
class LmsMessage:
    """Versioned envelope exchanged at the LabTalk/LMS boundary."""

    operation: str
    subject: dict[str, Any]
    payload: dict[str, Any]
    provider: str = "moodle"
    direction: str = "outbound"
    correlation_id: str | None = None
    message_id: str = field(default_factory=lambda: str(uuid4()))
    created_at: str = field(default_factory=lambda: datetime.now(UTC).isoformat())
    schema_version: str = SCHEMA_VERSION

    def validate(self) -> None:
        if self.schema_version != SCHEMA_VERSION:
            raise ValueError(f"Unsupported LMS message schema: {self.schema_version}")
        if not self.operation.strip():
            raise ValueError("LMS message operation must not be empty")
        if not self.provider.strip():
            raise ValueError("LMS message provider must not be empty")
        if self.direction not in MESSAGE_DIRECTIONS:
            raise ValueError(f"Unsupported LMS message direction: {self.direction}")
        if not isinstance(self.subject, dict) or not isinstance(self.payload, dict):
            raise ValueError("LMS message subject and payload must be objects")

    def to_dict(self) -> dict[str, Any]:
        self.validate()
        return asdict(self)

    @classmethod
    def from_dict(cls, value: dict[str, Any]) -> LmsMessage:
        message = cls(**value)
        message.validate()
        return message


class LmsTransport(Protocol):
    """Contract a future Moodle or other LMS adapter must implement."""

    def send(self, message: LmsMessage) -> dict[str, Any]:
        """Deliver one message and return a provider receipt."""


class ReservedTransport:
    """Safe default transport: explicit status, never accidental delivery."""

    name = "reserved"
    live_delivery = False

    def send(self, message: LmsMessage) -> dict[str, Any]:
        message.validate()
        raise TransportNotConfigured(
            "Live LMS delivery is reserved for future work; the local outbox is active."
        )


class FileOutbox:
    """Append-only JSON outbox with atomic publication of each message."""

    def __init__(self, root: Path) -> None:
        self.root = root

    def enqueue(self, message: LmsMessage) -> Path:
        data = message.to_dict()
        self.root.mkdir(parents=True, exist_ok=True)
        target = self.root / f"{message.created_at[:10]}_{message.message_id}.json"
        temporary = self.root / f".{message.message_id}.tmp"
        body = json.dumps(data, indent=2, sort_keys=True) + "\n"

        try:
            with temporary.open("x", encoding="utf-8", newline="\n") as handle:
                handle.write(body)
                handle.flush()
                os.fsync(handle.fileno())
            temporary.replace(target)
        finally:
            if temporary.exists():
                temporary.unlink()
        return target

    def pending_paths(self) -> list[Path]:
        if not self.root.exists():
            return []
        return sorted(path for path in self.root.glob("*.json") if path.is_file())

    def pending_messages(self) -> list[LmsMessage]:
        messages: list[LmsMessage] = []
        for path in self.pending_paths():
            value = json.loads(path.read_text(encoding="utf-8"))
            if not isinstance(value, dict):
                raise ValueError(f"Expected an object in LMS outbox file: {path}")
            messages.append(LmsMessage.from_dict(value))
        return messages

    # -- delivery (added AIF-194 slice L3) -----------------------------------
    # Layout under root:  *.json pending   sent/*.json delivered with receipt
    #   failed/*.json given up   .attempts/<id>.json retry count + last error
    #   <name>.sending  claimed by one delivery pass (atomic rename)
    # A message leaves pending only with a provider receipt (sent/) or a
    # recorded reason (failed/); nothing is ever silently dropped.
    SENT = "sent"
    FAILED = "failed"
    ATTEMPTS = ".attempts"
    STALE_CLAIM = 600

    def _all_records(self) -> list[Path]:
        paths = list(self.pending_paths())
        for sub in (self.SENT, self.FAILED):
            d = self.root / sub
            if d.exists():
                paths.extend(sorted(d.glob("*.json")))
        if self.root.exists():
            paths.extend(sorted(self.root.glob("*.sending")))
        return paths

    def find_correlation(self, correlation_id: str) -> tuple[str, Path] | None:
        """Where a message with this correlation id is: pending, sending, sent or failed."""
        for path in self._all_records():
            try:
                value = json.loads(path.read_text(encoding="utf-8"))
            except (OSError, ValueError):
                continue
            envelope = value.get("message", value) if isinstance(value, dict) else {}
            if envelope.get("correlation_id") == correlation_id:
                if path.suffix == ".sending":
                    return "sending", path
                return (path.parent.name if path.parent != self.root else "pending"), path
        return None

    def enqueue_once(self, message: LmsMessage) -> tuple[Path, bool]:
        """Idempotent enqueue keyed on correlation_id: (path, True) when queued now,
        (existing path, False) when that correlation id is already known."""
        if not message.correlation_id:
            raise ValueError("enqueue_once needs a correlation_id (the idempotency key)")
        found = self.find_correlation(message.correlation_id)
        if found:
            return found[1], False
        return self.enqueue(message), True

    def _attempts_path(self, message_id: str) -> Path:
        return self.root / self.ATTEMPTS / f"{message_id}.json"

    def attempts(self, message_id: str) -> dict[str, Any]:
        path = self._attempts_path(message_id)
        if not path.exists():
            return {"count": 0}
        return json.loads(path.read_text(encoding="utf-8"))

    @staticmethod
    def _write_json(path: Path, value: dict[str, Any]) -> None:
        path.parent.mkdir(parents=True, exist_ok=True)
        temporary = path.with_name(f".{path.name}.tmp")
        with temporary.open("w", encoding="utf-8", newline="\n") as handle:
            handle.write(json.dumps(value, indent=2, sort_keys=True) + "\n")
            handle.flush()
            os.fsync(handle.fileno())
        temporary.replace(path)

    def deliver(self, transport: LmsTransport, max_attempts: int = 5,
                only: set[str] | None = None) -> list[dict[str, Any]]:
        """One delivery pass over pending messages. Returns one row per message
        tried: {message_id, outcome: sent|retry|failed, ...}. Safe to run from
        several processes at once: each message is claimed by an atomic rename."""
        rows: list[dict[str, Any]] = []
        if self.root.exists():                # a pass that died mid-send: re-queue after 10 min
            for stale in self.root.glob("*.sending"):
                try:
                    if time.time() - stale.stat().st_mtime > self.STALE_CLAIM:
                        os.rename(stale, stale.with_suffix(".json"))
                except OSError:
                    pass
        for path in self.pending_paths():
            claimed = path.with_suffix(".sending")
            try:
                os.rename(path, claimed)
            except OSError:
                continue                      # another pass took it
            message = LmsMessage.from_dict(json.loads(claimed.read_text(encoding="utf-8")))
            if only is not None and message.message_id not in only:
                os.rename(claimed, path)
                continue
            now = datetime.now(UTC).isoformat(timespec="seconds")
            tries = self.attempts(message.message_id)
            tries["count"] = int(tries.get("count", 0)) + 1
            tries["last_at"] = now
            try:
                receipt = transport.send(message)
            except DeliveryFailed as err:
                tries["last_error"] = str(err)
                give_up = (not err.retryable) or tries["count"] >= max_attempts
                if give_up:
                    self._write_json(self.root / self.FAILED / path.name, {
                        "message": message.to_dict(), "failed_at": now,
                        "attempts": tries["count"], "reason": str(err)})
                    claimed.unlink()
                    self._attempts_path(message.message_id).unlink(missing_ok=True)
                    rows.append({"message_id": message.message_id, "outcome": "failed",
                                 "attempts": tries["count"], "reason": str(err)})
                else:
                    self._write_json(self._attempts_path(message.message_id), tries)
                    os.rename(claimed, path)
                    rows.append({"message_id": message.message_id, "outcome": "retry",
                                 "attempts": tries["count"], "reason": str(err)})
                continue
            except Exception:
                os.rename(claimed, path)      # a bug, not a provider answer: keep it queued
                raise
            self._write_json(self.root / self.SENT / path.name, {
                "message": message.to_dict(), "delivered_at": now,
                "attempts": tries["count"], "receipt": receipt})
            claimed.unlink()
            self._attempts_path(message.message_id).unlink(missing_ok=True)
            rows.append({"message_id": message.message_id, "outcome": "sent",
                         "attempts": tries["count"], "receipt": receipt})
        return rows

    def counts(self) -> dict[str, int]:
        def n(sub: str) -> int:
            d = self.root / sub
            return len(list(d.glob("*.json"))) if d.exists() else 0
        return {"pending": len(self.pending_paths()), "sent": n(self.SENT), "failed": n(self.FAILED)}

    def status(self, provider: str = "moodle") -> dict[str, Any]:
        return {
            "provider_candidate": provider,
            "transport": ReservedTransport.name,
            "live_delivery": ReservedTransport.live_delivery,
            "queue_path": str(self.root.resolve()),
            "queued_messages": len(self.pending_paths()),
            "schema_version": SCHEMA_VERSION,
        }
