// ExamPlan server.
//
// Build from the project folder (Windows, MinGW): see build.ps1
// Start:                   ./examplan.exe
// Create the first admin:  ./examplan.exe create-admin <username>
//
// Options: --data <folder>     where the binary files are (default backend/data)
//          --website <folder>  the built website (default frontend/dist)
//          --port <number>     default 8080
//          --lan               let other computers in the same network connect
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <string>
#include <thread>

#include "server/App.h"
#include "server/Http.h"
#include "server/Routes.h"

static std::atomic<bool> stopRequested{false};

int main(int argc, char** argv) {
    std::string dataFolder = "backend/data", website = "frontend/dist", newAdmin;
    int port = 8080;
    bool localOnly = true;
    for (int i = 1; i < argc; ++i) {
        std::string option = argv[i];
        bool hasValue = i + 1 < argc;
        if (option == "--lan") localOnly = false;
        else if (option == "--data" && hasValue) dataFolder = argv[++i];
        else if (option == "--website" && hasValue) website = argv[++i];
        else if (option == "--port" && hasValue) port = std::atoi(argv[++i]);
        else if (option == "create-admin" && hasValue) newAdmin = argv[++i];
        else {
            std::fprintf(stderr, "Unknown option: %s\n", argv[i]);
            return 1;
        }
    }
    if (port < 1 || port > 65535) {
        std::fprintf(stderr, "The port must be from 1 to 65535.\n");
        return 1;
    }

    try {
        App app(dataFolder);
        if (!newAdmin.empty()) {
            std::printf("Password for %s (8 to 72 characters, letters and digits): ", newAdmin.c_str());
            std::fflush(stdout);
            std::string password;
            std::getline(std::cin, password);
            if (!password.empty() && password.back() == '\r') password.pop_back();
            app.auth.createAdmin(newAdmin, password);
            std::printf("The admin account was created.\n");
            return 0;
        }

        Routes routes(app, website);
        HttpServer server(static_cast<std::uint16_t>(port), localOnly,
                          [&](const HttpRequest& request) { return routes.handle(request); });
        std::printf("ExamPlan is running at http://localhost:%d  (Ctrl+C stops it)\n", port);
        std::fflush(stdout);

        std::signal(SIGINT, [](int) { stopRequested = true; });
        std::signal(SIGTERM, [](int) { stopRequested = true; });
        std::thread watcher([&] {
            while (!stopRequested) std::this_thread::sleep_for(std::chrono::milliseconds(200));
            server.stop();
        });
        server.run();
        watcher.join();
        std::printf("ExamPlan has stopped. All changes are saved.\n");
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "ExamPlan cannot start: %s\n", error.what());
        return 1;
    }
}
