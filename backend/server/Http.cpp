#include "Http.h"

#include <chrono>
#include <cstdio>
#include <stdexcept>
#include <thread>

#include "../models/RequestError.h"
#include "Json.h"

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif

namespace {

#ifdef _WIN32
using Socket = SOCKET;
constexpr int SEND_ONLY = SD_SEND, BOTH = SD_BOTH, SEND_FLAGS = 0;
// How many connections may wait for a free thread. SOMAXCONN alone means only 200 on Windows. The
// negative number is Winsock's way to ask for more.
constexpr int WAITING_LINE = -2000;
void closeSocket(Socket s) { closesocket(s); }
void setTimeout(Socket s, int seconds) {
    DWORD milliseconds = static_cast<DWORD>(seconds) * 1000;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&milliseconds), sizeof(milliseconds));
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&milliseconds), sizeof(milliseconds));
}
void startNetwork() {
    static const bool ready = [] {
        WSADATA data;
        return WSAStartup(MAKEWORD(2, 2), &data) == 0;
    }();
    if (!ready) throw std::runtime_error("cannot start the network");
}
#else
using Socket = int;
constexpr Socket INVALID_SOCKET = -1;
constexpr int SEND_ONLY = SHUT_WR, BOTH = SHUT_RDWR, SEND_FLAGS = MSG_NOSIGNAL;
constexpr int WAITING_LINE = SOMAXCONN;
void closeSocket(Socket s) { close(s); }
void setTimeout(Socket s, int seconds) {
    timeval time{seconds, 0};
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &time, sizeof(time));
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &time, sizeof(time));
}
void startNetwork() {}
#endif

using Clock = std::chrono::steady_clock;

// Adds what has arrived to `data`. Returns false if the browser is gone or took too long.
bool receive(Socket client, std::string& data, Clock::time_point deadline) {
    if (Clock::now() > deadline) return false;
    char buffer[16 * 1024];
    int got = static_cast<int>(recv(client, buffer, sizeof(buffer), 0));
    if (got <= 0) return false;
    data.append(buffer, static_cast<std::size_t>(got));
    return true;
}

void sendAll(Socket client, const std::string& data) {
    std::size_t sent = 0;
    while (sent < data.size()) {
        std::size_t part = data.size() - sent;
        if (part > 1 << 20) part = 1 << 20;
        int done = static_cast<int>(send(client, data.data() + sent, static_cast<int>(part), SEND_FLAGS));
        if (done <= 0) return;  // the browser is gone
        sent += static_cast<std::size_t>(done);
    }
}

const char* statusText(int status) {
    switch (status) {
        case 200: return "OK";
        case 400: return "Bad Request";
        case 401: return "Unauthorized";
        case 403: return "Forbidden";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 409: return "Conflict";
        case 413: return "Content Too Large";
        case 429: return "Too Many Requests";
        case 503: return "Service Unavailable";
        default: return "Internal Server Error";
    }
}

HttpResponse errorResponse(int status, const std::string& message) {
    HttpResponse response;
    response.status = status;
    response.body = Json::object().set("error", message).toText();
    return response;
}

std::string toText(const HttpResponse& response) {
    std::string text = "HTTP/1.1 " + std::to_string(response.status) + " " + statusText(response.status) +
                       "\r\nContent-Type: " + response.type + "\r\nContent-Length: " + std::to_string(response.body.size()) +
                       "\r\nConnection: close\r\nX-Content-Type-Options: nosniff\r\nReferrer-Policy: no-referrer" +
                       "\r\nContent-Security-Policy: default-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' "
                       "data:; frame-ancestors 'none'" +
                       "\r\nCache-Control: " + (response.keepInCache ? "public, max-age=31536000, immutable" : "no-store");
    if (!response.cookie.empty()) text += "\r\nSet-Cookie: " + response.cookie;
    return text + "\r\n\r\n" + response.body;
}

int hexValue(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// "CS%2D2+a" becomes "CS-2 a".
std::string decode(const std::string& text) {
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '+') {
            out += ' ';
        } else if (text[i] == '%') {
            int high = i + 2 < text.size() ? hexValue(text[i + 1]) : -1;
            int low = i + 2 < text.size() ? hexValue(text[i + 2]) : -1;
            if (high < 0 || low < 0 || high * 16 + low == 0) throw RequestError(400, "The address is not valid.");
            out += static_cast<char>(high * 16 + low);
            i += 2;
        } else {
            out += text[i];
        }
    }
    return out;
}

// The value of `name` in a list like "a=1&b=2".
std::string findValue(const std::string& list, char separator, const std::string& name) {
    std::size_t at = 0;
    while (at < list.size()) {
        std::size_t end = list.find(separator, at);
        if (end == std::string::npos) end = list.size();
        while (at < end && list[at] == ' ') ++at;
        if (list.compare(at, name.size(), name) == 0 && at + name.size() < end && list[at + name.size()] == '=')
            return list.substr(at + name.size() + 1, end - at - name.size() - 1);
        at = end + 1;
    }
    return "";
}

std::size_t bodyLength(const HttpRequest& request) {
    if (!request.header("transfer-encoding").empty()) throw RequestError(400, "This kind of upload is not supported.");
    std::string text = request.header("content-length");
    if (text.empty()) return 0;
    std::size_t length = 0;
    for (char c : text) {
        if (c < '0' || c > '9') throw RequestError(400, "The length of the request is not valid.");
        length = length * 10 + static_cast<std::size_t>(c - '0');
        if (length > HttpServer::MAX_BODY) throw RequestError(413, "The upload is too big (at most 8 MB).");
    }
    return length;
}

}  // namespace

std::string HttpRequest::header(const std::string& name) const {
    for (const Header& header : headers)
        if (header.name == name) return header.value;
    return "";
}

