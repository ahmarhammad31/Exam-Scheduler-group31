#pragma once
#include <stdexcept>
#include <string>

// A request that cannot be done, with a message for the user.
// status is the HTTP status code: 400 wrong input, 401 not logged in, 403 not allowed,
// 409 conflicts with existing data, 429 too many requests, 503 server busy.
class RequestError : public std::runtime_error {
public:
    RequestError(int status, const std::string& message) : std::runtime_error(message), status(status) {}
    int status;
};
