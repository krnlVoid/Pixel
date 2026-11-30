#pragma once

// Pixel-Control-Plane
//
// Automatic control interfaces for every Pixel process. Core Pixel objects
// register themselves in a per-process Registry. One Unix-domain socket per
// process exposes those objects to any Pixel Shell. The shell does not read
// arbitrary memory: it only sees fields and actions that Pixel objects (or
// user code) explicitly register.

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cctype>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <exception>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/un.h>
#include <unistd.h>

namespace Pixel::Control {

inline constexpr std::size_t maxLogLines = 200;

namespace detail {

inline int hexValue(char value) {
    if (value >= '0' && value <= '9')
        return value - '0';
    if (value >= 'A' && value <= 'F')
        return value - 'A' + 10;
    if (value >= 'a' && value <= 'f')
        return value - 'a' + 10;
    return -1;
}

inline std::string upper(std::string value) {
    std::transform(
        value.begin(),
        value.end(),
        value.begin(),
        [](unsigned char c) { return static_cast<char>(std::toupper(c)); }
    );
    return value;
}

inline std::vector<std::string> splitWords(const std::string& line) {
    std::istringstream stream(line);
    std::vector<std::string> words;
    std::string word;

    while (stream >> word)
        words.push_back(word);

    return words;
}

inline std::string joinWords(
    const std::vector<std::string>& words,
    std::size_t from
) {
    std::string result;

    for (std::size_t i = from; i < words.size(); ++i) {
        if (i > from)
            result.push_back(' ');
        result += words[i];
    }

    return result;
}

inline std::vector<std::string> splitLines(const std::string& text) {
    std::vector<std::string> lines;
    std::istringstream stream(text);
    std::string line;

    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        lines.push_back(line);
    }

    return lines;
}

// Keep already received VALUE/LOG/ERROR lines when a reply is incomplete.
// `ok` stays false so callers can still report the transport failure.
inline std::vector<std::string> responseLinesWithError(
    const std::string& response,
    const std::string& reason
) {
    std::vector<std::string> lines = splitLines(response);

    for (std::string& line : lines) {
        if (line == "END")
            line.clear();
    }

    lines.erase(
        std::remove_if(lines.begin(), lines.end(),
            [](const std::string& line) { return line.empty(); }),
        lines.end()
    );
    lines.push_back("error: " + reason);
    return lines;
}

inline bool sendAll(int fd, const std::string& text) {
    std::size_t sent = 0;

    while (sent < text.size()) {
        const ssize_t count = ::send(
            fd,
            text.data() + sent,
            text.size() - sent,
            MSG_NOSIGNAL
        );

        if (count <= 0) {
            if (count < 0 && errno == EINTR)
                continue;
            return false;
        }

        sent += static_cast<std::size_t>(count);
    }

    return true;
}

inline std::string socketDirectory() {
    if (const char* runtime = std::getenv("XDG_RUNTIME_DIR");
        runtime != nullptr && *runtime != '\0') {
        const std::string directory = std::string(runtime) + "/pixel";
        std::error_code error;
        std::filesystem::create_directories(directory, error);

        if (!error) {
            ::chmod(directory.c_str(), 0700);
            return directory;
        }
    }

    const std::string directory =
        "/tmp/pixel-" + std::to_string(static_cast<long long>(::getuid()));
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    ::chmod(directory.c_str(), 0700);
    return directory;
}

inline std::string socketPath(long pid) {
    return socketDirectory() + "/pixel-" + std::to_string(pid) + ".sock";
}

inline bool fillAddress(const std::string& path, sockaddr_un& address) {
    if (path.size() + 1 > sizeof(address.sun_path))
        return false;

    std::string initialized;
    std::memset(&address, 0, sizeof(address));
    address.sun_family = AF_UNIX;
    std::snprintf(address.sun_path, sizeof(address.sun_path), "%s", path.c_str());
    return true;
}

} // namespace detail

