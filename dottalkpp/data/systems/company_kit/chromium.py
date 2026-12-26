"""Print a page to PDF with Chromium, found the way the manual finds it: $X64BASE_CHROMIUM, or the newest one in the puppeteer cache."""
from __future__ import annotations

import os
import subprocess
import tempfile
from pathlib import Path

from . import Problem


def find_chromium():
    if os.environ.get("X64BASE_CHROMIUM"):
        return os.environ["X64BASE_CHROMIUM"]
    cache = Path.home() / ".cache" / "puppeteer"
    found = [p for kind in ("chromium", "chrome") for p in cache.glob(f"{kind}/*/chrome-*/chrome*") if p.name in ("chrome", "chrome.exe")]
    if not found:
        raise Problem('Chromium was not found. Install it with: npx @puppeteer/browsers install chromium@latest --path "$HOME/.cache/puppeteer", or set X64BASE_CHROMIUM')
    return str(max(found, key=lambda p: p.stat().st_mtime))


def print_pdf(target, page):
    target = Path(target).resolve()
    target.parent.mkdir(parents=True, exist_ok=True)
    target.unlink(missing_ok=True)
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as profile:
        args = [find_chromium(), "--headless", "--disable-gpu", f"--user-data-dir={profile}", "--no-pdf-header-footer", f"--print-to-pdf={target}", page.as_uri()]
        if hasattr(os, "geteuid") and os.geteuid() == 0:
            args.insert(1, "--no-sandbox")
        subprocess.run(args, check=True, timeout=180, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    if not target.exists():
        raise Problem(f"Chromium did not write {target}")
