# tup_siblings_fixture -- DQ-0069 regression input

`TUPBAD.dbf` is a five-row dBASE III table with values its field types do not
allow: a number with a letter in it, a date in month 13 and a logical `Q`. The
engine refuses to store them, so `make_tupbad.py` writes the file byte by byte.
The TUPVALIDATE regression spec only reads it.