// Percent-encoding keeps protocol lines tokenisable even when a value contains
// spaces or newlines.
inline std::string encode(const std::string& value) {
    static constexpr char hex[] = "0123456789ABCDEF";
    std::string result;

    for (const unsigned char c : value) {
        if (std::isalnum(c) != 0 || c == '-' || c == '_' || c == '.') {
            result.push_back(static_cast<char>(c));
        } else {
            result.push_back('%');
            result.push_back(hex[c >> 4]);
            result.push_back(hex[c & 0x0Fu]);
        }
    }

    return result;
}

inline std::string decode(const std::string& value) {
    std::string result;

    for (std::size_t i = 0; i < value.size(); ++i) {
        if (value[i] == '%' && i + 2 < value.size()) {
            const int high = detail::hexValue(value[i + 1]);
            const int low = detail::hexValue(value[i + 2]);

            if (high >= 0 && low >= 0) {
                result.push_back(
                    static_cast<char>((high << 4) | low)
                );
                i += 2;
                continue;
            }
        }

        result.push_back(value[i]);
    }

    return result;
}

struct Field {
    struct Access {
        bool writable = false;
        std::function<std::string()> get;
        std::function<bool(const std::string&)> set;
    } access;
};

struct Action {
    struct Handler {
        std::function<std::string(const std::vector<std::string>&)> run;
    } handler;
};

// Callbacks are copied out of the registry before invocation so user code can
// log or touch other fields without deadlocking. That copy can outlive its
// object unless invocation is tracked: the object's CallbackState keeps a
// count of running callbacks and its removal waits for them to finish.
class CallbackState {
public:
    bool enter() {
        std::lock_guard<std::mutex> lock(mutex_);

        if (destroyed_)
            return false;

        ++inFlight_;
        return true;
    }

    void leave() {
        std::lock_guard<std::mutex> lock(mutex_);

        if (inFlight_ > 0 && --inFlight_ == 0)
            finished_.notify_all();
    }

    void destroy() {
        std::unique_lock<std::mutex> lock(mutex_);
        destroyed_ = true;
        finished_.wait(lock, [this] { return inFlight_ == 0; });
    }

private:
    std::mutex mutex_;
    std::condition_variable finished_;
    bool destroyed_ = false;
    unsigned int inFlight_ = 0;
};

class CallbackTicket {
public:
    explicit CallbackTicket(std::shared_ptr<CallbackState> state)
        : state_(std::move(state)),
          entered_(state_ != nullptr && state_->enter()) {}

    ~CallbackTicket() {
        if (entered_)
            state_->leave();
    }

    bool valid() const {
        return entered_;
    }

    CallbackTicket(const CallbackTicket&) = delete;
    CallbackTicket& operator=(const CallbackTicket&) = delete;

private:
    std::shared_ptr<CallbackState> state_;
    bool entered_ = false;
};

struct ObjectRecord {
    struct Identity {
        std::string id;
        std::string type;
    } identity;

    struct Runtime {
        std::shared_ptr<CallbackState> callbacks =
            std::make_shared<CallbackState>();
    } runtime;

    struct Interface {
        std::unordered_map<std::string, Field> fields;
        std::unordered_map<std::string, Action> actions;
    } interface;
};

// Registry is local to one process. Pixel objects register themselves here;
// the server thread reads it when a Pixel Shell connects.
class Registry {
public:
    std::string add(std::string type) {
        std::lock_guard<std::mutex> lock(mutex_);
        const std::string id = type + "." + std::to_string(next_++);
        ObjectRecord& record = objects_[id];
        record.identity.id = id;
        record.identity.type = std::move(type);
        return id;
    }

    void remove(const std::string& id) {
        std::shared_ptr<CallbackState> callbacks;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            auto it = objects_.find(id);

            if (it == objects_.end())
                return;

            callbacks = it->second.runtime.callbacks;
            objects_.erase(it);
        }

