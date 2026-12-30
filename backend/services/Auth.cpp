#include "Auth.h"

#include <cstring>

#include "../models/RequestError.h"

namespace {

constexpr std::size_t MAX_USERNAME = sizeof(UserRecord::username) - 1;
constexpr std::size_t MIN_PASSWORD = 8, MAX_PASSWORD = 72;

bool isLetter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
bool isDigit(char c) { return c >= '0' && c <= '9'; }

// "BSCS25001" becomes "bscs25001" and "Dr. Ali Khan" becomes "dr.ali.khan".
std::string toUsername(const std::string& text) {
    std::string name;
    for (char c : text) {
        if (isLetter(c) || isDigit(c) || c == '-' || c == '_') name += c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
        else if (!name.empty() && name.back() != '.') name += '.';
    }
    if (name.size() > MAX_USERNAME) name.resize(MAX_USERNAME);
    while (!name.empty() && name.back() == '.') name.pop_back();
    return name;
}

void checkPasswordRules(const std::string& password) {
    if (password.size() < MIN_PASSWORD || password.size() > MAX_PASSWORD)
        throw RequestError(400, "The password must have 8 to 72 characters.");
    bool letter = false, digit = false;
    for (char c : password) {
        letter = letter || isLetter(c);
        digit = digit || isDigit(c);
    }
    if (!letter || !digit) throw RequestError(400, "The password needs at least one letter and one digit.");
}

Account toAccount(const UserRecord& user) {
    return Account{user.id, user.role, user.personId, user.username, user.status};
}

void store(const PasswordHash& password, UserRecord& user) {
    std::memcpy(user.salt, password.salt, sizeof(user.salt));
    std::memcpy(user.passwordHash, password.hash, sizeof(user.passwordHash));
}

PasswordHash passwordOf(const UserRecord& user) {
    PasswordHash password;
    std::memcpy(password.salt, user.salt, sizeof(user.salt));
    std::memcpy(password.hash, user.passwordHash, sizeof(user.passwordHash));
    return password;
}

}  // namespace

Auth::Auth(const Dataset& data, const ConfigRecord& config, Worker& worker, const std::filesystem::path& folder,
           std::chrono::seconds sessionLength)
    : data_(data), config_(config), worker_(worker), sessionLength_(sessionLength), file_(folder / "users.bin") {
    users_ = file_.readAll();
    for (const UserRecord& user : users_) usernames_.set(user.username, user.id);
    linkPeople();
}

void Auth::signUp(const std::string& rollNo, const std::string& password) {
    checkPasswordRules(password);
    std::string username = toUsername(rollNo);
    {
        auto lock = worker_.read();
        if (!config_.registrationOpen) throw RequestError(403, "Sign-up is closed at the moment.");
        if (findPerson(Role::Student, username) == NO_ID) throw RequestError(400, "This roll number is not in the student list.");
    }
    PasswordHash hash = hashPassword(password);
    change([&] { add(Role::Student, username, hash); });
}

std::string Auth::createTeacher(std::uint32_t teacherId, const std::string& password) {
    checkPasswordRules(password);
    std::string username;
    {
        auto lock = worker_.read();
        if (teacherId >= data_.invigilators.size()) throw RequestError(400, "This teacher does not exist.");
        username = toUsername(data_.invigilators[teacherId].name);
        if (findPerson(Role::Teacher, username) != teacherId)
            throw RequestError(409, "No username can be made from this name, or another teacher has the same one.");
    }
    PasswordHash hash = hashPassword(password);
    change([&] { add(Role::Teacher, username, hash); });
    return username;
}

void Auth::createAdmin(const std::string& username, const std::string& password) {
    checkPasswordRules(password);
    std::string name = toUsername(username);
    if (name.size() < 3) throw RequestError(400, "The username needs at least 3 letters or digits.");
    PasswordHash hash = hashPassword(password);
    change([&] { add(Role::Admin, name, hash); });
}

std::string Auth::login(const std::string& username, const std::string& password) {
    static const PasswordHash nobody = hashPassword("only used when the username is wrong");
    UserRecord user;
    bool found = false;
    {
        auto lock = worker_.read();
        if (const std::uint32_t* id = usernames_.find(toUsername(username))) {
            user = users_[*id];
            found = true;
        }
    }
    // Hashes in both cases. Otherwise a quick answer would show that the username does not exist.
    bool matches = password.size() <= MAX_PASSWORD && passwordMatches(password, found ? passwordOf(user) : nobody);
    if (!found || !matches) throw RequestError(401, "Wrong username or password.");
    if (user.status == UserStatus::Disabled) throw RequestError(403, "This account is disabled.");

    std::string token = randomToken(32);
    Clock::time_point now = Clock::now();
    auto dataLock = worker_.read();
    if (std::memcmp(users_[user.id].passwordHash, user.passwordHash, sizeof(user.passwordHash)) != 0)
        throw RequestError(401, "Wrong username or password.");  // changed while we were hashing
    std::lock_guard<std::mutex> lock(sessionLock_);
    DynamicArray<std::string> old;
    sessions_.forEach([&](const std::string& key, const Session& session) {
        if (session.endsAt <= now) old.push(key);
    });
    for (const std::string& key : old) sessions_.remove(key);
    sessions_.set(token, Session{user.id, now + sessionLength_});
    return token;
}

