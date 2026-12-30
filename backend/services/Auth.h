#pragma once
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <mutex>
#include <string>

#include "../ds/DynamicArray.h"
#include "../ds/HashTable.h"
#include "../models/Records.h"
#include "../server/Worker.h"
#include "../storage/BinaryFile.h"
#include "../storage/Dataset.h"
#include "Password.h"

// A user without the password hash, so it is safe to send to the browser.
struct Account {
    std::uint32_t id = NO_ID;
    Role role = Role::Student;
    std::uint32_t personId = NO_ID;  // student or invigilator id, NO_ID if not in the imported data
    std::string username;
    UserStatus status = UserStatus::Active;
};

// Accounts (users.bin) and login sessions.
// Changes go through the worker, and reading takes the worker's read lock. So do not call these
// functions from inside a job or while holding that lock. The only exception is linkPeople.
// Every function throws RequestError if the request cannot be done.
class Auth {
public:
    Auth(const Dataset& data, const ConfigRecord& config, Worker& worker, const std::filesystem::path& folder,
         std::chrono::seconds sessionLength = std::chrono::hours(8));

    // Public sign-up is only for students, with their roll number as username. Anyone could type a
    // teacher's name, so teacher accounts are created by the admin.
    void signUp(const std::string& rollNo, const std::string& password);
    std::string createTeacher(std::uint32_t teacherId, const std::string& password);  // returns the username
    void createAdmin(const std::string& username, const std::string& password);       // from the command line only

    // Returns the session token for the browser's cookie.
    std::string login(const std::string& username, const std::string& password);
    void logout(const std::string& token);

    // The account of a session. The role is read again for each request, never taken from the browser.
    Account whoIs(const std::string& token);
    Account require(const std::string& token, Role role);

    // Both end the user's other sessions.
    void changePassword(const std::string& token, const std::string& current, const std::string& next);
    void resetPassword(std::uint32_t userId, const std::string& password);  // for the admin

    // A disabled user is logged out at once. The last active admin cannot be disabled.
    void setStatus(std::uint32_t userId, UserStatus status);

    DynamicArray<Account> accounts();  // everybody, for the admin

    // Finds the student or teacher of every account again. Call it inside the import job, after the
    // new data is in place, because an import can change the ids.
    void linkPeople();

private:
    using Clock = std::chrono::steady_clock;
    struct Session {
        std::uint32_t userId = NO_ID;
        Clock::time_point endsAt;
    };

    std::uint32_t findPerson(Role role, const std::string& username) const;
    void add(Role role, const std::string& username, const PasswordHash& password);
    void setPassword(std::uint32_t userId, const std::string& password, const std::string& keepToken);
    void endSessions(std::uint32_t userId, const std::string& keepToken);
    void change(const std::function<void()>& job);
    void checkUser(std::uint32_t userId) const;

    const Dataset& data_;
    const ConfigRecord& config_;
    Worker& worker_;
    std::chrono::seconds sessionLength_;

    // Protected by the worker, like the rest of the data.
    BinaryFile<UserRecord> file_;
    DynamicArray<UserRecord> users_;                   // users_[id]
    HashTable<std::string, std::uint32_t> usernames_;  // username -> user id
    HashTable<std::string, std::uint32_t> students_;   // username -> student id, NO_ID if two share it
    HashTable<std::string, std::uint32_t> teachers_;   // username -> invigilator id, NO_ID if two share it

    // Only in memory: after a restart everybody logs in again.
    std::mutex sessionLock_;
    HashTable<std::string, Session> sessions_;  // token -> session
};
