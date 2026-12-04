// @dottalk.file v1
// subsystem: xbase
// layer: implementation
// owns:
// project: project.x64base.runtime
// lane: AIF-070
// owner: member.derald
// status: experimental

#include "xbase/ole_unwrap.hpp"

#include <cctype>
#include <cstdint>

namespace xbase::ole {
namespace {

struct Cursor {
    const std::string& b;
    std::size_t at{0};
    bool u16(std::uint32_t& v) {
        if (at + 2 > b.size()) return false;
        v = std::uint32_t(static_cast<unsigned char>(b[at])) |
            (std::uint32_t(static_cast<unsigned char>(b[at + 1])) << 8);
        at += 2;
        return true;
    }
    bool u32(std::uint32_t& v) {
        if (at + 4 > b.size()) return false;
        v = 0;
        for (int i = 0; i < 4; ++i)
            v |= std::uint32_t(static_cast<unsigned char>(b[at + i])) << (8 * i);
        at += 4;
        return true;
    }
    bool take(std::size_t n, std::string& out) {
        if (n > b.size() - at) return false;
        out.assign(b, at, n);
        at += n;
        return true;
    }
    bool lpas(std::string& out) {            // u32 length incl. NUL, then bytes
        std::uint32_t n = 0;
        if (!u32(n) || !take(n, out)) return false;
        const auto z = out.find('\0');
        if (z != std::string::npos) out.resize(z);
        return true;
    }
    bool cstr(std::string& out) {            // NUL-terminated
        const auto z = b.find('\0', at);
        if (z == std::string::npos) return false;
        out.assign(b, at, z - at);
        at = z + 1;
        return true;
    }
};

std::string lower(std::string s) {
    for (auto& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

Unwrapped fail(Unwrapped u, std::string why) {
    u.ok = false;
    u.error = std::move(why);
    return u;
}

Unwrapped unwrap_bmp(Unwrapped u, const std::string& native) {
    if (native.size() < 14 || native[0] != 'B' || native[1] != 'M')
        return fail(std::move(u), "PBrush object does not hold a BMP");
    Cursor c{native, 2};
    std::uint32_t size = 0;
    c.u32(size);
    if (size < 14 || size > native.size())
        return fail(std::move(u), "BMP size field " + std::to_string(size) +
                    " does not fit the " + std::to_string(native.size()) + "-byte object");
    u.ok = true;
    u.kind = "BMP";
    u.bytes.assign(native, 0, size);
    return u;
}

Unwrapped unwrap_package(Unwrapped u, const std::string& native) {
    Cursor c{native};
    std::uint32_t sig = 0;
    // Some writers prefix the stream with its total size; accept either.
    if (!c.u16(sig)) return fail(std::move(u), "Package object is empty");
    if (sig != 2) {
        c.at = 4;
        if (!c.u16(sig) || sig != 2)
            return fail(std::move(u), "Package object has no 0x0002 header");
    }
    std::string label, path, temp, data;
    std::uint32_t reserved = 0, temp_len = 0, data_len = 0;
    if (!c.cstr(label) || !c.cstr(path) || !c.u32(reserved) ||
        !c.u32(temp_len) || !c.take(temp_len, temp) || !c.u32(data_len) ||
        !c.take(data_len, data))
        return fail(std::move(u), "Package object is truncated or not an embedded file");
    const auto slash = path.find_last_of("\\/");
    u.file_name = slash == std::string::npos ? path : path.substr(slash + 1);
    if (u.file_name.empty()) u.file_name = label;
    u.ok = true;
    u.kind = "packaged file";
    u.bytes = std::move(data);
    return u;
}

} // namespace

Unwrapped unwrap_general(const std::string& value)
{
    Unwrapped u;
    Cursor c{value};
    std::uint32_t sig = 0, header = 0;
    if (!c.u16(sig) || sig != 0x1C15)
        return fail(std::move(u), "not an OLE object (no 0x1C15 header)");
    if (!c.u16(header) || header < 4 || header > value.size())
        return fail(std::move(u), "OLE header size is out of range");
    c.at = header;

    std::uint32_t version = 0, format = 0;
    if (!c.u32(version) || !c.u32(format))
        return fail(std::move(u), "OLE1 object header is truncated");
    if (format != 2)
        return fail(std::move(u), "OLE object is not embedded (format " +
                    std::to_string(format) + "); there is no file inside");
    std::string topic, item;
    if (!c.lpas(u.class_name) || !c.lpas(topic) || !c.lpas(item))
        return fail(std::move(u), "OLE1 class/topic/item names are truncated");

    std::uint32_t native_len = 0;
    std::string native;
    if (!c.u32(native_len) || !c.take(native_len, native))
        return fail(std::move(u), "OLE1 native data is truncated");

    const std::string cls = lower(u.class_name);
    if (cls == "pbrush") return unwrap_bmp(std::move(u), native);
    if (cls == "package") return unwrap_package(std::move(u), native);
    return fail(std::move(u), "OLE class '" + u.class_name +
                "' holds data only its own program can read; use RAW for the stored object");
}

} // namespace xbase::ole
