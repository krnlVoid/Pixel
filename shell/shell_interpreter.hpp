#pragma once

#include "help.hpp"
#include "shell_lexer.hpp"
#include "shell_parser.hpp"

#include "../src/IO/text.hpp"
#include "../src/IO/control.hpp"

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
#include <unistd.h>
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
    };

    struct Data {
        Type type = Type::String;
        std::string text;
        double number = 0.0;
        bool boolean = false;
    } data;

    static Value stringValue(std::string value) {
        Value result;
        result.data.type = Type::String;
        result.data.text = std::move(value);
        return result;
    }

    static Value numberValue(double value) {
        Value result;
        result.data.type = Type::Number;
        result.data.number = value;
        return result;
    }

    static Value booleanValue(bool value) {
        Value result;
        result.data.type = Type::Boolean;
        result.data.boolean = value;
        return result;
    }

    std::string str() const {
        switch (data.type) {
            case Type::Number: {
                std::ostringstream out;
                out << data.number;
                return out.str();
            }
            case Type::Boolean:
                return data.boolean ? "true" : "false";
            case Type::String:
            default:
                return data.text;
        }
    }

    bool truthy() const {
        switch (data.type) {
            case Type::Number:
                return data.number != 0.0;
            case Type::Boolean:
                return data.boolean;
            case Type::String:
            default:
                return !data.text.empty();
        }
    }
};

struct ExecutionResult {
    struct Outcome {
        std::vector<std::string> lines;
        bool success = true;

        // 'cls' clears output that has already been printed. Queued output
        // from earlier statements in the same submission must be cleared as
        // well, otherwise "help && cls" prints help after the screen clears.
        bool clearOutput = false;
    } outcome;

    ExecutionResult() = default;
    ExecutionResult(
        std::vector<std::string> lines,
        bool success,
        bool clearOutput = false
    ) : outcome{std::move(lines), success, clearOutput} {}
};

enum class SubmitResult {
    Executed,
    NeedMore,
    Done
};

// submitDetailed() exposes the clear flag that 'cls' / 'clear' set. submit()
// keeps returning only the SubmitResult for existing callers.
struct SubmitOutcome {
    struct Outcome {
        SubmitResult result = SubmitResult::Done;
        bool clearOutput = false;
    } outcome;

    SubmitOutcome() = default;
    SubmitOutcome(SubmitResult result, bool clearOutput)
        : outcome{result, clearOutput} {}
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
    struct Variables {
        std::unordered_map<std::string, Value> values;
    } variables;

    struct History {
        std::vector<std::string> entries;
        std::size_t position = 0;
    } history;

    struct Io {
        std::deque<std::string> output;
        std::string input;
        std::string pending;
    } io;

    struct State {
        bool continuing = false;
        bool done = false;
    } state;

    // Pixel-Control-Plane state: every Session publishes itself and remembers
    // the process it is currently controlling from a `pixel attach` command.
    struct Control {
        std::string id;
        std::string target;
        std::string targetName;
    } control;

    // cd is a session builtin: the embedding process never changes its own
    // current directory, but every spawned command starts here.
    struct Directory {
        std::string working = currentWorkingDirectory();
        std::string previous;
    } directory;

    static constexpr std::size_t maxOutputLines =
        Pixel::IO::TextOutput::maxLines;

    // Control lambdas capture `this` and each instance owns one registry id.
    // Copying (or moving) would leave those callbacks pointing at the original
    // object and both instances sharing a single registration.
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;
    Session(Session&&) = delete;
    Session& operator=(Session&&) = delete;