void Auth::logout(const std::string& token) {
    std::lock_guard<std::mutex> lock(sessionLock_);
    sessions_.remove(token);
}

Account Auth::whoIs(const std::string& token) {
    std::uint32_t userId = NO_ID;
    {
        std::lock_guard<std::mutex> lock(sessionLock_);
        const Session* session = sessions_.find(token);
        if (session && session->endsAt > Clock::now()) userId = session->userId;
    }
    if (userId != NO_ID) {
        auto lock = worker_.read();
        const UserRecord& user = users_[userId];
        if (user.status == UserStatus::Active) return toAccount(user);
    }
    throw RequestError(401, "Please log in.");
}

Account Auth::require(const std::string& token, Role role) {
    Account account = whoIs(token);
    if (account.role != role) throw RequestError(403, "You are not allowed to do this.");
    return account;
}

void Auth::changePassword(const std::string& token, const std::string& current, const std::string& next) {
    Account account = whoIs(token);
    checkPasswordRules(next);
    PasswordHash stored;
    {
        auto lock = worker_.read();
        stored = passwordOf(users_[account.id]);
    }
    if (current.size() > MAX_PASSWORD || !passwordMatches(current, stored))
        throw RequestError(400, "Your current password is not correct.");
    setPassword(account.id, next, token);
}

void Auth::resetPassword(std::uint32_t userId, const std::string& password) {
    checkPasswordRules(password);
    setPassword(userId, password, "");
}

void Auth::setStatus(std::uint32_t userId, UserStatus status) {
    change([&] {
        checkUser(userId);
        UserRecord user = users_[userId];
        if (user.role == Role::Admin && status == UserStatus::Disabled) {
            int others = 0;
            for (const UserRecord& other : users_)
                if (other.role == Role::Admin && other.status == UserStatus::Active && other.id != userId) ++others;
            if (others == 0) throw RequestError(409, "The last admin cannot be disabled.");
        }
        user.status = status;
        file_.update(userId, user);
        users_[userId] = user;
        if (status == UserStatus::Disabled) endSessions(userId, "");
    });
}

DynamicArray<Account> Auth::accounts() {
    auto lock = worker_.read();
    DynamicArray<Account> all;
    for (const UserRecord& user : users_) all.push(toAccount(user));
    return all;
}

void Auth::linkPeople() {
    students_.clear();
    teachers_.clear();
    // If two people would get the same username, nobody gets it.
    auto link = [](HashTable<std::string, std::uint32_t>& table, const std::string& username, std::uint32_t id) {
        if (!username.empty()) table.set(username, table.contains(username) ? NO_ID : id);
    };
    for (const StudentRecord& student : data_.students) link(students_, toUsername(student.rollNo), student.id);
    for (const InvigilatorRecord& teacher : data_.invigilators) link(teachers_, toUsername(teacher.name), teacher.id);
    for (UserRecord& user : users_) user.personId = findPerson(user.role, user.username);
}

std::uint32_t Auth::findPerson(Role role, const std::string& username) const {
    const std::uint32_t* person = nullptr;
    if (role == Role::Student) person = students_.find(username);
    if (role == Role::Teacher) person = teachers_.find(username);
    return person ? *person : NO_ID;
}

void Auth::add(Role role, const std::string& username, const PasswordHash& password) {
    if (usernames_.contains(username)) throw RequestError(409, "There is already an account for " + username + ".");
    UserRecord user;
    user.id = static_cast<std::uint32_t>(users_.size());
    user.role = role;
    user.personId = findPerson(role, username);
    setText(user.username, username);
    store(password, user);
    file_.append(user);  // first the file: if this fails, nothing has changed
    users_.push(user);
    usernames_.set(username, user.id);
}

void Auth::setPassword(std::uint32_t userId, const std::string& password, const std::string& keepToken) {
    PasswordHash hash = hashPassword(password);
    change([&] {
        checkUser(userId);
        UserRecord user = users_[userId];
        store(hash, user);
        file_.update(userId, user);
        users_[userId] = user;
        endSessions(userId, keepToken);
    });
}

void Auth::endSessions(std::uint32_t userId, const std::string& keepToken) {
    std::lock_guard<std::mutex> lock(sessionLock_);
    DynamicArray<std::string> ended;
    sessions_.forEach([&](const std::string& token, const Session& session) {
        if (session.userId == userId && token != keepToken) ended.push(token);
    });
    for (const std::string& token : ended) sessions_.remove(token);
}

void Auth::change(const std::function<void()>& job) {
    if (!worker_.run(job)) throw RequestError(503, "The server is busy, please try again.");
}

void Auth::checkUser(std::uint32_t userId) const {
    if (userId >= users_.size()) throw RequestError(400, "This account does not exist.");
}
