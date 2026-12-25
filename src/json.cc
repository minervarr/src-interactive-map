#include "json.hh"

#include <charconv>
#include <cstdint>
#include <system_error>

namespace json {

const Value* Value::get(std::string_view key) const {
    if (type != Type::Object) return nullptr;
    for (const auto& [k, v] : object)
        if (k == key) return &v;
    return nullptr;
}

namespace {

class Parser {
public:
    Parser(std::string_view text, std::string& error)
        : text_(text), error_(error) {}

    bool run(Value& out) {
        skipWs();
        if (!value(out)) return false;
        skipWs();
        if (pos_ != text_.size()) return fail("trailing characters");
        return true;
    }

private:
    bool fail(const char* what) {
        if (error_.empty()) {
            error_ = std::string(what) + " at byte " + std::to_string(pos_);
        }
        return false;
    }

    void skipWs() {
        while (pos_ < text_.size()) {
            char c = text_[pos_];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') ++pos_;
            else break;
        }
    }

    bool literal(std::string_view lit) {
        if (text_.substr(pos_, lit.size()) != lit) return fail("bad literal");
        pos_ += lit.size();
        return true;
    }

    bool value(Value& out) {
        if (++depth_ > 256) return fail("nesting too deep");
        if (pos_ >= text_.size()) return fail("unexpected end");

        bool ok = false;
        switch (text_[pos_]) {
            case '{': ok = object(out); break;
            case '[': ok = array(out); break;
            case '"': out.type = Type::String; ok = string(out.string); break;
            case 't': out.type = Type::Bool; out.boolean = true;  ok = literal("true"); break;
            case 'f': out.type = Type::Bool; out.boolean = false; ok = literal("false"); break;
            case 'n': out.type = Type::Null; ok = literal("null"); break;
            default:  ok = number(out); break;
        }
        --depth_;
        return ok;
    }

    bool object(Value& out) {
        out.type = Type::Object;
        ++pos_;  // {
        skipWs();
        if (pos_ < text_.size() && text_[pos_] == '}') { ++pos_; return true; }
        for (;;) {
            skipWs();
            std::string key;
            if (pos_ >= text_.size() || text_[pos_] != '"') return fail("expected key");
            if (!string(key)) return false;
            skipWs();
            if (pos_ >= text_.size() || text_[pos_] != ':') return fail("expected ':'");
            ++pos_;
            skipWs();
            Value v;
            if (!value(v)) return false;
            out.object.emplace_back(std::move(key), std::move(v));
            skipWs();
            if (pos_ < text_.size() && text_[pos_] == ',') { ++pos_; continue; }
            if (pos_ < text_.size() && text_[pos_] == '}') { ++pos_; return true; }
            return fail("expected ',' or '}'");
        }
    }

    bool array(Value& out) {
        out.type = Type::Array;
        ++pos_;  // [
        skipWs();
        if (pos_ < text_.size() && text_[pos_] == ']') { ++pos_; return true; }
        for (;;) {
            skipWs();
            Value v;
            if (!value(v)) return false;
            out.array.push_back(std::move(v));
            skipWs();
            if (pos_ < text_.size() && text_[pos_] == ',') { ++pos_; continue; }
            if (pos_ < text_.size() && text_[pos_] == ']') { ++pos_; return true; }
            return fail("expected ',' or ']'");
        }
    }

    static void appendUtf8(std::string& s, uint32_t cp) {
        if (cp <= 0x7F) {
            s.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FF) {
            s.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            s.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp <= 0xFFFF) {
            s.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            s.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            s.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            s.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            s.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            s.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            s.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }

    bool hex4(uint32_t& out) {
        if (pos_ + 4 > text_.size()) return fail("short \\u escape");
        out = 0;
        for (int i = 0; i < 4; ++i) {
            char c = text_[pos_++];
            out <<= 4;
            if (c >= '0' && c <= '9') out |= uint32_t(c - '0');
            else if (c >= 'a' && c <= 'f') out |= uint32_t(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') out |= uint32_t(c - 'A' + 10);
            else return fail("bad hex digit");
        }
        return true;
    }

    bool string(std::string& out) {
        ++pos_;  // opening quote
        out.clear();
        while (pos_ < text_.size()) {
            unsigned char c = static_cast<unsigned char>(text_[pos_++]);
            if (c == '"') return true;
            if (c != '\\') { out.push_back(static_cast<char>(c)); continue; }
            if (pos_ >= text_.size()) return fail("unterminated escape");
            char e = text_[pos_++];
            switch (e) {
                case '"':  out.push_back('"');  break;
                case '\\': out.push_back('\\'); break;
                case '/':  out.push_back('/');  break;
                case 'b':  out.push_back('\b'); break;
                case 'f':  out.push_back('\f'); break;
                case 'n':  out.push_back('\n'); break;
                case 'r':  out.push_back('\r'); break;
                case 't':  out.push_back('\t'); break;
                case 'u': {
                    uint32_t cp = 0;
                    if (!hex4(cp)) return false;
                    if (cp >= 0xD800 && cp <= 0xDBFF) {
                        if (pos_ + 6 > text_.size() || text_[pos_] != '\\' ||
                            text_[pos_ + 1] != 'u')
                            return fail("unpaired surrogate");
                        pos_ += 2;
                        uint32_t lo = 0;
                        if (!hex4(lo)) return false;
                        if (lo < 0xDC00 || lo > 0xDFFF)
                            return fail("bad low surrogate");
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    }
                    appendUtf8(out, cp);
                    break;
                }
                default: return fail("unknown escape");
            }
        }
        return fail("unterminated string");
    }

    bool number(Value& out) {
        const char* begin = text_.data() + pos_;
        const char* end   = text_.data() + text_.size();
        double d = 0.0;
        auto r = std::from_chars(begin, end, d);
        if (r.ec != std::errc() || r.ptr == begin) return fail("expected value");
        pos_ = static_cast<std::size_t>(r.ptr - text_.data());
        out.type = Type::Number;
        out.number = d;
        return true;
    }

    std::string_view text_;
    std::string& error_;
    std::size_t pos_ = 0;
    int depth_ = 0;
};

}  // namespace

bool parse(std::string_view text, Value& out, std::string& error) {
    error.clear();
    Parser p(text, error);
    return p.run(out);
}

}  // namespace json