    Session() {
        control.id = Pixel::Control::registry().add("session");

        Pixel::Control::registry().expose(
            control.id, "input",
            [this] { return io.input; },
            [this](const std::string& value) {
                io.input = value;
                return true;
            }
        );
        Pixel::Control::registry().expose(
            control.id, "workingDirectory",
            [this] { return directory.working; }
        );
        Pixel::Control::registry().expose(
            control.id, "pending", [this] { return io.pending; }
        );
        Pixel::Control::registry().expose(
            control.id, "continuing",
            [this] { return std::to_string(state.continuing); }
        );
        Pixel::Control::registry().expose(
            control.id, "done",
            [this] { return std::to_string(state.done); },
            [this](const std::string& value) {
                state.done = value == "1" || value == "true";
                return true;
            }
        );
        Pixel::Control::registry().expose(
            control.id, "historySize",
            [this] { return std::to_string(history.entries.size()); }
        );
        Pixel::Control::registry().expose(
            control.id, "outputLines",
            [this] { return std::to_string(io.output.size()); }
        );
        Pixel::Control::registry().expose(
            control.id, "target",
            [this] {
                return control.targetName.empty()
                    ? std::string()
                    : control.targetName;
            }
        );

        Pixel::Control::registry().action(
            control.id, "submit",
            [this](const std::vector<std::string>& args) {
                const std::string line =
                    Pixel::Control::detail::joinWords(args, 0);
                const SubmitResult result = submit(line);

                switch (result) {
                    case SubmitResult::Done: return std::string("done");
                    case SubmitResult::NeedMore: return std::string("more");
                    case SubmitResult::Executed:
                    default: return std::string("executed");
                }
            }
        );
        Pixel::Control::registry().action(
            control.id, "variable",
            [this](const std::vector<std::string>& args) {
                if (args.empty())
                    return std::string("error: usage variable <name> [value]");

                std::string name = args[0];

                if (name.size() > 2 && name.front() == '$' &&
                    name[1] == '{' && name.back() == '}')
                    name = name.substr(2, name.size() - 3);
                else if (!name.empty() && name.front() == '$')
                    name.erase(name.begin());

                if (args.size() == 1) {
                    auto it = variables.values.find(name);

                    if (it == variables.values.end())
                        return std::string("error: unknown variable ") + name;

                    return it->second.str();
                }

                const std::string value =
                    Pixel::Control::detail::joinWords(args, 1);
                variables.values[name] = Value::stringValue(value);
                return value;
            }
        );

        Pixel::Control::registry().log(control.id + " created");
    }

    ~Session() {
        Pixel::Control::registry().log(control.id + " destroyed");
        Pixel::Control::registry().remove(control.id);
    }

    void print(std::string line) {
        Pixel::IO::appendLine(io.output, std::move(line), maxOutputLines);
    }

    void error(const std::string& message) {
        print("error: " + message);
    }

    void historyBack() {
        if (history.entries.empty())
            return;

        if (history.position > 0)
            --history.position;

        io.input = history.entries[history.position];
    }

    void historyForward() {
        if (history.entries.empty())
            return;

        if (history.position + 1 < history.entries.size()) {
            ++history.position;
            io.input = history.entries[history.position];
        } else {
            history.position = history.entries.size();
            io.input.clear();
        }
    }

    std::vector<std::string> visibleLines(std::size_t count) const {
        return Pixel::IO::visibleLines(io.output, count);
    }

    SubmitOutcome submitDetailed(const std::string& line, bool echo = true);

    // Compatibility: submit() keeps returning only SubmitResult, so it loses
    // the clear flag of `cls` / `clear`. Canonical path: Session::Submit::run()
    // or Shell::Execution::run(), both of which return the full SubmitOutcome.
    SubmitResult submit(const std::string& line, bool echo = true);

    // Structured API: session state is grouped by what it does. Definitions
    // live in shell.hpp; the old public fields and methods stay unchanged.
    struct Submit {
        static SubmitOutcome detailed(
            Session&, const std::string&, bool echo = false
        );
        static SubmitOutcome run(
            Session&, const std::string&, bool echo = false
        );
        static bool done(const Session&);
    };

    struct Output {
        static std::size_t count(const Session&);
        static std::string last(const Session&);
        static void clear(Session&);
    };

    struct HistoryAccess {
        static std::size_t count(const Session&);
        static std::string previous(const Session&);
    };

    struct Location {
        static std::string current(const Session&);
        static std::string earlier(const Session&);
    };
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
    const auto found = session.variables.values.find(key);

    if (found != session.variables.values.end())
        return found->second;

    if (const char* environment = std::getenv(key.c_str()))
        return Value::stringValue(environment);

    return Value::stringValue("");
}