        // Wait outside the registry mutex: a callback may legitimately call
        // back into the registry, so holding it here would deadlock.
        if (callbacks)
            callbacks->destroy();
    }

    void setProcessName(std::string name) {
        std::lock_guard<std::mutex> lock(mutex_);
        processName_ = std::move(name);
    }

    std::string processName() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return processName_;
    }

    void expose(
        const std::string& id,
        const std::string& name,
        std::function<std::string()> get,
        std::function<bool(const std::string&)> set = {}
    ) {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = objects_.find(id);

        if (it == objects_.end())
            return;

        Field field;
        field.access.writable = static_cast<bool>(set);
        field.access.get = std::move(get);
        field.access.set = std::move(set);
        it->second.interface.fields[name] = std::move(field);
    }

    void action(
        const std::string& id,
        const std::string& name,
        std::function<std::string(const std::vector<std::string>&)> run
    ) {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = objects_.find(id);

        if (it == objects_.end())
            return;

        it->second.interface.actions[name] = Action {{std::move(run)}};
    }

    std::vector<std::string> objectLines() const {
        std::lock_guard<std::mutex> lock(mutex_);
        std::vector<std::string> lines;

        for (const auto& [id, object] : objects_)
            lines.push_back("OBJECT " + encode(id) + " " + encode(object.identity.type));

        return lines;
    }

    std::vector<std::string> fieldLines(const std::string& id) const {
        std::lock_guard<std::mutex> lock(mutex_);
        std::vector<std::string> lines;

        if (!id.empty()) {
            auto it = objects_.find(id);

            if (it == objects_.end())
                return {"ERROR unknown object " + encode(id)};

            appendFieldLines(lines, id, it->second);
            return lines;
        }

        for (const auto& [objectId, object] : objects_)
            appendFieldLines(lines, objectId, object);

        return lines;
    }

    void log(std::string line) {
        std::lock_guard<std::mutex> lock(mutex_);

        while (line.size() > 2 && line.back() == '\n') {
            line.pop_back();
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
        }

        logs_.push_back(std::move(line));

        while (logs_.size() > maxLogLines)
            logs_.pop_front();
    }

    std::vector<std::string> logLines(std::size_t count) const {
        std::lock_guard<std::mutex> lock(mutex_);
        count = std::min(count, logs_.size());
        return std::vector<std::string>(
            logs_.end() - static_cast<std::ptrdiff_t>(count),
            logs_.end()
        );
    }

    struct ReadResult {
        struct Outcome {
            bool ok = false;
            std::string value;
        } outcome;

        ReadResult() = default;
        ReadResult(bool ok, std::string value)
            : outcome{ok, std::move(value)} {}
    };

    struct CallResult {
        struct Outcome {
            bool ok = false;
            std::string value;
        } outcome;

        CallResult() = default;
        CallResult(bool ok, std::string value)
            : outcome{ok, std::move(value)} {}
    };

    // Structured results keep protocol errors distinct from legitimate field
    // or action values that happen to begin with "error:".
    ReadResult read(const std::string& reference) {
        // Copy the callback while locked, then run it without the lock. Pixel
        // getters may log, read other fields or touch the same object; holding
        // the Registry mutex across user code would deadlock there. The ticket
        // keeps the owning object alive until the callback has returned.
        Field field;
        std::shared_ptr<CallbackState> callbacks;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            const FieldLookup found = findFieldLocked(reference);

            if (!found.field || !found.field->access.get)
                return {false, "unknown field " + encode(reference)};

            field = *found.field;
            callbacks = found.callbacks;
        }

        CallbackTicket ticket(callbacks);

        if (!ticket.valid())
            return {false, "object removed " + encode(reference)};

        try {
            return {true, field.access.get()};
        } catch (const std::exception& error) {
            return {false, error.what()};
        }
    }

    std::string get(const std::string& reference) {
        const ReadResult result = read(reference);
        return result.outcome.ok ? result.outcome.value : "error: " + result.outcome.value;
    }

    bool set(const std::string& reference, const std::string& value) {
        Field field;
        std::shared_ptr<CallbackState> callbacks;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            const FieldLookup found = findFieldLocked(reference);

            if (!found.field || !found.field->access.set)
                return false;

            field = *found.field;
            callbacks = found.callbacks;
        }

        CallbackTicket ticket(callbacks);

        if (!ticket.valid())
            return false;

        try {
            return field.access.set(value);
        } catch (const std::exception&) {
            return false;
        }
    }

    CallResult invoke(
        const std::string& reference,
        const std::vector<std::string>& args
    ) {
        Action action;
        std::shared_ptr<CallbackState> callbacks;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            const ActionLookup found = findActionLocked(reference);

            if (!found.action || !found.action->handler.run)
                return {false, "unknown action " + encode(reference)};

            action = *found.action;
            callbacks = found.callbacks;
        }

        CallbackTicket ticket(callbacks);

        if (!ticket.valid())
            return {false, "object removed " + encode(reference)};

        try {
            const std::string result = action.handler.run(args);
            return {true, result.empty() ? "ok" : result};
        } catch (const std::exception& error) {
            return {false, error.what()};
        }
    }

    std::string call(
        const std::string& reference,
        const std::vector<std::string>& args
    ) {
        const CallResult result = invoke(reference, args);
        return result.outcome.ok ? result.outcome.value : "error: " + result.outcome.value;
    }

