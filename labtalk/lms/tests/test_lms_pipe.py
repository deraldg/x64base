from __future__ import annotations

import json
import sys
import tempfile
import unittest
from pathlib import Path

CCODE_ROOT = Path(__file__).resolve().parents[3]
SRC_ROOT = CCODE_ROOT / "src"
if str(SRC_ROOT) not in sys.path:
    sys.path.insert(0, str(SRC_ROOT))

from labtalk.lms.pipe import (  # noqa: E402
    DeliveryFailed,
    FileOutbox,
    LmsMessage,
    ReservedTransport,
    TransportNotConfigured,
)


class FileOutboxTests(unittest.TestCase):
    def test_enqueue_round_trips_a_versioned_message(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            outbox = FileOutbox(Path(directory))
            message = LmsMessage(
                operation="course.preview",
                subject={"course_key": "database-literacy"},
                payload={"title": "Database Literacy Starter"},
            )

            path = outbox.enqueue(message)
            stored = json.loads(path.read_text(encoding="utf-8"))

            self.assertEqual("labtalk.lms.message.v1", stored["schema_version"])
            self.assertEqual(message, outbox.pending_messages()[0])
            self.assertEqual(1, outbox.status()["queued_messages"])

    def test_rejects_an_empty_operation(self) -> None:
        with self.assertRaisesRegex(ValueError, "operation"):
            LmsMessage(operation=" ", subject={}, payload={}).validate()

    def test_reserved_transport_never_delivers(self) -> None:
        message = LmsMessage(operation="course.preview", subject={}, payload={})

        with self.assertRaises(TransportNotConfigured):
            ReservedTransport().send(message)


class _Transport:
    """Scripted transport: each send pops the next outcome (a receipt or an exception)."""

    def __init__(self, *outcomes):
        self.outcomes = list(outcomes)
        self.sent = []

    def send(self, message):
        self.sent.append(message.message_id)
        out = self.outcomes.pop(0)
        if isinstance(out, Exception):
            raise out
        return out


def _msg(corr="c-1"):
    return LmsMessage(operation="lti.ags.score", subject={"k": 1}, payload={"v": 1},
                      provider="lti", correlation_id=corr)


class DeliveryTests(unittest.TestCase):
    """Slice L3 (AIF-194): receipts, retry, idempotency for the outbox."""

    def setUp(self) -> None:
        self._dir = tempfile.TemporaryDirectory()
        self.outbox = FileOutbox(Path(self._dir.name))

    def tearDown(self) -> None:
        self._dir.cleanup()

    def test_sent_message_carries_its_receipt(self) -> None:
        m = _msg()
        self.outbox.enqueue(m)
        rows = self.outbox.deliver(_Transport({"accepted": True}))
        self.assertEqual([r["outcome"] for r in rows], ["sent"])
        self.assertEqual(self.outbox.counts(), {"pending": 0, "sent": 1, "failed": 0})
        record = json.loads(next((self.outbox.root / "sent").glob("*.json")).read_text())
        self.assertEqual(record["receipt"], {"accepted": True})
        self.assertEqual(record["message"]["message_id"], m.message_id)

    def test_retryable_failure_stays_queued_then_sends(self) -> None:
        m = _msg()
        self.outbox.enqueue(m)
        t = _Transport(DeliveryFailed("network: timeout"), {"accepted": True})
        self.assertEqual(self.outbox.deliver(t)[0]["outcome"], "retry")
        self.assertEqual(self.outbox.attempts(m.message_id)["count"], 1)
        self.assertEqual(self.outbox.counts()["pending"], 1)
        row = self.outbox.deliver(t)[0]
        self.assertEqual((row["outcome"], row["attempts"]), ("sent", 2))
        self.assertEqual(self.outbox.attempts(m.message_id), {"count": 0})

    def test_refusal_fails_at_once_with_reason(self) -> None:
        self.outbox.enqueue(_msg())
        row = self.outbox.deliver(_Transport(DeliveryFailed("HTTP 400: bad", retryable=False)))[0]
        self.assertEqual(row["outcome"], "failed")
        self.assertEqual(self.outbox.counts(), {"pending": 0, "sent": 0, "failed": 1})
        record = json.loads(next((self.outbox.root / "failed").glob("*.json")).read_text())
        self.assertEqual(record["reason"], "HTTP 400: bad")

    def test_gives_up_after_max_attempts(self) -> None:
        self.outbox.enqueue(_msg())
        t = _Transport(*[DeliveryFailed("down")] * 3)
        outcomes = [self.outbox.deliver(t, max_attempts=3)[0]["outcome"] for _ in range(3)]
        self.assertEqual(outcomes, ["retry", "retry", "failed"])

    def test_enqueue_once_is_idempotent_across_states(self) -> None:
        first, new = self.outbox.enqueue_once(_msg("same"))
        self.assertTrue(new)
        self.assertFalse(self.outbox.enqueue_once(_msg("same"))[1])
        self.outbox.deliver(_Transport({"ok": 1}))
        path, new = self.outbox.enqueue_once(_msg("same"))
        self.assertFalse(new)
        self.assertEqual(self.outbox.find_correlation("same")[0], "sent")
        with self.assertRaises(ValueError):
            self.outbox.enqueue_once(_msg(None))

    def test_claimed_message_is_not_sent_twice(self) -> None:
        self.outbox.enqueue(_msg())
        path = self.outbox.pending_paths()[0]
        path.rename(path.with_suffix(".sending"))       # another pass holds it
        self.assertEqual(self.outbox.deliver(_Transport()), [])
        self.assertEqual(self.outbox.find_correlation("c-1")[0], "sending")

    def test_stale_claim_is_requeued(self) -> None:
        import os
        import time
        self.outbox.enqueue(_msg())
        path = self.outbox.pending_paths()[0]
        claimed = path.with_suffix(".sending")
        path.rename(claimed)
        old = time.time() - FileOutbox.STALE_CLAIM - 5
        os.utime(claimed, (old, old))
        self.assertEqual(self.outbox.deliver(_Transport({"ok": 1}))[0]["outcome"], "sent")

    def test_transport_bug_keeps_message_queued(self) -> None:
        self.outbox.enqueue(_msg())
        with self.assertRaises(KeyError):
            self.outbox.deliver(_Transport(KeyError("bug")))
        self.assertEqual(self.outbox.counts()["pending"], 1)

    def test_only_filter_leaves_others_pending(self) -> None:
        a, b = _msg("a"), _msg("b")
        self.outbox.enqueue(a)
        self.outbox.enqueue(b)
        rows = self.outbox.deliver(_Transport({"ok": 1}), only={b.message_id})
        self.assertEqual([r["message_id"] for r in rows], [b.message_id])
        self.assertEqual(self.outbox.counts(), {"pending": 1, "sent": 1, "failed": 0})


if __name__ == "__main__":
    unittest.main()
