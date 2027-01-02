// @dottalk.file v1
// subsystem: memo
// layer: helper
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#include "memo/memo_object.hpp"

#include <algorithm>
#include <cctype>
#include <utility>

namespace dottalk::memo {
namespace {

static std::string lower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}

static bool starts_with(const std::string& s, const std::string& prefix)
{
    return s.rfind(prefix, 0) == 0;
}

} // namespace

std::string normalize_content_type(const std::string& content_type)
{
    std::string t = lower(content_type);
    const std::size_t semi = t.find(';');
    if (semi != std::string::npos) t = t.substr(0, semi);
    if (t.empty()) return "application/octet-stream";
    return t;
}

bool is_text_content_type(const std::string& content_type)
{
    const std::string t = normalize_content_type(content_type);
    return starts_with(t, "text/") ||
           t == "application/json" ||
           t == "application/xml" ||
           t == "application/xhtml+xml";
}

MemoObjectClass classify_content_type(const std::string& content_type)
{
    const std::string t = normalize_content_type(content_type);

    if (starts_with(t, "text/")) return MemoObjectClass::TextMemo;
    if (t == "application/json" || t == "application/xml" || t == "application/xhtml+xml")
        return MemoObjectClass::StructuredTextMemo;
    if (t == "application/pdf") return MemoObjectClass::DocumentBlob;
    if (starts_with(t, "image/")) return MemoObjectClass::ImageBlob;
    if (starts_with(t, "audio/")) return MemoObjectClass::AudioBlob;
    if (starts_with(t, "video/")) return MemoObjectClass::VideoBlob;
    if (t == "application/zip" || t == "application/gzip") return MemoObjectClass::CompressedBlob;
    if (t == "application/encrypted") return MemoObjectClass::EncryptedBlob;
    return MemoObjectClass::BinaryBlob;
}

MemoCapabilities capabilities_for_content_type(const std::string& content_type)
{
    const std::string t = normalize_content_type(content_type);
    MemoCapabilities c;

    if (is_text_content_type(t)) {
        c.text_displayable = true;
        c.line_pageable = true;
        c.searchable_text = true;
    }

    if (t == "application/pdf" || starts_with(t, "image/") ||
        starts_with(t, "audio/") || starts_with(t, "video/")) {
        c.externally_openable = true;
    }

    if (starts_with(t, "audio/") || starts_with(t, "video/")) {
        c.text_displayable = false;
        c.line_pageable = false;
        c.searchable_text = false;
    }

    return c;
}

// A Windows bitmap without its 14-byte "BM" file header, as Xbase++ tables keep
// it: a 40-byte BITMAPINFOHEADER, one plane, a real colour depth.
static bool bare_bitmap(const std::string& b)
{
    if (b.size() < 40) return false;
    const auto at = [&b](std::size_t i) { return static_cast<unsigned char>(b[i]); };
    if (at(0) != 40 || at(1) != 0 || at(2) != 0 || at(3) != 0) return false;
    if (at(12) != 1 || at(13) != 0 || at(15) != 0) return false;
    switch (at(14)) {
        case 1: case 4: case 8: case 16: case 24: case 32: return true;
        default: return false;
    }
}

std::string detect_content_type(const std::string& bytes)
{
    using namespace std::string_literals;
    const auto starts = [&](const std::string& with, std::size_t at = 0) { return bytes.compare(at, with.size(), with) == 0; };
    const auto last = bytes.find_last_not_of('\0');
    const bool text = last == std::string::npos ? bytes.empty() : std::min(bytes.find('\0'), last) == last;

    static const std::pair<std::string, const char*> known[] = {
        {"\x89PNG\r\n\x1a\n"s, "image/png"}, {"\xFF\xD8\xFF"s, "image/jpeg"},
        {"%PDF-"s, "application/pdf"}, {"PK\x03\x04"s, "application/zip"}, {"\x1f\x8b\x08"s, "application/gzip"},
        {"MINIDB 1\n"s, "application/x-x64base-minidb"},
    };
    for (const auto& [with, type] : known) if (starts(with)) return type;
    if (!text) {   // these start as a text can start, too
        static const std::pair<std::string, const char*> more[] = {
            {"GIF87a"s, "image/gif"}, {"GIF89a"s, "image/gif"}, {"II*\0"s, "image/tiff"}, {"MM\0*"s, "image/tiff"},
            {"OggS"s, "audio/ogg"}, {"fLaC"s, "audio/flac"}, {"ID3"s, "audio/mpeg"},
        };
        for (const auto& [with, type] : more) if (starts(with)) return type;
        if (starts("RIFF") && bytes.size() >= 12) {
            if (starts("WEBP", 8)) return "image/webp";
            if (starts("WAVE", 8)) return "audio/wav";
            if (starts("AVI ", 8)) return "video/x-msvideo";
        }
        if (starts("BM") || bare_bitmap(bytes)) return "image/bmp";
        if (bytes.size() >= 12 && starts("ftyp", 4)) return "video/mp4";
        return "application/octet-stream";
    }
    const auto first = bytes.find_first_not_of(" \t\r\n");
    const std::string head = first == std::string::npos ? std::string() : lower(bytes.substr(first, 14));
    if (starts_with(head, "<?xml")) return "application/xml";
    if (starts_with(head, "<!doctype html") || starts_with(head, "<html")) return "text/html";
    return "text/plain";
}

} // namespace dottalk::memo
