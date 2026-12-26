#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: gui
# layer: generator
# owns: the creamery's desktop app: its tables, captions, screens, menu and work forms, made from the company's own definitions
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: experimental
# entry: python -I ltc_app.py [--check]
"""Write systems/long_tom_creamery/app/{tables,display,screens,menu,work} (GENERATED; edit this, not them).

    python -I dottalkpp/data/systems/long_tom_creamery/scripts/ltc_app.py
    python -I dottalkpp/data/systems/long_tom_creamery/scripts/ltc_app.py --check

--check writes nothing and says which files are out of date. After a change, build the three tables beside the CSV files too, from the data root:
DOTSCRIPT systems/long_tom_creamery/app/ltc_app_design.dts

Where each part of the app is:
    ltc_schema.py        the company's tables, which are the app's
    ltc_app_reports.py   the lists only a creamery has: each one's SELECT, and the captions of its columns
    ltc_app_design.py    which list is on which screen, the buttons, the menu, and the boxes of each input form
    company_kit          app_maker.py writes the files, and app_lists.py has the lists any company can show
    app/work/work.py     what an input form does: a step of ltc_office.py

Fictional company. Not affiliated with or endorsed by SAP SE, or by any real creamery.
"""
from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from ltc_schema import T  # noqa: E402  (also puts the kit on the path)
from company_kit.app_maker import App  # noqa: E402
import ltc_app_design as design  # noqa: E402
import ltc_app_reports as reports  # noqa: E402

if __name__ == "__main__":
    raise SystemExit(App(Path(__file__).resolve().parents[1] / "app", "LTC", "creamery", T, reports, design).main())
