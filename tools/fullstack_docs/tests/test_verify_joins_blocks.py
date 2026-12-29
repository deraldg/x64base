"""The verify stage joins every usage block a file holds for one command.

Full-stack run 6c (2026-12-29) stopped at verify with two false mismatches for
DOTSCRIPT: src/cli/cmd_dotscript.cpp holds two blocks for that command, the
HELP store keeps their lines as one run per topic and kind, and the stage
compared each block alone against the joined text.
"""
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(HERE.parent))

import contract_inventory as ci  # noqa: E402
import run_fullstack_docs as rf  # noqa: E402

KIND = {"USAGE": "USAGE", "SYNTAX": "USAGE", "NOTES": "NOTE"}


class _C:
    def __init__(self, key, sections):
        self.key, self.sections = key, sections


def test_two_blocks_for_one_command_are_joined_in_order():
    got = rf._joined_sections(
        [_C("DOT|X", {"USAGE": ["X A"], "NOTES": ["first"]}),
         _C("DOT|Y", {"USAGE": ["Y"]}),
         _C("DOT|X", {"USAGE": ["X B"], "NOTES": ["second"]})], KIND)
    assert got["DOT|X"] == {"USAGE": ["X A", "X B"], "NOTE": ["first", "second"]}
    assert got["DOT|Y"] == {"USAGE": ["Y"]}


def test_two_section_names_of_one_store_kind_are_joined():
    got = rf._joined_sections([_C("DOT|X", {"USAGE": ["a"], "SYNTAX": ["b"]})], KIND)
    assert got["DOT|X"] == {"USAGE": ["a", "b"]}


def test_a_block_without_a_key_is_left_out():
    assert rf._joined_sections([_C("", {"USAGE": ["a"]})], KIND) == {}


def test_the_real_two_block_file_gives_one_entry():
    path = "src/cli/cmd_dotscript.cpp"
    blocks = [c for c in ci.contracts_in_text(path, (ROOT / path).read_text(encoding="utf-8", errors="replace"))
              if c.key == "DOT|DOTSCRIPT"]
    assert len(blocks) >= 2, "the case this test guards has gone; pick another two-block file"
    joined = rf._joined_sections(blocks, KIND)["DOT|DOTSCRIPT"]
    for k, lines in joined.items():
        parts = [c.sections[s] for c in blocks for s in c.sections if KIND.get(s, s) == k]
        assert lines == [line for part in parts for line in part]
    shared = [k for k in joined if sum(1 for c in blocks for s in c.sections if KIND.get(s, s) == k) > 1]
    assert shared, "no section kind is in both blocks any more; the join is not exercised"