private:
    struct FieldLookup {
        const Field* field = nullptr;
        std::shared_ptr<CallbackState> callbacks;
    };

    struct ActionLookup {
        const Action* action = nullptr;
        std::shared_ptr<CallbackState> callbacks;
    };

    static void appendFieldLines(
        std::vector<std::string>& lines,
        const std::string& id,
        const ObjectRecord& object
    ) {
        for (const auto& [name, field] : object.interface.fields) {
            lines.push_back(
                "FIELD " + encode(id) + " " + encode(name) +
                (field.access.writable ? " rw" : " ro")
            );
        }

        for (const auto& [name, action] : object.interface.actions) {
            (void)action;
            lines.push_back("ACTION " + encode(id) + " " + encode(name));
        }
    }

    // Object ids contain a dot themselves (window.1), so a simple find('.')
    // would split at the wrong place. Walk every dot and accept the first
    // prefix that names a registered object; the remainder is the field or
    // action name. A bare name is also accepted as a global lookup.
    FieldLookup findFieldLocked(const std::string& reference) const {
        for (std::size_t dot = reference.find('.');
             dot != std::string::npos;
             dot = reference.find('.', dot + 1)) {
            auto it = objects_.find(reference.substr(0, dot));

            if (it == objects_.end())
                continue;

            auto field = it->second.interface.fields.find(reference.substr(dot + 1));
            if (field != it->second.interface.fields.end())
                return {&field->second, it->second.runtime.callbacks};
        }

        for (const auto& [id, object] : objects_) {
            (void)id;
            auto field = object.interface.fields.find(reference);
            if (field != object.interface.fields.end())
                return {&field->second, object.runtime.callbacks};
        }

        return {};
    }

    ActionLookup findActionLocked(const std::string& reference) const {
        for (std::size_t dot = reference.find('.');
             dot != std::string::npos;
             dot = reference.find('.', dot + 1)) {
            auto it = objects_.find(reference.substr(0, dot));

            if (it == objects_.end())
                continue;

            auto action = it->second.interface.actions.find(reference.substr(dot + 1));
            if (action != it->second.interface.actions.end())
                return {&action->second, it->second.runtime.callbacks};
        }

        for (const auto& [id, object] : objects_) {
            (void)id;
            auto action = object.interface.actions.find(reference);
            if (action != object.interface.actions.end())
                return {&action->second, object.runtime.callbacks};
        }

        return {};
    }

    mutable std::mutex mutex_;
    std::unordered_map<std::string, ObjectRecord> objects_;
    std::deque<std::string> logs_;
    std::size_t next_ = 1;
    std::string processName_ = "Pixel";
};

class Server;

inline Server& server();
inline void ensureServer();
inline Registry& registry();

struct RequestResult {
    struct Response {
        bool ok = true;
        std::vector<std::string> lines;
    } response;

    RequestResult() = default;
    RequestResult(bool ok, std::vector<std::string> lines)
        : response{ok, std::move(lines)} {}
};

class Server {
public:
    void ensure() {
        std::lock_guard<std::mutex> lock(startMutex_);

        // A failed start must not be latched forever: a later caller may run
        // after the cause (e.g. a stale socket) has gone away.
        if (started_ || stopping_)
            return;

        start();
        started_ = serverFd_ >= 0 && thread_.joinable();
    }

