#include "Json.h"

#include <cstring>
#include <stdexcept>

#include "../models/RequestError.h"

namespace {

// Limits for requests, so that nobody can fill the memory or the call stack of the server.
constexpr std::size_t MAX_REQUEST = 64 * 1024;
constexpr int MAX_DEPTH = 16;
constexpr std::size_t MAX_FIELDS = 100;

// JavaScript stores numbers as doubles, so whole numbers above 2^53 - 1 are no longer exact there.
constexpr std::int64_t MAX_NUMBER = 9007199254740991;

// Reads the text from left to right with one function per kind of value. value() calls list() and
// object(), and they call value() again for what is inside. Every character is read once: O(n).
class Reader {
public:
    explicit Reader(const std::string& text) : text_(text) {}

    Json message() {
        Json result = value(0);
        skipSpaces();
        if (at_ != text_.size()) fail("there is something after the end");
        return result;
    }

private:
    [[noreturn]] void fail(const std::string& reason) const {
        throw RequestError(400, "The request is not valid JSON: " + reason + " at character " + std::to_string(at_ + 1) + ".");
    }

    char peek() const { return at_ < text_.size() ? text_[at_] : '\0'; }
    bool digitNext() const { return peek() >= '0' && peek() <= '9'; }

    void skipSpaces() {
        while (peek() == ' ' || peek() == '\n' || peek() == '\r' || peek() == '\t') ++at_;
    }

    // Moves past the character if it is next, after any spaces.
    bool take(char wanted) {
        skipSpaces();
        if (peek() != wanted) return false;
        ++at_;
        return true;
    }

    bool takeWord(const char* word) {
        if (text_.compare(at_, std::strlen(word), word) != 0) return false;
        at_ += std::strlen(word);
        return true;
    }

    Json value(int depth) {
        skipSpaces();
        if (depth > MAX_DEPTH) fail("too many levels");
        if (peek() == '{') return object(depth);
        if (peek() == '[') return list(depth);
        if (peek() == '"') return quoted();
        if (peek() == '-' || digitNext()) return number();
        if (takeWord("true")) return true;
        if (takeWord("false")) return false;
        if (takeWord("null")) return Json();
        fail("a value is missing");
    }

    Json object(int depth) {
        Json result = Json::object();
        take('{');
        if (take('}')) return result;
        do {
            skipSpaces();
            if (peek() != '"') fail("a field name is missing");
            std::string name = quoted();
            if (result.find(name)) fail("the same field appears twice");
            if (result.size() == MAX_FIELDS) fail("too many fields");
            if (!take(':')) fail("a colon is missing");
            result.set(name, value(depth + 1));
        } while (take(','));
        if (!take('}')) fail("a comma or } is missing");
        return result;
    }

    Json list(int depth) {
        Json result = Json::list();
        take('[');
        if (take(']')) return result;
        do {
            result.push(value(depth + 1));
        } while (take(','));
        if (!take(']')) fail("a comma or ] is missing");
        return result;
    }

    Json number() {
        bool negative = peek() == '-';
        if (negative) ++at_;
        if (!digitNext()) fail("a digit is missing");
        bool startsWithZero = peek() == '0';
        std::int64_t result = 0;
        int digits = 0;
        for (; digitNext(); ++at_, ++digits) {
            result = result * 10 + (peek() - '0');
            if (result > MAX_NUMBER) fail("the number is too big");
        }
        if (startsWithZero && digits > 1) fail("a number cannot start with 0");
        if (peek() == '.' || peek() == 'e' || peek() == 'E') fail("only whole numbers are allowed");
        return negative ? -result : result;
    }

    std::string quoted() {
        std::string result;
        ++at_;  // opening quote
        while (true) {
            if (at_ >= text_.size()) fail("a closing quote is missing");
            char letter = text_[at_];
            if (static_cast<unsigned char>(letter) < 0x20) fail("text has a control character");
            ++at_;
            if (letter == '"') return result;
            if (letter == '\\') escape(result);
            else result += letter;
        }
    }

    void escape(std::string& out) {
        char letter = peek();
        ++at_;
        switch (letter) {
            case '"': case '\\': case '/': out += letter; return;
            case 'n': out += '\n'; return;
            case 't': out += '\t'; return;
            case 'r': out += '\r'; return;
            case 'b': out += '\b'; return;
            case 'f': out += '\f'; return;
            case 'u': addUnicode(out); return;
            default: --at_; fail("unknown escape");
        }
    }

