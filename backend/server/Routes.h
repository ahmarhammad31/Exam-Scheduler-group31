#pragma once
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>

#include "../ds/HashTable.h"
#include "App.h"
#include "Http.h"
#include "Json.h"

// Connects the web addresses to the functions of the App. Every request to /api/ goes through
// handle(), which checks the login, the role and the lock mode before anything else happens.
// All other addresses are the files of the website.
class Routes {
public:
    Routes(App& app, const std::filesystem::path& website);

    HttpResponse handle(const HttpRequest& request);

    // One request on its way through a route.
    struct Call {
        const HttpRequest& request;
        Json body;            // only for POST
        std::string token;    // session token from the cookie
        Account account;      // who is logged in
        std::string cookie;   // set by login and logout
    };

private:
    struct Attempts {
        int wrong = 0;
        std::int64_t since = 0;
    };

    Json answer(Call& call);
    Json login(Call& call);
    HttpResponse websiteFile(const std::string& path) const;

    App& app_;
    std::filesystem::path website_;
    std::mutex attemptsLock_;
    HashTable<std::string, Attempts> attempts_;  // address -> wrong passwords in the last minute
};
