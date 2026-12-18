# @dottalk.file v1
# subsystem: bindings
# layer: tool
# owns: the small Table wrapper (open, fields, navigation, record as dict) over the pydottalk DbArea
# project: project.x64base.runtime
# lane: AIF-119
# owner: member.derald
# status: candidate
# entry: imported, never run
# invoked_by: bindings/pydottalk/src/test_table.py
from typing import Any, Dict, List, Optional, Iterator

from pydottalk import Dbf  # alias to xbase.DbArea


class Table:
    def __init__(self, path: str):
        self._path = path
        self._a = Dbf()
        self._open = False

    # ---- lifecycle ----

    def open(self) -> None:
        self._a.open(self._path)
        self._open = True

    def close(self) -> None:
        if self._open:
            self._a.close()
            self._open = False

    def is_open(self) -> bool:
        return self._open and self._a.isOpen()

    # ---- metadata ----

    def field_names(self) -> List[str]:
        return [f["name"] for f in self._a.fields()]

    def fields(self) -> List[Dict[str, Any]]:
        return list(self._a.fields())

    def field_count(self) -> int:
        return self._a.fieldCount()

    def rec_count(self) -> int:
        return self._a.recCount()

    def recno(self) -> int:
        return self._a.recno()

    # ---- navigation ----

    def top(self) -> None:
        self._a.top()

    def bottom(self) -> None:
        self._a.bottom()

    def goto(self, recno: int) -> None:
        self._a.gotoRec(recno)

    def skip(self, n: int = 1) -> None:
        self._a.skip(n)

    def bof(self) -> bool:
        return self._a.bof()

    def eof(self) -> bool:
        return self._a.eof()

    # ---- record access ----

    def read(self) -> Dict[str, Any]:
        """Return the current record as a name-keyed dict."""
        if hasattr(self._a, "read_record"):
            return dict(self._a.read_record())
        self._a.readCurrent()
        return {name: self.get(name) for name in self.field_names()}

    def get(self, field_name: str) -> Any:
        if hasattr(self._a, "get_field"):
            return self._a.get_field(field_name)
        idx = self._field_index(field_name)
        return self._a.get(idx)

    def set(self, field_name: str, value: Any) -> None:
        if hasattr(self._a, "set_field"):
            self._a.set_field(field_name, value)
            return
        idx = self._field_index(field_name)
        self._a.set(idx, value)

    def memo_text(self, field_name: str) -> Any:
        if hasattr(self._a, "get_memo_text"):
            return self._a.get_memo_text(field_name)
        return self.get(field_name)

    # DQ-0084 B4: a BLOB (x64 type W) is bytes; b"" is the empty BLOB, None is NULL.
    def blob(self, field_name: str) -> Optional[bytes]:
        return self._a.get_blob(field_name)

    def set_blob(self, field_name: str, data: Optional[bytes]) -> None:
        # Stores the bytes and writes the record (no separate write() needed).
        self._a.set_blob(field_name, data)

    def write(self) -> None:
        self._a.writeCurrent()

    def update(self, values: Dict[str, Any]) -> None:
        for k, v in values.items():
            self.set(k, v)
        self.write()

    # ---- mutation ----

    def append_blank(self) -> int:
        self._a.appendBlank()
        return self._a.recno()

    def delete(self) -> None:
        self._a.deleteCurrent()

    def is_deleted(self) -> bool:
        return self._a.isDeleted()

    # ---- iteration ----

    def records(
        self,
        limit: Optional[int] = None,
        *,
        skip_deleted: bool = True,
    ) -> Iterator[Dict[str, Any]]:
        if hasattr(self._a, "scan_records"):
            rows = self._a.scan_records(skip_deleted=skip_deleted)
            for i, row in enumerate(rows):
                if limit is not None and i >= limit:
                    break
                yield dict(row)
            return

        self.top()
        count = 0
        while not self.eof():
            if not skip_deleted or not self.is_deleted():
                yield self.read()
                count += 1
                if limit is not None and count >= limit:
                    break
            self.skip(1)

    # ---- helpers ----

    def _field_index(self, name: str) -> int:
        names = self.field_names()
        for i, n in enumerate(names):
            if n.upper() == name.upper():
                return i + 1  # xbase is 1-based
        raise KeyError(f"Field not found: {name}")