    unsigned hexDigits() {
        unsigned result = 0;
        for (int i = 0; i < 4; ++i, ++at_) {
            char c = peek();
            if (c >= '0' && c <= '9') result = result * 16 + (c - '0');
            else if (c >= 'a' && c <= 'f') result = result * 16 + (c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') result = result * 16 + (c - 'A' + 10);
            else fail("\\u needs four hex digits");
        }
        return result;
    }

    // Turns \u0041 into UTF-8. Characters above FFFF, such as emoji, are written as a pair of \u codes.
    void addUnicode(std::string& out) {
        unsigned code = hexDigits();
        // Our records end a text at its first zero, so "admin\u0000x" would be saved as "admin".
        if (code == 0) fail("text has a zero character");
        if (code >= 0xD800 && code <= 0xDFFF) {
            if (code >= 0xDC00 || !takeWord("\\u")) fail("half of a character pair is missing");
            unsigned second = hexDigits();
            if (second < 0xDC00 || second > 0xDFFF) fail("half of a character pair is missing");
            code = 0x10000 + ((code - 0xD800) << 10) + (second - 0xDC00);
        }
        if (code < 0x80) {
            out += static_cast<char>(code);
        } else if (code < 0x800) {
            out += static_cast<char>(0xC0 | (code >> 6));
            out += static_cast<char>(0x80 | (code & 0x3F));
        } else if (code < 0x10000) {
            out += static_cast<char>(0xE0 | (code >> 12));
            out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (code & 0x3F));
        } else {
            out += static_cast<char>(0xF0 | (code >> 18));
            out += static_cast<char>(0x80 | ((code >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (code & 0x3F));
        }
    }

    const std::string& text_;
    std::size_t at_ = 0;
};

// A quote inside a name must not end the text early, so it is written as \".
void writeText(const std::string& text, std::string& out) {
    const char* hex = "0123456789abcdef";
    out += '"';
    for (char letter : text) {
        if (letter == '"' || letter == '\\') {
            out += '\\';
            out += letter;
        } else if (letter == '\n') {
            out += "\\n";
        } else if (static_cast<unsigned char>(letter) < 0x20) {
            out += "\\u00";
            out += hex[letter >> 4];
            out += hex[letter & 15];
        } else {
            out += letter;
        }
    }
    out += '"';
}

}  // namespace

Json Json::list() {
    Json result;
    result.kind_ = Kind::List;
    return result;
}

Json Json::object() {
    Json result;
    result.kind_ = Kind::Object;
    return result;
}

Json Json::parse(const std::string& text) {
    if (text.size() > MAX_REQUEST) throw RequestError(400, "The request is too big.");
    return Reader(text).message();
}

std::string Json::toText() const {
    std::string out;
    write(out);
    return out;
}

void Json::write(std::string& out) const {
    switch (kind_) {
        case Kind::Null: out += "null"; return;
        case Kind::Bool: out += number_ ? "true" : "false"; return;
        case Kind::Number: out += std::to_string(number_); return;
        case Kind::Text: writeText(text_, out); return;
        case Kind::List:
        case Kind::Object: break;
    }
    bool isObject = kind_ == Kind::Object;
    out += isObject ? '{' : '[';
    for (std::size_t i = 0; i < items_.size(); ++i) {
        if (i > 0) out += ',';
        if (isObject) {
            writeText(names_[i], out);
            out += ':';
        }
        items_[i].write(out);
    }
    out += isObject ? '}' : ']';
}

Json& Json::push(Json value) {
    if (kind_ != Kind::List) throw std::logic_error("push needs a JSON list");
    items_.push(std::move(value));
    return *this;
}

Json& Json::set(const std::string& name, Json value) {
    if (kind_ != Kind::Object) throw std::logic_error("set needs a JSON object");
    for (std::size_t i = 0; i < names_.size(); ++i) {
        if (names_[i] != name) continue;
        items_[i] = std::move(value);
        return *this;
    }
    names_.push(name);
    items_.push(std::move(value));
    return *this;
}

const Json* Json::find(const std::string& name) const {
    for (std::size_t i = 0; i < names_.size(); ++i)
        if (names_[i] == name) return &items_[i];
    return nullptr;
}

const Json& Json::field(const std::string& name, Kind kind, const char* problem) const {
    const Json* found = find(name);
    if (!found) throw RequestError(400, name + " is missing.");
    if (found->kind_ != kind) throw RequestError(400, name + problem);
    return *found;
}

std::string Json::text(const std::string& name) const { return field(name, Kind::Text, " must be text.").text_; }

std::int64_t Json::number(const std::string& name) const {
    return field(name, Kind::Number, " must be a whole number.").number_;
}

bool Json::flag(const std::string& name) const { return field(name, Kind::Bool, " must be true or false.").number_ != 0; }