    ~Server() {
        stop();
    }

private:
    void start() {
        path_ = detail::socketPath(static_cast<long>(::getpid()));
        ::unlink(path_.c_str());

        int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        if (fd < 0) {
            path_.clear();
            return;
        }

        sockaddr_un address {};
        if (!detail::fillAddress(path_, address)) {
            ::close(fd);
            path_.clear();
            return;
        }

        if (::bind(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0 ||
            ::chmod(path_.c_str(), 0600) != 0 ||
            ::listen(fd, 16) != 0) {
            ::close(fd);
            ::unlink(path_.c_str());
            path_.clear();
            return;
        }

        serverFd_ = fd;
        stop_.store(false);
        thread_ = std::thread([this] { loop(); });
    }

    void stop() {
        {
            std::lock_guard<std::mutex> lock(startMutex_);
            stopping_ = true;
        }

        // Signal first, then join: the poll thread owns serverFd_ until it
        // has exited, so closing it here would race with its poll()/accept().
        // Do not hold startMutex_ while joining - the thread itself calls
        // registry() -> ensure() and would wait for that same mutex.
        stop_.store(true);

        if (thread_.joinable())
            thread_.join();

        int fd = -1;
        std::string path;
        {
            std::lock_guard<std::mutex> lock(startMutex_);
            fd = serverFd_;
            serverFd_ = -1;
            path.swap(path_);
            started_ = false;
            stopping_ = false;
        }

        if (fd >= 0) {
            ::shutdown(fd, SHUT_RDWR);
            ::close(fd);
        }

        if (!path.empty())
            ::unlink(path.c_str());
    }

    void loop() {
        while (!stop_.load()) {
            pollfd descriptor {serverFd_, POLLIN, 0};
            const int ready = ::poll(&descriptor, 1, 50);

            if (ready < 0) {
                if (errno == EINTR)
                    continue;
                break;
            }

            if (ready == 0)
                continue;

            const int connection =
                ::accept4(serverFd_, nullptr, nullptr, SOCK_CLOEXEC);

            if (connection < 0) {
                if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)
                    continue;
                break;
            }

            handleConnection(connection);
            ::close(connection);
        }
    }

    void handleConnection(int fd) {
        ucred credentials {};
        socklen_t length = sizeof(credentials);

        if (::getsockopt(
                fd,
                SOL_SOCKET,
                SO_PEERCRED,
                &credentials,
                &length
            ) != 0 || credentials.uid != ::getuid()) {
            detail::sendAll(fd, "ERROR denied\nEND\n");
            return;
        }

        std::string request;
        char buffer[1024];

        // Short poll interval plus a stop check keeps shutdown prompt even
        // when a client stalls halfway through a request.
        while (request.find('\n') == std::string::npos &&
               request.size() < 8192 && !stop_.load()) {
            pollfd descriptor {fd, POLLIN, 0};
            const int ready = ::poll(&descriptor, 1, 50);

            if (ready < 0) {
                if (errno == EINTR)
                    continue;
                break;
            }

            if (ready == 0)
                continue;

            const ssize_t count = ::read(fd, buffer, sizeof(buffer));

            if (count > 0) {
                request.append(buffer, static_cast<std::size_t>(count));
            } else if (count == 0) {
                break;
            } else if (errno != EINTR) {
                break;
            }
        }

        if (stop_.load())
            return;

        if (request.find('\n') == std::string::npos) {
            // Some clients send a complete command without the trailing
            // newline (e.g. "PING"). Process it and leave the error to the
            // protocol layer only when the command itself is incomplete.
            const std::string command =
                detail::upper(detail::splitWords(request).empty()
                    ? std::string()
                    : detail::splitWords(request).front());

            if (command != "PING" && command != "INFO" &&
                command != "OBJECTS" && command != "FIELDS" &&
                command != "GET" && command != "SET" &&
                command != "CALL" && command != "LOGS") {
                detail::sendAll(fd, "ERROR incomplete request\nEND\n");
                return;
            }

            for (const std::string& line : process(request)) {
                if (stop_.load())
                    break;
                detail::sendAll(fd, line + "\n");
            }
            return;
        }

        for (const std::string& line : process(request)) {
            if (stop_.load())
                break;
            detail::sendAll(fd, line + "\n");
        }
    }

