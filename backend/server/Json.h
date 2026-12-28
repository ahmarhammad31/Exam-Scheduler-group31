#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <type_traits>
#include <utility>

#include "../ds/DynamicArray.h"

// One JSON value: null, true/false, a whole number, text, a list or an object.
// Lists and objects hold more Json values inside them, so the whole message is a tree.
//
//   Json reply = Json::object();
//   reply.set("name", "Sara").set("duties", 5);
//   reply.toText()   gives   {"name":"Sara","duties":5}
class Json {
public:
    enum class Kind : std::uint8_t { Null, Bool, Number, Text, List, Object };

    Json() = default;  // null
    Json(const char* text) : kind_(Kind::Text), text_(text) {}
    Json(std::string text) : kind_(Kind::Text), text_(std::move(text)) {}

    // Every integer type and bool. A double or a pointer does not compile, instead of turning into "true".
    template <typename Whole, typename = std::enable_if_t<std::is_integral_v<Whole>>>
    Json(Whole value)
        : kind_(std::is_same_v<Whole, bool> ? Kind::Bool : Kind::Number), number_(static_cast<std::int64_t>(value)) {}

    static Json list();
    static Json object();

    // Reads a request from the browser. Throws RequestError 400 if it is not valid JSON or is too big.
    static Json parse(const std::string& text);

    // Writes this value as JSON. O(length of the result)
    std::string toText() const;

    // Building. push adds to a list, set adds or replaces a field of an object.
    Json& push(Json value);
    Json& set(const std::string& name, Json value);

    // Reading a request. If the field is missing or has another type, these throw RequestError 400
    // with a message that names the field.
    std::string text(const std::string& name) const;
    std::int64_t number(const std::string& name) const;
    bool flag(const std::string& name) const;

    // Pointer to a field, or nullptr if it is missing. For fields that may be left out.
    // Fields are searched one by one, because an object only has a few. O(fields)
    const Json* find(const std::string& name) const;

    Kind kind() const { return kind_; }
    std::size_t size() const { return items_.size(); }  // items of a list, or fields of an object
    const std::string& nameOf(std::size_t index) const { return names_[index]; }  // field name, objects only

private:
    const Json& field(const std::string& name, Kind kind, const char* problem) const;
    void write(std::string& out) const;

    Kind kind_ = Kind::Null;
    std::int64_t number_ = 0;  // also holds true and false
    std::string text_;
    DynamicArray<std::string> names_;  // objects only: names_[i] belongs to items_[i]
    DynamicArray<Json> items_;
};
