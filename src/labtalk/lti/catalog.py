"""LabTalk content the LTI tool can offer through Deep Linking (AIF-194 L2).

No catalog of its own: the items come from the LabTalk registries that already
exist (dogfooding), so a lab or lesson added there shows up in the picker.

  labtalk/registries/labs.yaml      every lab
  labtalk/registries/lessons.yaml   lessons in the student lane

Each item carries a stable id (the registry id). Deep Linking sends that id to
the LMS as the custom parameter labtalk_item, and the LMS sends it back on every
launch of the activity it created.
"""

from __future__ import annotations

import re
from dataclasses import dataclass
from pathlib import Path

import yaml

REPO = Path(__file__).resolve().parents[3]
REGISTRIES = REPO / "labtalk" / "registries"
CUSTOM_KEY = "labtalk_item"


@dataclass(frozen=True)
class Item:
    id: str
    title: str
    kind: str        # "lab" | "lesson"
    status: str
    doc: str         # repo-relative path of the teaching document, or ""
    website_path: str

    def doc_exists(self) -> bool:
        return bool(self.doc) and (REPO / self.doc).is_file()

    def summary(self) -> str:
        """A short plain-text summary from the teaching document.

        The first prose paragraph after the title, skipping the metadata lines
        ("Status: draft", "Audience: ...") the LabTalk documents open with. A
        paragraph that ends with ":" takes the bullet list that follows it.
        """
        if not self.doc:
            return ""
        path = REPO / self.doc
        if not path.is_file():
            return ""
        meta = re.compile(r"^[A-Za-z][\w ()`/-]{0,30}:\s")
        para: list[str] = []
        bullets = False
        fence = False
        for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
            s = line.strip()
            if s.startswith("```"):
                fence = not fence
                if para:
                    break
                continue
            if fence:
                continue
            if bullets and not s:
                continue
            if bullets and s.startswith(("- ", "* ")):
                para.append(s[2:].strip() + ",")
                continue
            if not s or s.startswith(("#", "|", ">", "<!--", "---")) or meta.match(s) \
                    or (s.startswith(("- ", "* ")) and not bullets):
                if para:
                    break
                continue
            if bullets:
                break
            para.append(s)
            bullets = s.endswith(":")
        text = " ".join(para).rstrip(",").replace("`", "").replace("**", "")
        return text[:400] + ("..." if len(text) > 400 else "")


def _repo_relative(p: str, base: str = "") -> str:
    """Registry paths are absolute D:/code/ccode/... (labs) or LabTalk-relative (lessons)."""
    if not p:
        return ""
    p = p.replace("\\", "/")
    for marker in ("/ccode/",):
        if marker in p:
            return p.split(marker, 1)[1]
    return f"{base}/{p}" if base else p


def load_catalog(registries: Path = REGISTRIES) -> list[Item]:
    items: list[Item] = []
    labs = yaml.safe_load((registries / "labs.yaml").read_text(encoding="utf-8")) or {}
    for lab in labs.get("labs") or []:
        items.append(Item(
            id=str(lab["id"]), title=str(lab.get("title", lab["id"])), kind="lab",
            status=str(lab.get("status", "")),
            doc=_repo_relative(str(lab.get("lab_doc", ""))),
            website_path=str(lab.get("website_path", "")),
        ))
    lessons = yaml.safe_load((registries / "lessons.yaml").read_text(encoding="utf-8")) or {}
    for les in lessons.get("lessons") or []:
        if les.get("lane") != "student":
            continue
        items.append(Item(
            id=str(les["id"]), title=str(les.get("title", les["id"])), kind="lesson",
            status=str(les.get("status", "")),
            doc=_repo_relative(str(les.get("path", "")), base="labtalk"),
            website_path=str(les.get("website_path", "")),
        ))
    return items


def find(item_id: str, registries: Path = REGISTRIES) -> Item | None:
    for it in load_catalog(registries):
        if it.id == item_id:
            return it
    return None