    static std::vector<std::string> process(const std::string& request) {
        const std::vector<std::string> words =
            detail::splitWords(request);

        if (words.empty())
            return {"ERROR empty request", "END"};

        const std::string command = detail::upper(words.front());
        std::vector<std::string> lines;

        if (command == "PING") {
            lines.push_back(
                "PONG " + encode(registry().processName()) + " " +
                std::to_string(static_cast<long long>(::getpid()))
            );
        } else if (command == "INFO") {
            const std::vector<std::string> objects = registry().objectLines();
            lines.push_back(
                "PROCESS " + encode(registry().processName()) + " " +
                std::to_string(static_cast<long long>(::getpid()))
            );
            lines.push_back(
                "OBJECTS " + std::to_string(objects.size())
            );
            lines.insert(lines.end(), objects.begin(), objects.end());
        } else if (command == "OBJECTS") {
            lines = registry().objectLines();
        } else if (command == "FIELDS") {
            lines = registry().fieldLines(
                words.size() > 1 ? decode(words[1]) : std::string()
            );
        } else if (command == "GET") {
            if (words.size() < 2) {
                lines.push_back("ERROR usage: GET <object.field>");
            } else {
                const std::string reference = decode(words[1]);
                const Registry::ReadResult result = registry().read(reference);

                if (!result.outcome.ok)
                    lines.push_back("ERROR " + result.outcome.value);
                else
                    lines.push_back(
                        "VALUE " + encode(reference) + " " +
                        encode(result.outcome.value)
                    );
            }
        } else if (command == "SET") {
            if (words.size() < 3) {
                lines.push_back("ERROR usage: SET <object.field> <value>");
            } else {
                const std::string reference = decode(words[1]);
                const std::string value = decode(detail::joinWords(words, 2));
                if (!registry().set(reference, value)) {
                    lines.push_back("ERROR cannot set " + encode(reference));
                } else {
                    const Registry::ReadResult result =
                        registry().read(reference);

                    if (!result.outcome.ok)
                        lines.push_back("ERROR " + result.outcome.value);
                    else
                        lines.push_back(
                            "VALUE " + encode(reference) + " " +
                            encode(result.outcome.value)
                        );
                }
            }
        } else if (command == "CALL") {
            if (words.size() < 2) {
                lines.push_back("ERROR usage: CALL <object.action> [args]");
            } else {
                const std::string reference = decode(words[1]);
                std::vector<std::string> args;
                args.reserve(words.size() > 2 ? words.size() - 2 : 0);

                for (std::size_t i = 2; i < words.size(); ++i)
                    args.push_back(decode(words[i]));

                const Registry::CallResult result =
                    registry().invoke(reference, args);

                if (!result.outcome.ok)
                    lines.push_back("ERROR " + result.outcome.value);
                else
                    lines.push_back(
                        "OK " + encode(reference) + " " + encode(result.outcome.value)
                    );
            }
        } else if (command == "LOGS") {
            std::size_t count = 20;

            if (words.size() > 1) {
                try {
                    count = static_cast<std::size_t>(std::stoul(words[1]));
                } catch (const std::exception&) {
                    count = 20;
                }
            }

            for (const std::string& line : registry().logLines(count))
                lines.push_back("LOG " + encode(line));
        } else {
            lines.push_back("ERROR unknown command " + command);
        }

        lines.push_back("END");
        return lines;
    }

    std::mutex startMutex_;
    bool started_ = false;
    bool stopping_ = false;
    std::atomic<bool> stop_ {false};
    int serverFd_ = -1;
    std::string path_;
    std::thread thread_;
};

struct Target {
    struct Identity {
        std::string path;
        std::string name;
        long pid = -1;
    } identity;
};

