# @dottalk.file v1
# subsystem: pycrud
# layer: tool
# owns: SQLAlchemy engine and session factory for pydottalk_api
# project: project.pycrud
# lane:
# owner: member.derald
# status: experimental
# entry: imported, never run
# invoked_by: pycrud/pydottalk_api/app/main.py
from __future__ import annotations
from sqlalchemy import create_engine
from sqlalchemy.orm import sessionmaker
from app import models  # noqa: F401 (ensures models registry is imported)

def make_engine(url: str):
    eng = create_engine(url, future=True)
    return eng

def make_session_factory(eng):
    return sessionmaker(eng, expire_on_commit=False, future=True)
