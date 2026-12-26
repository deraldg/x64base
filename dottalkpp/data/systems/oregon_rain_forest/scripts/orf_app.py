#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: gui
# layer: generator
# owns: the boat company's desktop app: its tables, captions, screens, menu and work forms, made from the company's own definitions
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: experimental
# entry: python -I orf_app.py [--check]
"""Write systems/oregon_rain_forest/app/{tables,display,screens,menu,work} (GENERATED; edit this, not them).

    python -I dottalkpp/data/systems/oregon_rain_forest/scripts/orf_app.py
    python -I dottalkpp/data/systems/oregon_rain_forest/scripts/orf_app.py --check

--check writes nothing and says which files are out of date; run_orf.ps1 does that. After a change, build the three
tables beside the CSV files too, from the data root: DOTSCRIPT systems/oregon_rain_forest/app/orf_app_design.dts

Where each part of the app is:
    orf_schema.py        the company's tables, which are the app's
    orf_app_reports.py   every list that is a question: its SELECT, and the captions of its columns
    orf_app_design.py    which list is on which screen, the buttons, the menu, and the boxes of each input form
    company_kit          app_maker.py writes the files, and app_lists.py has the lists any company can show
    app/work/work.py     what an input form does: a step of orf_loop.py or orf_office.py

No rows are committed: app/tables/make.py makes the year when the app first starts. PAYRATES and PAYLINES are left
out, because what a person is paid is nobody else's business. An empty V_* table stands for each list that is a
question; it only carries the captions.

Fictional company. Not affiliated with or endorsed by SAP SE.
"""
from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from orf_schema import T  # noqa: E402  (also puts the kit on the path)
from company_kit.app_maker import App  # noqa: E402
import orf_app_design as design  # noqa: E402
import orf_app_reports as reports  # noqa: E402

if __name__ == "__main__":
    raise SystemExit(App(Path(__file__).resolve().parents[1] / "app", "ORF", "boat company", T, reports, design).main())
