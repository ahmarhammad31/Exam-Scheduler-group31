// Tests for Json.
//
// Build from the project folder:
//   g++ -std=c++17 -O2 -Wall -Wextra -static backend/tests/json_tests.cpp backend/server/Json.cpp -o json_tests.exe
#include <cstdint>
#include <cstdio>
#include <exception>
#include <stdexcept>
#include <string>
#include <type_traits>

#include "../models/RequestError.h"
#include "../server/Json.h"

static int failures = 0;

static void check(bool ok, const char* what) {
    std::printf("  %s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}

// The message of the RequestError 400, or "" if nothing was thrown.
template <typename Action>
static std::string errorFrom(Action action) {
    try {
        action();
    } catch (const RequestError& error) {
        return error.status == 400 ? error.what() : "wrong status";
    } catch (const std::exception& error) {
        return std::string("wrong type of error: ") + error.what();
    }
    return "";
}

// Reads the text and writes it again.
static std::string again(const std::string& text) { return Json::parse(text).toText(); }

static bool refused(const std::string& text, const std::string& reason) {
    std::string error = errorFrom([&] { Json::parse(text); });
    bool ok = error.find(reason) != std::string::npos && error.find("wrong") == std::string::npos;
    if (!ok) std::printf("        %.60s gave: %s\n", text.c_str(), error.c_str());
    return ok;
}

static std::string repeat(const std::string& part, int times) {
    std::string result;
    for (int i = 0; i < times; ++i) result += part;
    return result;
}

static void testWriting() {
    std::printf("Writing\n");
    Json exam = Json::object();
    exam.set("course", "CS-201").set("day", 3).set("placed", true).set("room", Json());
    Json reply = Json::object();
    reply.set("exams", Json::list().push(exam).push(exam)).set("none", Json::list()).set("empty", Json::object());
    std::string one = R"({"course":"CS-201","day":3,"placed":true,"room":null})";
    check(reply.toText() == R"({"exams":[)" + one + "," + one + R"(],"none":[],"empty":{}})",
          "objects, lists and every kind of value are written, fields in the order they were added");

    exam.set("day", 4).set("placed", false);
    check(exam.toText() == R"({"course":"CS-201","day":4,"placed":false,"room":null})", "set replaces a field that exists");

    check(Json("Say \"hi\" \\ \n\t\x01").toText() == R"("Say \"hi\" \\ \n\u0009\u0001")",
          "quotes, backslashes and control characters are escaped");
    check(Json(std::string("Zo\xC3\xAB")).toText() == "\"Zo\xC3\xAB\"", "letters outside English are kept");

    std::uint8_t slot = 2;
    std::int64_t start = 1798790400;
    check(Json(slot).toText() == "2" && Json(start).toText() == "1798790400" && Json(-7).toText() == "-7",
          "small, big and negative integers are written as numbers");
    check(!std::is_constructible_v<Json, double> && !std::is_constructible_v<Json, int*>,
          "a double or a pointer does not compile");

    bool stopped = false;
    try {
        Json(5).set("day", 1);
    } catch (const std::logic_error&) {
        stopped = true;
    }
    check(stopped, "set on something that is not an object is reported");
}

static void testReading() {
    std::printf("Reading\n");
    Json body = Json::parse(" { \"username\" : \"sara\",\r\n\t\"day\":3, \"open\":false, \"note\":null } ");
    check(body.text("username") == "sara" && body.number("day") == 3 && !body.flag("open"), "fields are read by name and type");
    check(body.size() == 4 && body.nameOf(1) == "day", "the fields can be visited one by one");
    check(body.find("reason") == nullptr && body.find("note")->kind() == Json::Kind::Null, "find tells missing from null");

    check(again(R"([1,[],{},[{"a":[true,false,null]}],"x"])") == R"([1,[],{},[{"a":[true,false,null]}],"x"])",
          "nested lists and objects come out the same");
    check(again("[0,-0,-15,9007199254740991,-9007199254740991]") == "[0,0,-15,9007199254740991,-9007199254740991]",
          "numbers up to the largest exact one in JavaScript");
    check(Json::parse(R"({"t":"\"\\\/\n\r\t\b\f"})").text("t") == "\"\\/\n\r\t\b\f", "every short escape is understood");
    check(Json::parse(R"({"t":"\u0041\u00e9\u20AC\ud83d\ude00"})").text("t") == "A\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80",
          "\\u codes become UTF-8, also a pair for one emoji");

    std::string all;
    for (int code = 1; code < 256; ++code) all += static_cast<char>(code);
    Json sent = Json::object();
    sent.set("t", all);
    check(Json::parse(sent.toText()).text("t") == all, "any text we write is read back the same");
}

