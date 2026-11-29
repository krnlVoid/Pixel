#pragma once

#include "help.hpp"
#include "shell_lexer.hpp"
#include "shell_parser.hpp"

#include "../src/IO/text.hpp"

#include <algorithm>
#include <cerrno>
#include <cctype>
#include <cstdlib>
#include <deque>
#include <poll.h>
#include <sstream>
#include <string>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unordered_map>
#include <utility>
#include <vector>

extern char** environ;

namespace Pixel::Shell {

struct Value {
    enum class Type {
        String,
        Number,
        Boolean
    } type = Type::String;

    std::string text;
    double number = 0.0;
    bool boolean = false;

    static Value stringValue(std::string value) {
        Value result;
        result.type = Type::String;
        result.text = std::move(value);
        return result;
    }

    static Value numberValue(double value) {
        Value result;
        result.type = Type::Number;
        result.number = value;
        return result;
    }

    static Value booleanValue(bool value) {
        Value result;
        result.type = Type::Boolean;
        result.boolean = value;
        return result;
    }

    std::string str() const {
        switch (type) {
            case Type::Number: {
                std::ostringstream out;
                out << number;
                return out.str();
            }
            case Type::Boolean:
                return boolean ? "true" : "false";
            case Type::String:
            default:
                return text;
        }
    }

    bool truthy() const {
        switch (type) {
            case Type::Number:
                return number != 0.0;
            case Type::Boolean:
                return boolean;
            case Type::String:
            default:
                return !text.empty();
        }
    }
};

struct ExecutionResult {
    std::vector<std::string> lines;
    bool success = true;

    // 'cls' clears output that has already been printed. Queued output from
    // earlier statements in the same submission must be cleared as well,
    // otherwise "help && cls" would print help after the screen was cleared.
    bool clearOutput = false;
};

enum class SubmitResult {
    Executed,
    NeedMore,
    Done
};

inline std::string currentWorkingDirectory() {
    std::vector<char> buffer(4096);

    while (true) {
        if (::getcwd(buffer.data(), buffer.size()) != nullptr)
            return std::string(buffer.data());

        if (errno != ERANGE)
            return {};

        buffer.resize(buffer.size() * 2);
    }
}

struct Session {
    std::unordered_map<std::string, Value> variables;
    std::vector<std::string> history;
    std::size_t historyPosition = 0;

    std::deque<std::string> output;
    std::string input;
    std::string pending;

    bool continuing = false;
    bool done = false;

    // cd is a session builtin: the embedding process never changes its own
    // current directory, but every spawned command starts here.
    std::string workingDirectory = currentWorkingDirectory();
    std::string previousDirectory;

    static constexpr std::size_t maxOutputLines =
        Pixel::IO::TextOutput::maxLines;

    void print(std::string line) {
        Pixel::IO::appendLine(output, std::move(line), maxOutputLines);
    }

    void error(const std::string& message) {
        print("error: " + message);
    }

    void historyBack() {
        if (history.empty())
            return;

        if (historyPosition > 0)
            --historyPosition;

        input = history[historyPosition];
    }

    void historyForward() {
        if (history.empty())
            return;

        if (historyPosition + 1 < history.size()) {
            ++historyPosition;
            input = history[historyPosition];
        } else {
            historyPosition = history.size();
            input.clear();
        }
    }

    std::vector<std::string> visibleLines(std::size_t count) const {
        return Pixel::IO::visibleLines(output, count);
    }

