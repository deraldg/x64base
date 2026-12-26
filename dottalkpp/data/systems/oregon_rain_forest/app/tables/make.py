#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: gui
# layer: tool
# owns: the rows the boat company's app starts with: the generated year, without what people are paid
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: experimental
# entry: python -I make.py
"""Make app/feed, the rows orf_app_tables.dts loads. The launcher runs this before it builds the app's tables.

It runs the company's own generator into a temporary folder, writes the feeds, and checks them against the recorded
year (recorded/s4style_contract.json). PAYRATES and PAYLINES stay out: what a person is paid is nobody else's business.
About 5 seconds, and nothing at all when feed/ already holds the recorded year. git ignores feed/.
"""
from __future__ import annotations

import sys
from pathlib import Path

ORF = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ORF.parent))
from company_kit import app_rows  # noqa: E402

if __name__ == "__main__":
    raise SystemExit(app_rows.main(ORF, "generate_orf.py", "orf_feeds.py"))
