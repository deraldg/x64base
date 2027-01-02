// @dottalk.file v1
// subsystem: dot
// layer: helper
// owns: memo objects of a Dot program
// project: project.x64base.dotscript
// lane: AIF-224
// owner: member.derald
// status: experimental

#include "dot/dot_memo.hpp"

#include "dot/dot_minidb.hpp"
#include "dot/dot_query.hpp"
#include "memo/memo_object.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <utility>

namespace dottalk::dot {
namespace {

using dottalk::memo::MemoObjectClass;

const char* class_name(MemoObjectClass c)
{
    switch (c) {
    case MemoObjectClass::TextMemo: return "TextMemo";
    case MemoObjectClass::StructuredTextMemo: return "StructuredTextMemo";
    case MemoObjectClass::DocumentBlob: return "DocumentMemo";
    case MemoObjectClass::ImageBlob: return "ImageMemo";
    case MemoObjectClass::AudioBlob: return "AudioMemo";
    case MemoObjectClass::VideoBlob: return "VideoMemo";
    case MemoObjectClass::BinaryBlob: break;
    case MemoObjectClass::CompressedBlob: return "CompressedMemo";
    case MemoObjectClass::EncryptedBlob: return "EncryptedMemo";
    }
    return "BinaryMemo";
}

// The store keeps no content type, so the bytes say what they are.
std::string content_type(const std::string& bytes)
{
    std::string type = dottalk::memo::detect_content_type(bytes);
    const auto first = bytes.find_first_not_of(" \t\r\n");
    if (type == "text/plain" && first != std::string::npos && (bytes[first] == '{' || bytes[first] == '[') && nlohmann::json::accept(bytes))
        type = "application/json";
    return type;
}

class MemoValue final : public Object {
public:
    explicit MemoValue(std::string bytes)
        : bytes_(std::move(bytes)), type_(content_type(bytes_)), can_(dottalk::memo::capabilities_for_content_type(type_)) {}
    std::string title() const override { return class_name(dottalk::memo::classify_content_type(type_)); }
    Value get(const std::string& name) const override
    {
        if (name == "KIND") return title();
        if (name == "TYPE") return type_;
        if (name == "SIZE") return number(static_cast<long long>(bytes_.size()));
        return Object::get(name);
    }
    Value call(const std::string& name, const std::vector<Value>& args) override
    {
        if (name == "ASDATABASE") {
            if (!args.empty()) raise(Message::FuncParamCount, {{"name", name}, {"expected", "0"}, {"actual", std::to_string(args.size())}});
            return std::make_shared<MiniDb>(std::string(), bytes_);
        }
        const bool find = name == "FIND" && can_.searchable_text;
        const bool whole = name == "TEXT" && can_.text_displayable;
        if (!find && !whole && !(name == "LINES" && can_.line_pageable)) return Object::call(name, args);
        if (args.size() != (find ? 1u : 0u))
            raise(Message::FuncParamCount, {{"name", name}, {"expected", find ? "1" : "0"}, {"actual", std::to_string(args.size())}});
        if (whole) return bytes_;
        const std::string* wanted = nullptr;
        if (find) {
            if (is_null(args[0])) return {};
            wanted = std::get_if<std::string>(&args[0]);
            if (!wanted) wrong_kind("Find( )", args[0]);
        }
        auto lines = std::make_shared<Array>();
        long long at = 0;
        for (std::size_t from = 0; from < bytes_.size();) {
            const std::size_t end = std::min(bytes_.find('\n', from), bytes_.size());
            std::string line = bytes_.substr(from, end - from);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            from = end + 1;
            ++at;
            if (!find) lines->items.push_back(std::move(line));
            else if (line.find(*wanted) != std::string::npos) return number(at);
        }
        return find ? number(0) : Value(std::move(lines));
    }
private:
    const std::string bytes_;
    const std::string type_;
    const dottalk::memo::MemoCapabilities can_;
};

} // namespace

Value memo_object(const std::string& field, char type, const Value& bytes)
{
    if (std::string("MmGgPpWw").find(type) == std::string::npos) raise(Message::DotNotMemo, {{"name", field}});
    if (is_null(bytes)) return {};
    const auto* text = std::get_if<std::string>(&bytes);
    if (!text) wrong_kind("Memo( )", bytes);   // a value the program put there
    return std::make_shared<MemoValue>(*text);
}

std::string memo_field(const std::vector<Value>& args)
{
    if (args.size() != 1) raise(Message::FuncParamCount, {{"name", "MEMO"}, {"expected", "1"}, {"actual", std::to_string(args.size())}});
    const auto* name = std::get_if<std::string>(&args[0]);
    if (!name) wrong_kind("Memo( )", args[0]);
    return upper(*name);
}

} // namespace dottalk::dot
