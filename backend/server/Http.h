#pragma once
#include <atomic>
#include <cstdint>
#include <functional>
#include <string>

#include "../ds/DynamicArray.h"

struct HttpRequest {
    struct Header {
        std::string name;  // in small letters
        std::string value;
    };

    std::string method;  // "GET" or "POST"
    std::string path;    // "/api/login", without the part after ?
    std::string query;   // "q=CS-2&day=3"
    std::string body;
    std::string address;  // IP address of the browser
    DynamicArray<Header> headers;

    std::string header(const std::string& name) const;     // "" if missing
    std::string parameter(const std::string& name) const;  // from the query, decoded, "" if missing
    std::string cookie(const std::string& name) const;     // "" if missing
};

struct HttpResponse {
    int status = 200;
    std::string type = "application/json";
    std::string body;
    std::string cookie;         // the whole Set-Cookie value, or ""
    bool keepInCache = false;  // only for files that never change
};

// Turns the text before the body into a request. Throws RequestError if it is not valid HTTP.
HttpRequest parseRequestHead(const std::string& head);

// A small web server on plain TCP sockets (Winsock on Windows, POSIX sockets on Linux).
// A fixed number of threads each take a connection, answer one request, and close it. So a crowd of
// browsers waits in line instead of starting more and more threads.
class HttpServer {
public:
    using Handler = std::function<HttpResponse(const HttpRequest&)>;

    static constexpr int THREADS = 16;
    static constexpr std::size_t MAX_HEAD = 16 * 1024;
    static constexpr std::size_t MAX_BODY = 8 * 1024 * 1024;
    static constexpr int MAX_SECONDS = 15;  // for sending one request

    // Opens the port, or throws if it is in use. Port 0 picks a free one. If localOnly is true, only
    // browsers on this computer can connect.
    HttpServer(std::uint16_t port, bool localOnly, Handler handler);
    ~HttpServer();

    std::uint16_t port() const { return port_; }

    void run();   // answers requests until stop() is called
    void stop();  // may be called from another thread

private:
    void acceptLoop();
    void answer(std::uintptr_t client, const std::string& address);

    Handler handler_;
    std::uintptr_t listener_;
    std::uint16_t port_ = 0;
    std::atomic<bool> stopping_{false};
};
