"""A shortened glossary line must not end inside **bold**, *italic* or `code`.

Found on the site's Vocabulary Index (2026-12-28): the entry "turn validity"
ended in "**so...", an opening bold mark printed as text.
"""
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve()
sys.path.insert(0, str(HERE.parents[1]))
import glossary_sync  # noqa: E402

GLOSSARY = HERE.parents[3] / "labtalk" / "ai_portal" / "AI_GLOSSARY_V1.md"


def _unbalanced(gloss: str) -> list[str]:
    bad = []
    for name, pattern in (("**", r"\*\*"), ("`", r"`"), ("*", r"(?<!\*)\*(?!\*)")):
        if len(re.findall(pattern, gloss)) % 2:
            bad.append(name)
    return bad


def test_no_shortened_line_ends_inside_a_mark():
    entries = glossary_sync.parse(GLOSSARY.read_text(encoding="utf-8"))
    assert entries
    cut = [(term, gloss) for _s, term, gloss, _h in entries if gloss.endswith("...")]
    assert cut, "expected at least one shortened entry"
    broken = {term: _unbalanced(gloss) for term, gloss in cut if _unbalanced(gloss)}
    assert not broken, broken


def test_turn_validity_is_whole_words():
    entries = glossary_sync.parse(GLOSSARY.read_text(encoding="utf-8"))
    gloss = next(g for _s, t, g, _h in entries if "turn validity" in t)
    assert not gloss.endswith("**so...")
    assert len(gloss) <= 220