std::string HttpRequest::parameter(const std::string& name) const { return decode(findValue(query, '&', name)); }

std::string HttpRequest::cookie(const std::string& name) const { return findValue(header("cookie"), ';', name); }

HttpRequest parseRequestHead(const std::string& head) {
    const RequestError invalid(400, "The request is not valid HTTP.");
    HttpRequest request;
    std::size_t lineEnd = head.find("\r\n");
    std::string line = head.substr(0, lineEnd);
    std::size_t first = line.find(' '), second = line.rfind(' ');
    if (first == std::string::npos || first == second || line.compare(second + 1, 7, "HTTP/1.") != 0) throw invalid;
    request.method = line.substr(0, first);
    std::string target = line.substr(first + 1, second - first - 1);
    if (target.empty() || target[0] != '/') throw invalid;
    std::size_t question = target.find('?');
    request.path = decode(target.substr(0, question));
    if (question != std::string::npos) request.query = target.substr(question + 1);

    while (lineEnd != std::string::npos && lineEnd + 2 < head.size()) {
        std::size_t start = lineEnd + 2;
        lineEnd = head.find("\r\n", start);
        line = head.substr(start, lineEnd == std::string::npos ? std::string::npos : lineEnd - start);
        std::size_t colon = line.find(':');
        if (colon == std::string::npos || colon == 0 || request.headers.size() == 100) throw invalid;
        HttpRequest::Header header;
        for (char c : line.substr(0, colon)) header.name += c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
        std::size_t from = line.find_first_not_of(" \t", colon + 1);
        if (from != std::string::npos) header.value = line.substr(from, line.find_last_not_of(" \t") - from + 1);
        // Two different lengths are a known trick to smuggle in a second request.
        if (header.name == "content-length" && !request.header("content-length").empty()) throw invalid;
        request.headers.push(header);
    }
    return request;
}

HttpServer::HttpServer(std::uint16_t port, bool localOnly, Handler handler) : handler_(std::move(handler)) {
    startNetwork();
    Socket listener = socket(AF_INET, SOCK_STREAM, 0);
    if (listener == INVALID_SOCKET) throw std::runtime_error("cannot open a socket");
    int on = 1;
#ifdef _WIN32
    // On Windows, SO_REUSEADDR would let a second program take over the same port.
    setsockopt(listener, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&on), sizeof(on));
#else
    setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
#endif
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(localOnly ? INADDR_LOOPBACK : INADDR_ANY);
    if (bind(listener, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0 || listen(listener, WAITING_LINE) != 0) {
        closeSocket(listener);
        throw std::runtime_error("port " + std::to_string(port) + " is already in use");
    }
    socklen_t length = sizeof(address);
    getsockname(listener, reinterpret_cast<sockaddr*>(&address), &length);
    port_ = ntohs(address.sin_port);
    listener_ = static_cast<std::uintptr_t>(listener);
}

HttpServer::~HttpServer() { stop(); }

void HttpServer::run() {
    DynamicArray<std::thread> threads;
    for (int i = 0; i < THREADS; ++i) threads.push(std::thread([this] { acceptLoop(); }));
    for (std::thread& thread : threads) thread.join();
}

void HttpServer::stop() {
    if (stopping_.exchange(true)) return;
    Socket listener = static_cast<Socket>(listener_);
    shutdown(listener, BOTH);  // wakes up the waiting threads on Linux
    closeSocket(listener);     // and this does it on Windows
}

void HttpServer::acceptLoop() {
    while (!stopping_) {
        sockaddr_in address{};
        socklen_t length = sizeof(address);
        Socket client = accept(static_cast<Socket>(listener_), reinterpret_cast<sockaddr*>(&address), &length);
        if (client == INVALID_SOCKET) {
            if (!stopping_) std::this_thread::sleep_for(std::chrono::milliseconds(10));
            continue;
        }
        char text[INET_ADDRSTRLEN] = "";
        inet_ntop(AF_INET, &address.sin_addr, text, sizeof(text));
        try {
            answer(static_cast<std::uintptr_t>(client), text);
        } catch (const std::exception& error) {  // one bad request must never stop the server
            std::fprintf(stderr, "Error while answering: %s\n", error.what());
        }
        closeSocket(client);
    }
}

void HttpServer::answer(std::uintptr_t socket, const std::string& address) {
    Socket client = static_cast<Socket>(socket);
    setTimeout(client, 5);
    Clock::time_point deadline = Clock::now() + std::chrono::seconds(MAX_SECONDS);

    HttpResponse response;
    try {
        std::string data;
        std::size_t end;
        while ((end = data.find("\r\n\r\n")) == std::string::npos) {
            if (data.size() > MAX_HEAD) break;
            if (!receive(client, data, deadline)) return;
        }
        if (end > MAX_HEAD) throw RequestError(400, "The request is too big.");  // also if no end was found
        HttpRequest request = parseRequestHead(data.substr(0, end));
        request.address = address;
        std::size_t length = bodyLength(request);
        if (!request.header("expect").empty()) sendAll(client, "HTTP/1.1 100 Continue\r\n\r\n");
        request.body = data.substr(end + 4);
        while (request.body.size() < length)
            if (!receive(client, request.body, deadline)) return;
        request.body.resize(length);
        response = handler_(request);
    } catch (const RequestError& error) {
        response = errorResponse(error.status, error.what());
    }
    sendAll(client, toText(response));

    // Closing while the browser is still sending would delete our answer on its way. So we say that we
    // are done, and read what is left for a moment.
    shutdown(client, SEND_ONLY);
    setTimeout(client, 1);
    std::string rest;
    deadline = Clock::now() + std::chrono::seconds(2);
    while (rest.size() < MAX_BODY && receive(client, rest, deadline)) {}
}