    SubmitResult submit(const std::string& line, bool echo = true);
};

namespace Detail {

inline bool parseNumber(const std::string& text, double& result) {
    try {
        std::size_t used = 0;
        result = std::stod(text, &used);
        return used == text.size();
    } catch (...) {
        return false;
    }
}

inline std::string lower(std::string value) {
    return Pixel::IO::lower(std::move(value));
}

inline bool containsIgnoreCase(
    const std::string& text,
    const std::string& needle
) {
    return Pixel::IO::containsIgnoreCase(text, needle);
}

inline std::string variableName(const std::string& token) {
    if (token.size() > 2 && token.front() == '$' && token[1] == '{' &&
        token.back() == '}')
        return token.substr(2, token.size() - 3);

    if (!token.empty() && token.front() == '$')
        return token.substr(1);

    return token;
}

inline Value lookup(const Session& session, const std::string& name) {
    const std::string key = variableName(name);
    const auto found = session.variables.find(key);

    if (found != session.variables.end())
        return found->second;

    if (const char* environment = std::getenv(key.c_str()))
        return Value::stringValue(environment);

    return Value::stringValue("");
}

inline std::string expandWord(const std::string& word, const Session& session) {
    if (!word.empty() && word.front() == '$')
        return lookup(session, word).str();

    std::string result;

    for (std::size_t i = 0; i < word.size();) {
        if (word[i] != '$' || i + 1 >= word.size()) {
            result.push_back(word[i]);
            ++i;
            continue;
        }

        std::size_t end = i + 1;

        if (word[end] == '{') {
            while (end < word.size() && word[end] != '}')
                ++end;

            if (end < word.size())
                ++end;
        } else {
            while (end < word.size() &&
                   (std::isalnum(static_cast<unsigned char>(word[end])) != 0 ||
                    word[end] == '_'))
                ++end;
        }

        result += lookup(session, word.substr(i, end - i)).str();
        i = end;
    }

    return result;
}

class ExpressionEvaluator {
public:
    ExpressionEvaluator(
        const std::vector<Token>& tokens,
        Session& session
    ) : tokens_(tokens), session_(session) {
    }

    Value evaluate() {
        const Value result = parseOr();

        if (!failed_ && peek().kind != TokenKind::End)
            fail("unexpected token in expression");

        return result;
    }

    bool failed() const {
        return failed_;
    }

    const std::string& error() const {
        return error_;
    }

private:
    const std::vector<Token>& tokens_;
    Session& session_;
    std::size_t position_ = 0;
    bool failed_ = false;
    std::string error_;

    const Token& peek() const {
        static const Token end {};
        return position_ < tokens_.size() ? tokens_[position_] : end;
    }

    bool isSymbol(const char* text) const {
        return peek().kind == TokenKind::Symbol && peek().text == text;
    }

    bool match(const char* text) {
        if (!isSymbol(text))
            return false;

        ++position_;
        return true;
    }

    void fail(const std::string& message) {
        if (!failed_) {
            failed_ = true;
            error_ = message;
        }
    }

    static bool bothNumbers(const Value& a, const Value& b) {
        double ignored = 0.0;
        return parseNumber(a.str(), ignored) && parseNumber(b.str(), ignored);
    }

    Value parseOr() {
        Value left = parseAnd();

        while (match("||")) {
            const Value right = parseAnd();
            left = Value::booleanValue(left.truthy() || right.truthy());
        }

        return left;
    }

    Value parseAnd() {
        Value left = parseEquality();

        while (match("&&")) {
            const Value right = parseEquality();
            left = Value::booleanValue(left.truthy() && right.truthy());
        }

        return left;
    }

    Value parseEquality() {
        Value left = parseRelational();
        bool invert = false;

        while (isSymbol("==") || isSymbol("!=")) {
            invert = match("!=");
            if (!invert)
                match("==");

            const Value right = parseRelational();
            bool equal = false;

            if (bothNumbers(left, right)) {
                double a = 0.0;
                double b = 0.0;
                parseNumber(left.str(), a);
                parseNumber(right.str(), b);
                equal = a == b;
            } else {
                equal = left.str() == right.str();
            }

            left = Value::booleanValue(invert ? !equal : equal);
        }

        return left;
    }

    Value parseRelational() {
        Value left = parseAdditive();

        while (isSymbol("<") || isSymbol("<=") ||
               isSymbol(">") || isSymbol(">=")) {
            const std::string op = peek().text;
            advance();

            const Value right = parseAdditive();
            bool result = false;

            if (bothNumbers(left, right)) {
                double a = 0.0;
                double b = 0.0;
                parseNumber(left.str(), a);
                parseNumber(right.str(), b);

                if (op == "<") result = a < b;
                else if (op == "<=") result = a <= b;
                else if (op == ">") result = a > b;
                else result = a >= b;
            } else {
                if (op == "<") result = left.str() < right.str();
                else if (op == "<=") result = left.str() <= right.str();
                else if (op == ">") result = left.str() > right.str();
                else result = left.str() >= right.str();
            }

            left = Value::booleanValue(result);
        }

        return left;
    }

