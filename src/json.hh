#pragma once
// Minimal JSON reader for the pinned Natural Earth / World Bank snapshots.
// No external dependency, no schema: a DOM with object lookup is enough for
// a file read once at startup.

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace json {

enum class Type { Null, Bool, Number, String, Array, Object };

struct Value {
    Type type = Type::Null;
    bool boolean = false;
    double number = 0.0;
    std::string string;
    std::vector<Value> array;
    std::vector<std::pair<std::string, Value>> object;

    bool isNull()   const { return type == Type::Null; }
    bool isNumber() const { return type == Type::Number; }
    bool isString() const { return type == Type::String; }
    bool isArray()  const { return type == Type::Array; }
    bool isObject() const { return type == Type::Object; }

    // Object member, or nullptr. Duplicate keys resolve to the first.
    const Value* get(std::string_view key) const;
    const Value& at(std::size_t i) const { return array[i]; }
    std::size_t size() const {
        return type == Type::Array ? array.size()
             : type == Type::Object ? object.size() : 0;
    }
};

// Parses exactly one JSON value; trailing whitespace is allowed, anything else
// is an error. On failure returns false and sets error with a byte offset.
bool parse(std::string_view text, Value& out, std::string& error);

}  // namespace json