inline RequestResult request(
    const std::string& path,
    const std::string& line
) {
    RequestResult result;
    int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);

    if (fd < 0)
        return {false, {"error: could not create control socket"}};

    sockaddr_un address {};
    if (!detail::fillAddress(path, address)) {
        ::close(fd);
        return {false, {"error: control socket path is too long"}};
    }

    const int flags = ::fcntl(fd, F_GETFL, 0);
    ::fcntl(fd, F_SETFL, flags | O_NONBLOCK);

    int connected = ::connect(
        fd,
        reinterpret_cast<sockaddr*>(&address),
        sizeof(address)
    );

    if (connected < 0 && (errno == EINPROGRESS || errno == EALREADY)) {
        pollfd descriptor {fd, POLLOUT, 0};

        if (::poll(&descriptor, 1, 1000) <= 0) {
            ::close(fd);
            return {false, {"error: control connection timed out"}};
        }

        int error = 0;
        socklen_t length = sizeof(error);
        ::getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &length);
        connected = error == 0 ? 0 : -1;
    }

    if (connected < 0) {
        ::close(fd);
        return {false, {"error: could not connect to " + path}};
    }

    ::fcntl(fd, F_SETFL, flags);

    if (!detail::sendAll(fd, line + "\n")) {
        ::close(fd);
        return {false, {"error: could not send control request"}};
    }

    std::string response;
    char buffer[1024];
    bool complete = false;

    while (!complete) {
        pollfd descriptor {fd, POLLIN, 0};

        if (::poll(&descriptor, 1, 1000) <= 0) {
            ::close(fd);

            // END may already have arrived in a previous read; do not report
            // a timeout when the reply is complete.
            if (complete) {
                RequestResult done;
                for (const std::string& line : detail::splitLines(response)) {
                    if (line == "END")
                        continue;
                    if (line.rfind("ERROR ", 0) == 0)
                        done.response.ok = false;
                    done.response.lines.push_back(line);
                }
                if (done.response.lines.empty())
                    done.response.ok = false;
                return done;
            }

            return {
                false,
                detail::responseLinesWithError(
                    response, "control response timed out"
                )
            };
        }

        const ssize_t count = ::read(fd, buffer, sizeof(buffer));

        if (count <= 0)
            break;

        response.append(buffer, static_cast<std::size_t>(count));

        // END is the mandatory protocol terminator: a truncated response is
        // never a successful request, even if it carried useful lines.
        complete = response.find("END\n") != std::string::npos;

        if (response.size() > 65536)
            break;
    }

    ::close(fd);

    if (!complete)
        return {
            false,
            detail::responseLinesWithError(
                response, "control response missing END"
            )
        };

    for (const std::string& responseLine : detail::splitLines(response)) {
        if (responseLine == "END")
            continue;

        if (responseLine.rfind("ERROR ", 0) == 0)
            result.response.ok = false;

        result.response.lines.push_back(responseLine);
    }

    if (result.response.lines.empty())
        result.response.ok = false;

    return result;
}

inline std::vector<Target> discoverTargets() {
    std::vector<Target> targets;
    std::error_code error;
    const std::string directory = detail::socketDirectory();

    if (!std::filesystem::exists(directory, error))
        return targets;

    for (const auto& entry :
         std::filesystem::directory_iterator(directory, error)) {
        if (error)
            break;

        const std::string path = entry.path().string();
        const std::string file = entry.path().filename().string();

        if (file.rfind("pixel-", 0) != 0 ||
            file.size() < 8 ||
            file.substr(file.size() - 5) != ".sock")
            continue;

        const RequestResult ping = request(path, "PING");

        // Even an incomplete reply keeps its PONG line; the socket is clearly
        // alive and can still be used as a control target.
        if (ping.response.lines.empty() ||
            ping.response.lines.front().rfind("PONG ", 0) != 0)
            continue;

        const std::vector<std::string> words =
            detail::splitWords(ping.response.lines.front());

        if (words.empty())
            continue;

        Target target;
        target.identity.path = path;
        target.identity.name = words.size() > 1 ? decode(words[1]) : path;
        target.identity.pid = -1;

        if (words.size() > 2) {
            try {
                target.identity.pid = static_cast<long>(std::stol(words[2]));
            } catch (const std::exception&) {
                target.identity.pid = -1;
            }
        }

        targets.push_back(std::move(target));
    }

    return targets;
}

inline Server& server() {
    static Server instance;
    return instance;
}

inline void ensureServer() {
    server().ensure();
}

inline Registry& registry() {
    static Registry instance;
    ensureServer();
    return instance;
}

inline void log(std::string line) {
    registry().log(std::move(line));
}

} // namespace Pixel::Control