    Value parseAdditive() {
        Value left = parseMultiplicative();

        while (isSymbol("+") || isSymbol("-")) {
            const bool add = match("+");
            if (!add)
                match("-");

            const Value right = parseMultiplicative();
            double a = 0.0;
            double b = 0.0;
            parseNumber(left.str(), a);
            parseNumber(right.str(), b);
            left = Value::numberValue(add ? a + b : a - b);
        }

        return left;
    }

    Value parseMultiplicative() {
        Value left = parseUnary();

        while (isSymbol("*") || isSymbol("/")) {
            const bool multiply = match("*");
            if (!multiply)
                match("/");

            const Value right = parseUnary();
            double a = 0.0;
            double b = 0.0;
            parseNumber(left.str(), a);
            parseNumber(right.str(), b);

            if (!multiply && b == 0.0) {
                fail("division by zero");
                return Value::numberValue(0.0);
            }

            left = Value::numberValue(multiply ? a * b : a / b);
        }

        return left;
    }

    Value parseUnary() {
        if (match("!"))
            return Value::booleanValue(!parseUnary().truthy());

        if (match("-")) {
            double value = 0.0;
            parseNumber(parseUnary().str(), value);
            return Value::numberValue(-value);
        }

        return parsePrimary();
    }

    Value parsePrimary() {
        const Token token = peek();

        if (token.kind == TokenKind::Number) {
            ++position_;
            double value = 0.0;
            parseNumber(token.text, value);
            return Value::numberValue(value);
        }

        if (token.kind == TokenKind::String) {
            ++position_;
            return Value::stringValue(token.text);
        }

        if (token.kind == TokenKind::Identifier) {
            ++position_;

            if (token.text == "true")
                return Value::booleanValue(true);

            if (token.text == "false")
                return Value::booleanValue(false);

            return lookup(session_, token.text);
        }

        if (isSymbol("(")) {
            ++position_;
            const Value value = parseOr();

            if (!match(")"))
                fail("missing ')' in expression");

            return value;
        }

        fail("unexpected token in expression");
        return Value::stringValue("");
    }

