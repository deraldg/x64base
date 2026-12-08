// @dottalk.file v1
// subsystem: cnx
// layer: header
// owns: the CNX container format: header, tag directory, raw block I/O (DEV-43)
// project: project.x64base.runtime
// lane: XIDX-TXN-02
// owner: member.derald
// status: supported

// src/cnx/cnx_file.hpp
#pragma once
// Compatibility shim: forward all includes to the public header.
// Do NOT reintroduce legacy members (m_path, TagMeta, Segment, etc).
#include "cnx/cnx.hpp"



