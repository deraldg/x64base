# License texts vcpkg does not install in full

`tools/packaging/package_licenses.py` copies each outside piece's license from
the vcpkg tree the build used. A file here replaces the vcpkg text for a piece
whose installed file only points somewhere else. Never edit one: copy it
unchanged from the piece's own release, and copy it again when the version moves.

| File | Source | SHA-256 |
| --- | --- | --- |
| `pcre2.txt` | `LICENCE.md` of PCRE2 tag `pcre2-10.46` | `9cf7ac6976099a1d856826d3ef1b093bd6b84489dc6100628ac79e740cf9885a` |