    void advance() {
        if (peek().kind != TokenKind::End)
            ++position_;
    }
};

inline Value evaluateExpression(
    const std::vector<Token>& tokens,
    Session& session,
    std::string* error = nullptr
) {
    ExpressionEvaluator evaluator(tokens, session);
    const Value value = evaluator.evaluate();

    if (evaluator.failed() && error)
        *error = evaluator.error();

    return value;
}

inline std::vector<std::string> expandedWords(
    const Command& command,
    const Session& session
) {
    std::vector<std::string> result;
    result.reserve(command.words.size());

    for (const Word& word : command.words)
        result.push_back(expandWord(word.text, session));

    return result;
}

inline std::string joinArguments(const std::vector<std::string>& args) {
    std::string result;

    for (std::size_t i = 0; i < args.size(); ++i) {
        if (i)
            result.push_back(' ');
        result += args[i];
    }

    return result;
}

inline std::string commandSource(const Command& command) {
    if (!command.source.empty())
        return command.source;

    std::vector<std::string> parts;
    parts.reserve(command.words.size());

    for (const Word& word : command.words)
        parts.push_back(Pixel::IO::quoteArgument(word.text));

    return joinArguments(parts);
}

inline bool needsRealShell(const Command& command) {
    // '|', '&&' and '||' are parsed by Pixel, so they are no longer part of a
    // single command source. Everything else that looks like a shell operator
    // is still handed to /bin/sh -c.
    return Pixel::IO::hasShellMetacharacters(command.source);
}

enum class BuiltinKind {
    None,
    Echo,
    Cd,
    Pwd,
    Clear,
    Help,
    Set,
    Exit,
    True,
    False
};

inline BuiltinKind builtinKind(const std::string& name) {
    if (name == "echo" || name == "write-output" || name == "write-host")
        return BuiltinKind::Echo;
    if (name == "cd" || name == "set-location")
        return BuiltinKind::Cd;
    if (name == "pwd" || name == "get-location")
        return BuiltinKind::Pwd;
    if (name == "clear" || name == "cls" || name == "clear-host")
        return BuiltinKind::Clear;
    if (name == "help" || name == "get-help" || name == "man")
        return BuiltinKind::Help;
    if (name == "set")
        return BuiltinKind::Set;
    if (name == "exit" || name == "quit")
        return BuiltinKind::Exit;
    if (name == "true")
        return BuiltinKind::True;
    if (name == "false")
        return BuiltinKind::False;

    return BuiltinKind::None;
}

inline std::string valueAfterFlag(
    const std::vector<std::string>& args,
    const std::string& flag
) {
    for (std::size_t i = 0; i + 1 < args.size(); ++i) {
        if (lower(args[i]) == flag)
            return args[i + 1];
    }

    return {};
}

inline bool hasArgument(
    const std::vector<std::string>& args,
    const std::string& flag
) {
    return std::any_of(
        args.begin(),
        args.end(),
        [&](const std::string& arg) {
            return lower(arg) == flag;
        }
    );
}

inline std::string firstValueArgument(const std::vector<std::string>& args) {
    for (std::size_t i = 1; i < args.size(); ++i) {
        if (!args[i].empty() && args[i][0] != '-')
            return args[i];
    }

    return {};
}

// Returns the POSIX command line that replaces a PowerShell cmdlet. An empty
// result means the command is already POSIX or is handled as a builtin.
inline std::string aliasBase(
    const std::string& name,
    const std::vector<std::string>& args
) {
    if (name == "get-childitem" || name == "dir")
        return "ls -la";
    if (name == "get-content" || name == "type") {
        if (!valueAfterFlag(args, "-tail").empty())
            return "tail -n";
        if (!valueAfterFlag(args, "-head").empty())
            return "head -n";
        return "cat";
    }
    if (name == "get-command")
        return "command -v";
    if (name == "get-item")
        return "ls -ld";
    if (name == "new-item") {
        const std::string type = lower(valueAfterFlag(args, "-itemtype"));
        return type == "directory" || type == "dir" ? "mkdir -p" : "touch";
    }
    if (name == "remove-item")
        return "rm -r";
    if (name == "copy-item")
        return "cp -r";
    if (name == "move-item" || name == "rename-item")
        return "mv";
    if (name == "get-process")
        return "ps -eo pid,comm,pcpu";
    if (name == "stop-process") {
        if (!valueAfterFlag(args, "-id").empty())
            return "kill";
        return "pkill --";
    }
    if (name == "select-string") {
        if (hasArgument(args, "-casesensitive"))
            return "grep --";
        return "grep -i --";
    }
    if (name == "sort-object")
        return "sort";
    if (name == "measure-object")
        return "wc";
    if (name == "get-date")
        return "date";
    if (name == "select-object") {
        if (!valueAfterFlag(args, "-first").empty())
            return "head -n";
        if (!valueAfterFlag(args, "-last").empty())
            return "tail -n";
        return "cat";
    }
    if (name == "where-object")
        return "grep";
    if (name == "format-table")
        return "column -t";
    if (name == "out-string")
        return "cat";
    if (name == "write-error")
        return "echo";
    if (name == "test-path")
        return "__test_path__";

    return {};
}

inline std::size_t shellOperatorStart(const std::string& source) {
    std::size_t position = source.find_first_of("><&;`");

    const std::size_t logicalOr = source.find("||");
    if (logicalOr != std::string::npos &&
        (position == std::string::npos || logicalOr < position))
        position = logicalOr;

    return position;
}

inline std::string translateCommandLine(
    const Command& command,
    const Session& session
) {
    const std::string source = commandSource(command);

    if (command.words.empty())
        return source;

    const std::vector<std::string> args = expandedWords(command, session);
    const std::string name = lower(args.front());
    const std::string base = aliasBase(name, args);

    if (base.empty())
        return source;

    if (base == "__test_path__") {
        std::string path = valueAfterFlag(args, "-path");
        if (path.empty())
            path = firstValueArgument(args);

        return "if test -e " + Pixel::IO::quoteArgument(path) +
               "; then echo True; else echo False; fi";
    }

    // Everything from the first shell operator on is kept verbatim: users can
    // still write Get-ChildItem > files.txt or Remove-Item x 2>&1.
    const std::size_t operatorPosition = shellOperatorStart(source);
    std::size_t wordLimit = args.size();

    if (operatorPosition != std::string::npos &&
        !command.words.empty()) {
        const std::size_t wordBase = command.words.front().start;

        for (std::size_t i = 0; i < command.words.size(); ++i) {
            if (command.words[i].start >= wordBase &&
                command.words[i].start - wordBase >= operatorPosition) {
                wordLimit = i;
                break;
            }
        }
    }

    std::vector<std::string> options;
    std::vector<std::string> operands;
    std::string processFilter;

    for (std::size_t i = 1; i < wordLimit;) {
        const std::string flag = lower(args[i]);

        if (flag == "-name" && name == "get-process") {
            if (i + 1 < wordLimit) {
                processFilter =
                    "| grep -i -- " + Pixel::IO::quoteArgument(args[i + 1]);
                i += 2;
            } else {
                ++i;
            }
        } else if ((flag == "-name" || flag == "-id") &&
                   name == "stop-process") {
            if (i + 1 < wordLimit) {
                operands.push_back(Pixel::IO::quoteArgument(args[i + 1]));
                i += 2;
            } else {
                ++i;
            }
        } else if (flag == "-pattern" && name == "select-string") {
            if (i + 1 < wordLimit) {
                options.push_back(Pixel::IO::quoteArgument(args[i + 1]));
                i += 2;
            } else {
                ++i;
            }
        } else if (flag == "-tail" || flag == "-head" ||
                   flag == "-first" || flag == "-last") {
            if (i + 1 < wordLimit) {
                options.push_back(Pixel::IO::quoteArgument(args[i + 1]));
                i += 2;
            } else {
                ++i;
            }
        } else if (flag == "-itemtype") {
            i += (i + 1 < wordLimit ? 2 : 1);
        } else if (flag == "-path" || flag == "-destination") {
            if (i + 1 < wordLimit) {
                operands.push_back(Pixel::IO::quoteArgument(args[i + 1]));
                i += 2;
            } else {
                ++i;
            }
        } else if (flag == "-casesensitive" || flag == "-simplematch") {
            ++i;
        } else if (flag == "-force") {
            if (name == "get-childitem")
                options.push_back("-a");
            else if (name == "remove-item" || name == "copy-item" ||
                     name == "move-item")
                options.push_back("-f");
            ++i;
        } else if (flag == "-recurse") {
            options.push_back(name == "get-childitem" ? "-R" : "-r");
            ++i;
        } else {
            operands.push_back(Pixel::IO::quoteArgument(args[i]));
            ++i;
        }
    }

    std::string result = base;

    for (const std::string& option : options) {
        result.push_back(' ');
        result += option;
    }

    for (const std::string& operand : operands) {
        result.push_back(' ');
        result += operand;
    }

    if (!processFilter.empty()) {
        result.push_back(' ');
        result += processFilter;
    }

    if (operatorPosition != std::string::npos) {
        result.push_back(' ');
        result += source.substr(operatorPosition);
    }

    return result;
}

inline std::vector<std::string> buildEnvironment(const Session& session) {
    std::vector<std::string> environment;

    if (::environ != nullptr) {
        for (char** entry = ::environ; *entry != nullptr; ++entry)
            environment.emplace_back(*entry);
    }

    const auto replace = [&](const std::string& key, std::string value) {
        const std::string prefix = key + "=";
        const auto found = std::find_if(
            environment.begin(),
            environment.end(),
            [&](const std::string& entry) {
                return entry.rfind(prefix, 0) == 0;
            }
        );

        if (found == environment.end())
            environment.push_back(prefix + value);
        else
            *found = prefix + value;
    };

    for (const auto& entry : session.variables) {
        if (entry.first.empty() ||
            entry.first.find('=') != std::string::npos)
            continue;

        replace(entry.first, entry.second.str());
    }

    if (!session.workingDirectory.empty())
        replace("PWD", session.workingDirectory);

    return environment;
}

inline ExecutionResult runSystem(
    const std::string& line,
    const std::vector<std::string>& input,
    const Session& session
) {
    int inputPipe[2] = {-1, -1};
    int outputPipe[2] = {-1, -1};

    if (::pipe(inputPipe) != 0)
        return {{"error: could not create input pipe"}, false};

    if (::pipe(outputPipe) != 0) {
        ::close(inputPipe[0]);
        ::close(inputPipe[1]);
        return {{"error: could not create output pipe"}, false};
    }

    std::vector<std::string> environment = buildEnvironment(session);
    std::vector<char*> envp;
    envp.reserve(environment.size() + 1);

    for (std::string& entry : environment)
        envp.push_back(entry.data());

    envp.push_back(nullptr);

    char* argv[] = {
        const_cast<char*>("/bin/sh"),
        const_cast<char*>("-c"),
        const_cast<char*>(line.c_str()),
        nullptr
    };

    const pid_t child = ::fork();

    if (child < 0) {
        ::close(inputPipe[0]);
        ::close(inputPipe[1]);
        ::close(outputPipe[0]);
        ::close(outputPipe[1]);
        return {{"error: could not fork command"}, false};
    }

    if (child == 0) {
        ::dup2(inputPipe[0], STDIN_FILENO);
        ::dup2(outputPipe[1], STDOUT_FILENO);
        ::dup2(outputPipe[1], STDERR_FILENO);

        ::close(inputPipe[0]);
        ::close(inputPipe[1]);
        ::close(outputPipe[0]);
        ::close(outputPipe[1]);

        if (!session.workingDirectory.empty() &&
            ::chdir(session.workingDirectory.c_str()) != 0)
            ::_exit(126);

        ::execve("/bin/sh", argv, envp.data());
        ::_exit(127);
    }

    ::close(inputPipe[0]);
    ::close(outputPipe[1]);

    Pixel::IO::IgnoreSigPipe sigPipe;

    const std::string payload = Pixel::IO::joinLines(input);
    std::size_t written = 0;
    std::string output;
    bool writeOpen = true;
    bool readOpen = true;

    while (writeOpen || readOpen) {
        struct pollfd descriptors[2] {};
        int writeIndex = -1;
        int readIndex = -1;
        int count = 0;

        if (writeOpen) {
            writeIndex = count;
            descriptors[count++] = {inputPipe[1], POLLOUT, 0};
        }

        if (readOpen) {
            readIndex = count;
            descriptors[count++] = {outputPipe[0], POLLIN, 0};
        }

        const int ready = ::poll(descriptors, static_cast<nfds_t>(count), -1);

        if (ready < 0) {
            if (errno == EINTR)
                continue;
            break;
        }

        if (writeIndex >= 0 &&
            (descriptors[writeIndex].revents &
             (POLLOUT | POLLERR | POLLHUP)) != 0) {
            if (written >= payload.size()) {
                ::close(inputPipe[1]);
                writeOpen = false;
            } else {
                const ssize_t amount = ::write(
                    inputPipe[1],
                    payload.data() + written,
                    payload.size() - written
                );

                if (amount > 0) {
                    written += static_cast<std::size_t>(amount);
                } else if (amount == 0 || errno != EINTR) {
                    ::close(inputPipe[1]);
                    writeOpen = false;
                }
            }
        }

        if (readIndex >= 0 &&
            (descriptors[readIndex].revents &
             (POLLIN | POLLERR | POLLHUP)) != 0) {
            char chunk[4096];
            const ssize_t amount =
                ::read(outputPipe[0], chunk, sizeof(chunk));

            if (amount > 0) {
                output.append(chunk, static_cast<std::size_t>(amount));
            } else if (amount == 0 || errno != EINTR) {
                ::close(outputPipe[0]);
                readOpen = false;
            }
        }
    }

    if (writeOpen)
        ::close(inputPipe[1]);
    if (readOpen)
        ::close(outputPipe[0]);

    int status = 0;
    while (::waitpid(child, &status, 0) < 0 && errno == EINTR) {
    }

    int exitCode = 1;

    if (WIFEXITED(status))
        exitCode = WEXITSTATUS(status);
    else if (WIFSIGNALED(status))
        exitCode = 128 + WTERMSIG(status);

    std::vector<std::string> lines = Pixel::IO::splitLines(output);

    if (exitCode != 0) {
        if (lines.empty())
            lines.push_back(
                "error: command exited with status " +
                std::to_string(exitCode)
            );
        else
            lines.push_back(
                "error: command exited with status " +
                std::to_string(exitCode)
            );
    }

    return {std::move(lines), exitCode == 0};
}

inline std::string canonicalDirectory(const std::string& path) {
    if (char* resolved = ::realpath(path.c_str(), nullptr)) {
        const std::string result(resolved);
        std::free(resolved);
        return result;
    }

    return path;
}

inline ExecutionResult runBuiltin(
    BuiltinKind kind,
    const std::vector<std::string>& args,
    const std::vector<std::string>& input,
    Session& session
) {
    switch (kind) {
        case BuiltinKind::Echo:
            if (args.empty())
                return {input, true};
            return {{joinArguments(args)}, true};


        case BuiltinKind::Pwd:
            return {{session.workingDirectory}, true};

        case BuiltinKind::Clear:
            session.output.clear();
            return {{}, true, true};

        case BuiltinKind::Help: {
            if (args.empty())
                return {Help::overview(), true};

            const std::string query = joinArguments(args);
            const std::string key = lower(query);

            if (key.rfind("search ", 0) == 0)
                return {Help::search(query.substr(7)), true};

            for (const auto& entry : Help::catalog()) {
                if (entry.first == key)
                    return {Help::topic(key), true};
            }

            return {Help::commandHelp(query), true};
        }

        case BuiltinKind::Set: {
            for (const std::string& arg : args) {
                const std::size_t equals = arg.find('=');

                if (equals == std::string::npos)
                    return {{"error: use set name=value"}, false};

                const std::string name =
                    variableName(arg.substr(0, equals));
                const std::string value =
                    expandWord(arg.substr(equals + 1), session);

                session.variables[name] = Value::stringValue(value);
            }

            return {{}, true};
        }

        case BuiltinKind::Exit:
            session.done = true;
            return {{}, true};

        case BuiltinKind::True:
            return {{}, true};

        case BuiltinKind::False:
            return {{}, false};

        case BuiltinKind::Cd: {
            std::string target = args.empty()
                ? (std::getenv("HOME") != nullptr ? std::getenv("HOME") : "/")
                : args.front();

            if (target == "-") {
                if (session.previousDirectory.empty())
                    return {{"error: no previous directory"}, false};
                target = session.previousDirectory;
            }

            if (!target.empty() && target.front() != '/' &&
                !session.workingDirectory.empty()) {
                target = session.workingDirectory + "/" + target;
            }

            struct stat info {};
            if (::stat(target.c_str(), &info) != 0 || !S_ISDIR(info.st_mode))
                return {{"error: no such directory: " + target}, false};

            const std::string resolved = canonicalDirectory(target);

            if (resolved.empty() || resolved == session.workingDirectory)
                return {{}, true};

            session.previousDirectory = session.workingDirectory;
            session.workingDirectory = resolved;
            return {{}, true};
        }

        case BuiltinKind::None:
        default:
            return {{"error: not a builtin"}, false};
    }
}

inline ExecutionResult executeCommand(
    const Command& command,
    const std::vector<std::string>& input,
    Session& session
) {
    if (command.words.empty())
        return {{"error: empty command"}, false};

    const std::vector<std::string> args = expandedWords(command, session);
    const std::string name = lower(args.front());
    const BuiltinKind kind = builtinKind(name);

    // "echo x > file" is not an echo builtin: the redirection belongs to the
    // real shell. Plain echo keeps working without spawning a process.
    if (kind != BuiltinKind::None &&
        !(kind == BuiltinKind::Echo && needsRealShell(command))) {
        const std::vector<std::string> builtinArgs(
            args.begin() + 1,
            args.end()
        );
        return runBuiltin(kind, builtinArgs, input, session);
    }

    const std::string line = translateCommandLine(command, session);
    return runSystem(line, input, session);
}

inline ExecutionResult executePipeline(
    const std::vector<Command>& pipeline,
    const std::vector<std::string>& input,
    Session& session
) {
    std::vector<std::string> current = input;
    bool success = true;
    bool clearOutput = false;

    for (const Command& command : pipeline) {
        ExecutionResult result = executeCommand(command, current, session);
        clearOutput = clearOutput || result.clearOutput;

        if (!result.success) {
            success = false;
            current = std::move(result.lines);
            break;
        }

        current = std::move(result.lines);
    }

    if (clearOutput)
        current.clear();

    return {std::move(current), success, clearOutput};
}

inline ExecutionResult executeBlock(
    const Block& block,
    const std::vector<std::string>& input,
    Session& session
);

inline ExecutionResult executeStatement(
    const Statement& statement,
    const std::vector<std::string>& input,
    Session& session
) {
    ExecutionResult result;

    switch (statement.kind) {
        case Statement::Kind::Command:
            return executePipeline(statement.pipeline, input, session);

        case Statement::Kind::Assignment: {
            if (!statement.assignmentValue)
                return result;

            std::string error;
            const Value value = evaluateExpression(
                statement.assignmentValue->tokens,
                session,
                &error
            );

            if (!error.empty()) {
                result.lines.push_back("error: " + error);
                result.success = false;
            } else {
                session.variables[variableName(statement.assignmentName)] =
                    value;
            }

            return result;
        }

        case Statement::Kind::If: {
            if (!statement.ifStatement ||
                !statement.ifStatement->condition)
                return result;

            std::string error;
            const Value condition = evaluateExpression(
                statement.ifStatement->condition->tokens,
                session,
                &error
            );

            if (!error.empty()) {
                result.lines.push_back("error: " + error);
                result.success = false;
                return result;
            }

            const Block& branch = condition.truthy()
                ? statement.ifStatement->thenBlock
                : statement.ifStatement->elseBlock;

            return executeBlock(branch, input, session);
        }

        case Statement::Kind::Chain: {
            if (!statement.chainLeft || !statement.chainRight)
                return result;

            ExecutionResult left = executeStatement(
                *statement.chainLeft,
                input,
                session
            );

            result.lines = left.lines;
            result.success = left.success;
            result.clearOutput = left.clearOutput;

            if (session.done)
                return result;

            const bool runRight =
                statement.chainOperator == ChainOperator::And
                    ? left.success
                    : !left.success;

            if (!runRight)
                return result;

            ExecutionResult right = executeStatement(
                *statement.chainRight,
                {},
                session
            );

            if (right.clearOutput) {
                result.lines.clear();
                result.clearOutput = true;
            }

            result.lines.insert(
                result.lines.end(),
                right.lines.begin(),
                right.lines.end()
            );

            result.success = right.success;
            return result;
        }

        case Statement::Kind::Empty:
        default:
            return result;
    }
}

inline ExecutionResult executeBlock(
    const Block& block,
    const std::vector<std::string>& input,
    Session& session
) {
    ExecutionResult result;
    std::vector<std::string> current = input;

    for (const auto& statement : block.statements) {
        if (!statement)
            continue;

        ExecutionResult statementResult =
            executeStatement(*statement, current, session);

        if (statementResult.clearOutput) {
            result.lines.clear();
            result.clearOutput = true;
        }

        result.lines.insert(
            result.lines.end(),
            statementResult.lines.begin(),
            statementResult.lines.end()
        );

        if (!statementResult.success)
            result.success = false;

        current.clear();
    }

    return result;
}

} // namespace Detail

inline SubmitResult Session::submit(const std::string& line, bool echo) {
    if (done)
        return SubmitResult::Done;

    if (echo)
        print((continuing ? "... " : "> ") + line);

    if (continuing)
        pending += "\n" + line;
    else
        pending = line;

    input.clear();

    Detail::Parser parser(Detail::tokenize(pending), pending);
    Detail::Block block = parser.parse();

    if (parser.incomplete()) {
        continuing = true;
        return SubmitResult::NeedMore;
    }

    continuing = false;
    pending.clear();

    if (!line.empty()) {
        history.push_back(line);
        historyPosition = history.size();
    }

    ExecutionResult result =
        Detail::executeBlock(block, std::vector<std::string> {}, *this);

    for (const std::string& outputLine : result.lines)
        print(outputLine);

    return done ? SubmitResult::Done : SubmitResult::Executed;
}

} // namespace Pixel::Shell