static void testWrongFields() {
    std::printf("Wrong fields\n");
    Json body = Json::parse(R"({"username":5,"day":"3","open":1})");
    check(errorFrom([&] { body.text("password"); }) == "password is missing.", "a missing field is named");
    check(errorFrom([&] { body.text("username"); }) == "username must be text.", "a number is not taken as text");
    check(errorFrom([&] { body.number("day"); }) == "day must be a whole number.", "text is not taken as a number");
    check(errorFrom([&] { body.flag("open"); }) == "open must be true or false.", "a number is not taken as true");
    check(errorFrom([] { Json::parse("[1]").number("day"); }) == "day is missing.", "a list instead of an object is refused");
}

static void testBrokenRequests() {
    std::printf("Broken requests\n");
    check(refused("", "a value is missing") && refused("   ", "a value is missing") && refused("hello", "a value is missing"),
          "nothing, or no JSON at all");
    check(refused(R"({"a":1)", "a comma or }") && refused("[1 2]", "a comma or ]") && refused(R"({"a" 1})", "a colon") &&
              refused("{a:1}", "a field name") && refused("[1,]", "a value") && refused(R"({"a":1,})", "a field name"),
          "missing or extra commas, colons, names and brackets");
    check(refused("{} {}", "after the end") && refused("truex", "after the end"), "something after the end");
    check(refused("1.5", "whole numbers") && refused("1e3", "whole numbers") && refused("01", "start with 0") &&
              refused("-", "a digit") && refused("+1", "a value"),
          "decimals and wrong numbers");
    check(refused("9007199254740992", "too big") && refused(repeat("9", 5000), "too big"), "numbers that are too big");
    check(refused("\"abc", "closing quote") && refused("\"abc\\", "unknown escape") && refused("\"a\nb\"", "control character") &&
              refused(R"("\x")", "unknown escape") && refused(R"("\u12G4")", "four hex digits"),
          "unfinished text and wrong escapes");
    check(refused(R"("\ud83d")", "character pair") && refused(R"("\ude00")", "character pair") &&
              refused(R"("\ud83d\u0041")", "character pair"),
          "half of an emoji");
    check(refused(R"("admin\u0000x")", "zero character") && refused(std::string("\"a\0b\"", 5), "control character"),
          "a zero character, which would cut the text in our records");
    check(refused(R"({"role":1,"role":2})", "appears twice"), "the same field twice");
    check(refused("[1,\n x]", "at character 6."), "the message says where the problem is");
}

static void testLimits() {
    std::printf("Limits\n");
    check(errorFrom([] { Json::parse(repeat("[", 16) + "1" + repeat("]", 16)); }).empty() &&
              refused(repeat("[", 17) + "1" + repeat("]", 17), "too many levels"),
          "16 levels are read, 17 are refused");
    check(refused(repeat("[", 60000), "too many levels") && refused(repeat("{\"a\":", 10000), "too many levels"),
          "60,000 open brackets do not crash the server");

    std::string fields;
    for (int i = 0; i < 100; ++i) fields += "\"f" + std::to_string(i) + "\":1,";
    check(Json::parse("{" + fields.substr(0, fields.size() - 1) + "}").size() == 100 &&
              refused("{" + fields + "\"last\":1}", "too many fields"),
          "100 fields are read, 101 are refused");

    std::string full = "\"" + std::string(64 * 1024 - 2, 'a') + "\"";
    check(again(full) == full && refused(full + " ", "The request is too big."), "64 KB is read, one character more is refused");

    Json big = Json::list();
    for (int i = 0; i < 20000; ++i) big.push(Json::object().set("student", i));
    check(big.toText().size() > 300000, "a reply may be bigger than a request");
}

int main() {
    testWriting();
    testReading();
    testWrongFields();
    testBrokenRequests();
    testLimits();
    std::printf(failures ? "\n%d checks FAILED\n" : "\nAll tests passed\n", failures);
    return failures ? 1 : 0;
}