// Expands every "$name" / "${name}" occurrence, including when the variable
// is followed by plain text ("$HOME/bin"). Backslash escapes are only removed
// when the word is being materialised as data (builtins and alias arguments);
// the original command source keeps them for /bin/sh.
inline std::string expandWord(
    const std::string& word,
    const Session& session,
    bool processEscapes = true
) {
    std::string result;

    for (std::size_t i = 0; i < word.size();) {
        if (processEscapes && word[i] == '\\' && i + 1 < word.size()) {
            result.push_back(word[i + 1]);
            i += 2;
            continue;
        }

        if (word[i] != '$' || i + 1 >= word.size()) {
            result.push_back(word[i]);
            ++i;
            continue;
        }

        std::size_t end = i + 1;

        if (word[end] == '{') {
            const std::size_t close = word.find('}', end + 1);

            if (close == std::string::npos) {
                result.push_back('$');
                ++i;
                continue;
            }

            end = close + 1;
        } else {
            while (end < word.size() &&
                   (std::isalnum(static_cast<unsigned char>(word[end])) != 0 ||
                    word[end] == '_'))
                ++end;

            if (end == i + 1) {
                result.push_back('$');
                ++i;
                continue;
            }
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

        if (!failed_ && peek().identity.kind != TokenKind::End)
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
        return peek().identity.kind == TokenKind::Symbol && peek().content.text == text;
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
            const std::string op = peek().content.text;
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

        if (token.identity.kind == TokenKind::Number) {
            ++position_;
            double value = 0.0;
            parseNumber(token.content.text, value);
            return Value::numberValue(value);
        }

        if (token.identity.kind == TokenKind::String) {
            ++position_;
            return Value::stringValue(token.content.text);
        }

        if (token.identity.kind == TokenKind::Identifier) {
            ++position_;

            if (token.content.text == "true")
                return Value::booleanValue(true);

            if (token.content.text == "false")
                return Value::booleanValue(false);

            return lookup(session_, token.content.text);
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
        if (peek().identity.kind != TokenKind::End)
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
    result.reserve(command.content.words.size());

    for (const Word& word : command.content.words) {
        // Single quotes are literal data: no variable expansion and no
        // backslash unescaping. Double-quoted and unquoted words still expand.
        result.push_back(
            word.content.quote == QuoteKind::Single
                ? word.content.text
                : expandWord(word.content.text, session)
        );
    }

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
    if (!command.content.source.empty())
        return command.content.source;

    std::vector<std::string> parts;
    parts.reserve(command.content.words.size());

    for (const Word& word : command.content.words)
        parts.push_back(Pixel::IO::quoteArgument(word.content.text));

    return joinArguments(parts);
}

// Quote-aware scan for shell operators. An operator inside '...' or "..." is
// argument data: it must not turn an alias translation into a redirection or a
// command separator. Backslash-escaped characters are skipped for the same
// reason.
inline std::size_t shellOperatorStart(const std::string& source) {
    char quote = '\0';

    for (std::size_t i = 0; i < source.size(); ++i) {
        const char c = source[i];

        if (quote != '\0') {
            if (c == '\\' && quote == '"' && i + 1 < source.size()) {
                ++i;
                continue;
            }

            if (c == quote)
                quote = '\0';

            continue;
        }

        if (c == '\'' || c == '"') {
            quote = c;
            continue;
        }

        if (c == '\\' && i + 1 < source.size()) {
            ++i;
            continue;
        }

        if (c == '>' || c == '<' || c == '&' || c == ';' || c == '`')
            return i;

        if (c == '|' && i + 1 < source.size() && source[i + 1] == '|')
            return i;
    }

    return std::string::npos;
}

// Same idea for the "does this need /bin/sh" decision: quoted glob characters
// and redirections are data, while command substitutions in double quotes are
// still real shell syntax.
inline bool shellSourceHasMetacharacters(const std::string& source) {
    char quote = '\0';

    for (std::size_t i = 0; i < source.size(); ++i) {
        const char c = source[i];

        if (quote == '\'') {
            if (c == '\'')
                quote = '\0';
            continue;
        }

        if (quote == '"') {
            if (c == '\\' && i + 1 < source.size()) {
                ++i;
                continue;
            }

            if (c == '"') {
                quote = '\0';
                continue;
            }

            if (c == '`' ||
                (c == '$' && i + 1 < source.size() && source[i + 1] == '('))
                return true;

            continue;
        }

        if (c == '\'' || c == '"') {
            quote = c;
            continue;
        }

        if (c == '\\' && i + 1 < source.size()) {
            ++i;
            continue;
        }

        switch (c) {
            case '>':
            case '<':
            case '&':
            case ';':
            case '`':
            case '*':
            case '?':
            case '[':
            case ']':
            case '(':
            case ')':
                return true;
            default:
                break;
        }
    }

    return false;
}

inline bool needsRealShell(const Command& command) {
    // '|', '&&' and '||' are parsed by Pixel, so they are no longer part of a
    // single command source. Everything else that is real shell syntax is
    // handed to /bin/sh -c; the same characters inside quotes are data.
    return shellSourceHasMetacharacters(command.content.source);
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
    False,
    Control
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
    if (name == "pixel" || name == "control")
        return BuiltinKind::Control;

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

inline std::string translateCommandLine(
    const Command& command,
    const Session& session
) {
    const std::string source = commandSource(command);

    if (command.content.words.empty())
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
        !command.content.words.empty()) {
        const std::size_t wordBase = command.content.words.front().location.start;

        for (std::size_t i = 0; i < command.content.words.size(); ++i) {
            if (command.content.words[i].location.start >= wordBase &&
                command.content.words[i].location.start - wordBase >= operatorPosition) {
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

// A pipeline can be handed to one /bin/sh -c only when each stage has a shell
// equivalent. Pixel-only builtins (help, cls, pixel, ...) keep the sequential
// in-process path below.
inline bool stageCanRunInShell(const Command& command, const Session& session) {
    const std::vector<std::string> args = expandedWords(command, session);

    if (args.empty())
        return false;

    switch (builtinKind(lower(args.front()))) {
        case BuiltinKind::None:
        case BuiltinKind::Echo:
        case BuiltinKind::True:
        case BuiltinKind::False:
            return true;
        default:
            return false;
    }
}

inline std::string pipelineStageLine(
    const Command& command,
    const Session& session
) {
    const std::string source = commandSource(command);
    const std::vector<std::string> args = expandedWords(command, session);

    if (args.empty())
        return source;

    const std::string name = lower(args.front());

    if (!aliasBase(name, args).empty())
        return translateCommandLine(command, session);

    // Globbing, redirections and command substitutions have to be evaluated
    // by the real shell, so those stages keep their original source.
    if (shellSourceHasMetacharacters(source))
        return source;

    std::string program = args.front();

    if (name == "write-output" || name == "write-host")
        program = "echo";

    std::vector<std::string> parts;
    parts.reserve(args.size());
    parts.push_back(Pixel::IO::quoteArgument(program));

    for (std::size_t i = 1; i < args.size(); ++i)
        parts.push_back(Pixel::IO::quoteArgument(args[i]));

    return joinArguments(parts);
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

    for (const auto& entry : session.variables.values) {
        if (entry.first.empty() ||
            entry.first.find('=') != std::string::npos)
            continue;

        replace(entry.first, entry.second.str());
    }

    if (!session.directory.working.empty())
        replace("PWD", session.directory.working);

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

        if (!session.directory.working.empty() &&
            ::chdir(session.directory.working.c_str()) != 0)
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

inline ExecutionResult runControl(
    const std::vector<std::string>& args,
    Session& session
) {
    static const std::string usage =
        "usage: pixel targets | attach <name|pid|path> | detach | status | "
        "info | objects | fields [id] | get <ref> | set <ref> <value> | "
        "call <ref> [args] | logs [count] | raw <request>";

    if (args.empty())
        return {{usage}, true};

    const std::string subcommand = lower(args.front());

    if (subcommand == "help") {
        return {{usage}, true};
    }

    if (subcommand == "targets" || subcommand == "ls") {
        const std::vector<Pixel::Control::Target> targets =
            Pixel::Control::discoverTargets();
        std::vector<std::string> lines;

        for (const Pixel::Control::Target& target : targets) {
            lines.push_back(
                target.identity.name + " " + std::to_string(target.identity.pid) + " " +
                target.identity.path
            );
        }

        if (lines.empty())
            lines.push_back("no running Pixel-Control-Plane targets found");

        return {std::move(lines), true};
    }

    if (subcommand == "attach") {
        const std::string query =
            Pixel::Control::detail::joinWords(args, 1);

        if (query.empty())
            return {{"error: " + usage}, false};

        const std::vector<Pixel::Control::Target> targets =
            Pixel::Control::discoverTargets();

        auto attach = [&](const Pixel::Control::Target& target) {
            session.control.target = target.identity.path;
            session.control.targetName = target.identity.name;
        };

        // Exact pid, path and name wins before a substring search so that a
        // short query cannot attach to an unrelated process.
        for (const Pixel::Control::Target& target : targets) {
            if (target.identity.name == query || target.identity.path == query ||
                std::to_string(target.identity.pid) == query) {
                attach(target);
                return {{
                    "attached " + target.identity.name + " " +
                    std::to_string(target.identity.pid)
                }, true};
            }
        }

        for (const Pixel::Control::Target& target : targets) {
            if (target.identity.name.find(query) == std::string::npos)
                continue;

            attach(target);
            return {{
                "attached " + target.identity.name + " " +
                std::to_string(target.identity.pid)
            }, true};
        }

        return {{"error: no Pixel target matches " + query}, false};
    }

    if (subcommand == "detach") {
        const bool wasAttached = !session.control.target.empty();
        session.control.target.clear();
        session.control.targetName.clear();
        return {{
            wasAttached ? "detached" : "error: no target attached"
        }, wasAttached};
    }

    if (subcommand == "status") {
        if (session.control.target.empty())
            return {{"no target attached"}, true};

        return {{
            session.control.targetName + " " + session.control.target
        }, true};
    }

    // Read-only commands can fall back to this process's registry when no
    // target is attached: the data is already local, so no request is needed.
    const bool localRead = subcommand == "info" || subcommand == "objects" ||
                           subcommand == "fields" || subcommand == "get" ||
                           subcommand == "logs";

    if (session.control.target.empty() && !localRead)
        return {{"error: attach to a Pixel process first"}, false};

    if (session.control.target.empty()) {
        Pixel::Control::Registry& local = Pixel::Control::registry();

        if (subcommand == "info") {
            std::vector<std::string> lines = {
                "PROCESS " + Pixel::Control::encode(local.processName()) + " " +
                std::to_string(static_cast<long long>(::getpid()))
            };
            const std::vector<std::string> objects = local.objectLines();
            lines.push_back(
                "OBJECTS " + std::to_string(objects.size())
            );
            lines.insert(lines.end(), objects.begin(), objects.end());
            return {std::move(lines), true};
        }

        if (subcommand == "objects")
            return {local.objectLines(), true};

        if (subcommand == "fields")
            return {
                local.fieldLines(args.size() > 1 ? args[1] : std::string()),
                true
            };

        if (subcommand == "get") {
            if (args.size() < 2)
                return {{"error: " + usage}, false};

            const Pixel::Control::Registry::ReadResult read =
                local.read(Pixel::Control::decode(args[1]));
            return {
                {read.outcome.ok ? read.outcome.value
                                 : "error: " + read.outcome.value},
                read.outcome.ok
            };
        }

        std::size_t count = 20;

        if (args.size() > 1) {
            try {
                count = static_cast<std::size_t>(std::stoul(args[1]));
            } catch (const std::exception&) {
                count = 20;
            }
        }

        return {local.logLines(count), true};
    }

    std::string request;

    if (subcommand == "info") {
        request = "INFO";
    } else if (subcommand == "objects") {
        request = "OBJECTS";
    } else if (subcommand == "fields") {
        request = "FIELDS";

        if (args.size() > 1)
            request += " " + args[1];
    } else if (subcommand == "get") {
        if (args.size() < 2)
            return {{"error: " + usage}, false};

        request = "GET " + args[1];
    } else if (subcommand == "set") {
        if (args.size() < 3)
            return {{"error: " + usage}, false};

        request = "SET " + args[1] + " " +
            Pixel::Control::encode(
                Pixel::Control::detail::joinWords(args, 2)
            );
    } else if (subcommand == "call") {
        if (args.size() < 2)
            return {{"error: " + usage}, false};

        request = "CALL " + args[1];

        for (std::size_t i = 2; i < args.size(); ++i)
            request += " " + Pixel::Control::encode(args[i]);
    } else if (subcommand == "logs") {
        request = "LOGS";

        if (args.size() > 1)
            request += " " + args[1];
    } else if (subcommand == "raw") {
        request = Pixel::Control::detail::joinWords(args, 1);

        if (request.empty())
            return {{"error: " + usage}, false};
    } else {
        return {{"error: unknown pixel command " + args[0]}, false};
    }

    const Pixel::Control::RequestResult response =
        Pixel::Control::request(session.control.target, request);

    if (response.response.lines.empty())
        return {{response.response.ok ? std::vector<std::string> {"ok"}
                             : std::vector<std::string> {
                                   "error: control request failed"
                               }}, response.response.ok};

    return {response.response.lines, response.response.ok};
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
            return {{session.directory.working}, true};

        case BuiltinKind::Clear:
            session.io.output.clear();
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
            std::vector<std::string> errors;
            bool allValid = true;

            for (const std::string& arg : args) {
                const std::size_t equals = arg.find('=');

                if (equals == std::string::npos || equals == 0) {
                    errors.push_back("error: use set name=value: " + arg);
                    allValid = false;
                    continue;
                }

                const std::string name =
                    variableName(arg.substr(0, equals));
                const std::string value =
                    expandWord(arg.substr(equals + 1), session);

                if (name.empty()) {
                    errors.push_back("error: invalid variable name: " + arg);
                    allValid = false;
                    continue;
                }

                session.variables.values[name] = Value::stringValue(value);
            }

            return {std::move(errors), allValid};
        }

        case BuiltinKind::Exit:
            session.state.done = true;
            return {{}, true};

        case BuiltinKind::True:
            return {{}, true};

        case BuiltinKind::False:
            return {{}, false};

        case BuiltinKind::Control:
            return runControl(args, session);

        case BuiltinKind::Cd: {
            std::string target = args.empty()
                ? (std::getenv("HOME") != nullptr ? std::getenv("HOME") : "/")
                : args.front();

            if (target == "-") {
                if (session.directory.previous.empty())
                    return {{"error: no previous directory"}, false};
                target = session.directory.previous;
            }

            if (!target.empty() && target.front() != '/' &&
                !session.directory.working.empty()) {
                target = session.directory.working + "/" + target;
            }

            struct stat info {};
            if (::stat(target.c_str(), &info) != 0 || !S_ISDIR(info.st_mode))
                return {{"error: no such directory: " + target}, false};

            const std::string resolved = canonicalDirectory(target);

            if (resolved.empty() || resolved == session.directory.working)
                return {{}, true};

            session.directory.previous = session.directory.working;
            session.directory.working = resolved;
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
    if (command.content.words.empty())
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
    if (pipeline.empty())
        return {{"error: empty command"}, false};

    // Multi-stage pipelines must stream: running each stage to completion and
    // buffering its output makes "yes | head -n 1" hang forever. Translate the
    // whole chain into one /bin/sh -c invocation so the kernel wires the stages
    // together with real pipes. Session variables are still exported by
    // runSystem(), so "$name" keeps working in every stage.
    if (pipeline.size() > 1) {
        bool allShell = true;

        for (const Command& command : pipeline) {
            if (!stageCanRunInShell(command, session)) {
                allShell = false;
                break;
            }
        }

        if (allShell) {
            std::string line;

            for (std::size_t i = 0; i < pipeline.size(); ++i) {
                if (i)
                    line += " | ";
                line += pipelineStageLine(pipeline[i], session);
            }

            return runSystem(line, input, session);
        }
    }

    std::vector<std::string> current = input;
    bool success = true;
    bool clearOutput = false;

    for (const Command& command : pipeline) {
        ExecutionResult result = executeCommand(command, current, session);
        clearOutput = clearOutput || result.outcome.clearOutput;

        if (!result.outcome.success) {
            success = false;
            current = std::move(result.outcome.lines);
            break;
        }

        current = std::move(result.outcome.lines);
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

    switch (statement.classification.kind) {
        case Statement::Kind::Command:
            return executePipeline(statement.pipeline.commands, input, session);

        case Statement::Kind::Assignment: {
            if (!statement.assignment.value)
                return result;

            std::string error;
            const Value value = evaluateExpression(
                statement.assignment.value->content.tokens,
                session,
                &error
            );

            if (!error.empty()) {
                result.outcome.lines.push_back("error: " + error);
                result.outcome.success = false;
            } else {
                session.variables.values[variableName(statement.assignment.name)] =
                    value;
            }

            return result;
        }

        case Statement::Kind::If: {
            if (!statement.branch.statement ||
                !statement.branch.statement->condition.expression)
                return result;

            std::string error;
            const Value condition = evaluateExpression(
                statement.branch.statement->condition.expression->content.tokens,
                session,
                &error
            );

            if (!error.empty()) {
                result.outcome.lines.push_back("error: " + error);
                result.outcome.success = false;
                return result;
            }

            const Block& branch = condition.truthy()
                ? statement.branch.statement->branches.thenBlock
                : statement.branch.statement->branches.elseBlock;

            return executeBlock(branch, input, session);
        }

        case Statement::Kind::Chain: {
            if (!statement.chain.left || !statement.chain.right)
                return result;

            ExecutionResult left = executeStatement(
                *statement.chain.left,
                input,
                session
            );

            result.outcome.lines = left.outcome.lines;
            result.outcome.success = left.outcome.success;
            result.outcome.clearOutput = left.outcome.clearOutput;

            if (session.state.done)
                return result;

            const bool runRight =
                statement.classification.chainOperator == ChainOperator::And
                    ? left.outcome.success
                    : !left.outcome.success;

            if (!runRight)
                return result;

            ExecutionResult right = executeStatement(
                *statement.chain.right,
                {},
                session
            );

            if (right.outcome.clearOutput) {
                result.outcome.lines.clear();
                result.outcome.clearOutput = true;
            }

            result.outcome.lines.insert(
                result.outcome.lines.end(),
                right.outcome.lines.begin(),
                right.outcome.lines.end()
            );

            result.outcome.success = right.outcome.success;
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

    for (const auto& statement : block.content.statements) {
        if (!statement)
            continue;

        ExecutionResult statementResult =
            executeStatement(*statement, current, session);

        if (statementResult.outcome.clearOutput) {
            result.outcome.lines.clear();
            result.outcome.clearOutput = true;
        }

        result.outcome.lines.insert(
            result.outcome.lines.end(),
            statementResult.outcome.lines.begin(),
            statementResult.outcome.lines.end()
        );

        if (!statementResult.outcome.success)
            result.outcome.success = false;

        current.clear();
    }

    return result;
}

} // namespace Detail

inline SubmitOutcome Session::submitDetailed(
    const std::string& line,
    bool echo
) {
    if (state.done)
        return {SubmitResult::Done, false};

    if (echo)
        print((state.continuing ? "... " : "> ") + line);

    if (state.continuing)
        io.pending += "\n" + line;
    else
        io.pending = line;

    io.input.clear();

    bool unterminatedQuote = false;
    Detail::Parser parser(
        Detail::tokenize(io.pending, &unterminatedQuote),
        io.pending
    );
    Detail::Block block = parser.parse();

    // Both an open quote and an open block need another line before anything
    // may run.
    if (unterminatedQuote || parser.incomplete()) {
        state.continuing = true;
        return {SubmitResult::NeedMore, false};
    }

    state.continuing = false;
    io.pending.clear();

    if (!parser.error().empty()) {
        error(parser.error());
        return {SubmitResult::Executed, false};
    }

    if (!line.empty()) {
        history.entries.push_back(line);
        history.position = history.entries.size();
    }

    ExecutionResult result =
        Detail::executeBlock(block, std::vector<std::string> {}, *this);

    for (const std::string& outputLine : result.outcome.lines)
        print(outputLine);

    return {
        state.done ? SubmitResult::Done : SubmitResult::Executed,
        result.outcome.clearOutput
    };
}

inline SubmitResult Session::submit(const std::string& line, bool echo) {
    return submitDetailed(line, echo).outcome.result;
}

} // namespace Pixel::Shell
