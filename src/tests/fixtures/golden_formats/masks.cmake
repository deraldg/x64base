# @dottalk.file v1
# subsystem: xbase
# layer: test
# owns: the declared volatile byte ranges of the golden-bytes format fixtures
# project: project.x64base.mainframe
# lane: AIF-186
# owner: member.derald
# status: experimental
#
# AIF-186 golden bytes: the VOLATILE byte ranges, compared as "any value".
#
# Each entry: "<file regex>|<offset>|<length>|<why, with the source that writes it>".
# Every entry was either seen to change between two runs a few seconds apart
# (measured 2026-12-09, MSVC Release, Windows x64, worktree at d7c83d963) or is
# a calendar date that a same-day double run cannot reveal (read in source).
# Adding an entry hides bytes from the test: it needs the same evidence.

set(GOLDEN_MASKS
  # dBASE/VFP/x64 header bytes 1-3: last-update date YY MM DD, local clock.
  # src/xbase/dbf_create.cpp:186-197 (and :380, :551 for the other flavors).
  "[.]dbf$|1|3|DBF header last-update date (local clock)"
  # CNX tag directory: TagDirEntry.updated_ts (uint64, natural alignment, 96-byte
  # entries starting at 4096, updated_ts at +88). src/cnx/cnx_file.cpp:371,
  # src/xindex/cnx_backend.cpp:504,806. Measured: bytes 4184 and 4280 changed.
  "GI_DB3[.]cnx$|4184|8|CNX tag 1 updated_ts (unix seconds)"
  "GI_DB3[.]cnx$|4280|8|CNX tag 2 updated_ts (unix seconds)"
)
