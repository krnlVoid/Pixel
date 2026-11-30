#pragma once

#include "shell_lexer.hpp"

#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace Pixel::Shell::Detail {

struct Expression {
    struct Content {
        std::vector<Token> tokens;
    } content;
};

using ExpressionPtr = std::unique_ptr<Expression>;

// A command word keeps its source offsets and its quote kind. The offsets let
// the interpreter translate PowerShell cmdlets without destroying redirections
// such as "2>&1"; the quote kind decides whether "$name" is expanded and lets
// callers rebuild a command line from the original source.
struct Word {
    struct Content {
        std::string text;
        bool quoted = false;
        QuoteKind quote = QuoteKind::None;
    } content;

    struct Location {
        std::size_t start = 0;
        std::size_t end = 0;
    } location;
};

inline QuoteKind mergeQuoteKinds(QuoteKind a, QuoteKind b) {
    if (a == QuoteKind::Double || b == QuoteKind::Double)
        return QuoteKind::Double;
    if (a == QuoteKind::Single || b == QuoteKind::Single)
        return QuoteKind::Single;
    return QuoteKind::None;
}

struct Command {
    struct Content {
        std::vector<Word> words;
        std::string source;
    } content;
};

inline std::vector<std::string> wordTexts(const Command& command) {
    std::vector<std::string> result;
    result.reserve(command.content.words.size());

    for (const Word& word : command.content.words)
        result.push_back(word.content.text);

    return result;
}

struct Statement;
using StatementPtr = std::unique_ptr<Statement>;

struct Block {
    struct Content {
        std::vector<StatementPtr> statements;
    } content;
};

struct IfStatement {
    struct Condition {
        ExpressionPtr expression;
    } condition;

    struct Branches {
        Block thenBlock;
        Block elseBlock;
    } branches;
};

enum class ChainOperator {
    And,
    Or
};

struct Statement {
    enum class Kind {
        Empty,
        Command,
        Assignment,
        If,
        Chain
    };

    struct Classification {
        Kind kind = Kind::Empty;
        ChainOperator chainOperator = ChainOperator::And;
    } classification;

    struct Pipeline {
        std::vector<Command> commands;
    } pipeline;

    struct Assignment {
        std::string name;
        ExpressionPtr value;
    } assignment;

    struct Branch {
        std::unique_ptr<IfStatement> statement;
    } branch;

    struct Chain {
        StatementPtr left;
        StatementPtr right;
    } chain;
};

class Parser {
public:
    explicit Parser(std::vector<Token> tokens, std::string source = {})
        : tokens_(std::move(tokens)), source_(std::move(source)) {
    }

    Block parse() {
        return parseStatements(false);
    }

    bool incomplete() const {
        return incomplete_;
    }

    // Set when the input contains a structurally invalid statement (such as an
    // empty pipeline stage). The caller reports it instead of running a partly
    // parsed command line.
    const std::string& error() const {
        return error_;
    }

private:
    std::vector<Token> tokens_;
    std::string source_;
    std::size_t position_ = 0;
    bool incomplete_ = false;
    std::string error_;

    void fail(const std::string& message) {
        if (error_.empty())
            error_ = message;
    }

    const Token& peek(std::size_t offset = 0) const {
        const std::size_t index = std::min(
            position_ + offset,
            tokens_.size() - 1
        );
        return tokens_[index];
    }

    bool atEnd() const {
        return peek().identity.kind == TokenKind::End;
    }

    void advance() {
        if (!atEnd())
            ++position_;
    }

    static bool isSeparator(const Token& token) {
        return token.identity.kind == TokenKind::Newline ||
               (token.identity.kind == TokenKind::Symbol &&
                token.content.text == ";");
    }

    static bool isSymbol(const Token& token, const char* text) {
        return token.identity.kind == TokenKind::Symbol && token.content.text == text;
    }

    static bool isIdentifier(const Token& token, const char* text) {
        return token.identity.kind == TokenKind::Identifier && token.content.text == text;
    }

    static bool touches(const Token& a, const Token& b) {
        return a.location.end == b.location.start && a.identity.line == b.identity.line;
    }

    void skipSeparators() {
        while (isSeparator(peek()))
            advance();
    }

    Block parseStatements(bool insideBraces) {
        Block block;
        skipSeparators();

        while (!atEnd()) {
            if (insideBraces && isSymbol(peek(), "}")) {
                advance();
                return block;
            }

            StatementPtr statement = parseStatement();

            if (statement)
                block.content.statements.push_back(std::move(statement));
            else
                advance(); // never spin on an unrecognised token

            skipSeparators();
        }

        if (insideBraces)
            incomplete_ = true;

        return block;
    }

    Block parseBraceBlock() {
        return parseStatements(true);
    }

    StatementPtr parseStatement() {
        return parseOrChain();
    }

    StatementPtr parsePrimaryStatement() {
        skipSeparators();

        if (atEnd())
            return nullptr;

        if (isIdentifier(peek(), "if"))
            return parseIf();

        if (peek().identity.kind == TokenKind::Identifier &&
            isSymbol(peek(1), "="))
            return parseAssignment();

        return parsePipeline();
    }

    // '||' has lower precedence than '&&', so it is parsed at the outer level.
    StatementPtr parseOrChain() {
        StatementPtr left = parseAndChain();

        while (isSymbol(peek(), "||")) {
            if (!left)
                return nullptr;

            advance(); // '||'
            StatementPtr right = parseAndChain();

            if (!right) {
                incomplete_ = true;
                return left;
            }

            auto chain = std::make_unique<Statement>();
            chain->classification.kind = Statement::Kind::Chain;
            chain->classification.chainOperator = ChainOperator::Or;
            chain->chain.left = std::move(left);
            chain->chain.right = std::move(right);
            left = std::move(chain);
        }

        return left;
    }

    StatementPtr parseAndChain() {
        StatementPtr left = parsePrimaryStatement();

        while (isSymbol(peek(), "&&")) {
            if (!left)
                return nullptr;

            advance(); // '&&'
            StatementPtr right = parsePrimaryStatement();

            if (!right) {
                incomplete_ = true;
                return left;
            }

            auto chain = std::make_unique<Statement>();
            chain->classification.kind = Statement::Kind::Chain;
            chain->classification.chainOperator = ChainOperator::And;
            chain->chain.left = std::move(left);
            chain->chain.right = std::move(right);
            left = std::move(chain);
        }

        return left;
    }

    StatementPtr parseAssignment() {
        auto statement = std::make_unique<Statement>();
        statement->classification.kind = Statement::Kind::Assignment;
        statement->assignment.name = peek().content.text;

        advance(); // name
        advance(); // '='

        auto expression = std::make_unique<Expression>();
        int depth = 0;

        while (!atEnd() && !isSeparator(peek()) &&
               !isSymbol(peek(), "}") && !isSymbol(peek(), "|")) {
            if (isSymbol(peek(), "(")) {
                ++depth;
            } else if (isSymbol(peek(), ")")) {
                if (depth == 0)
                    break;
                --depth;
            } else if (
                depth == 0 &&
                (isSymbol(peek(), "&&") || isSymbol(peek(), "||"))
            ) {
                // Unparenthesised chain operators separate statements. Inside
                // parentheses they remain boolean expression operators.
                break;
            }

            expression->content.tokens.push_back(peek());
            advance();
        }

        statement->assignment.value = std::move(expression);
        return statement;
    }

    ExpressionPtr parseCondition() {
        if (!isSymbol(peek(), "(")) {
            incomplete_ = true;
            return nullptr;
        }

        advance(); // '('

        auto expression = std::make_unique<Expression>();
        int depth = 0;

        while (!atEnd()) {
            if (isSymbol(peek(), ")")) {
                if (depth == 0) {
                    advance();
                    return expression;
                }

                --depth;
            }

            if (isSymbol(peek(), "("))
                ++depth;

            expression->content.tokens.push_back(peek());
            advance();
        }

        incomplete_ = true;
        return expression;
    }

    StatementPtr parseIf() {
        advance(); // "if"

        auto condition = parseCondition();
        if (!condition)
            return nullptr;

        skipSeparators();

        if (!isSymbol(peek(), "{")) {
            incomplete_ = true;
            return nullptr;
        }

        advance(); // '{'
        Block thenBlock = parseBraceBlock();

        Block elseBlock;
        skipSeparators();

        if (isIdentifier(peek(), "else")) {
            advance();
            skipSeparators();

            if (isIdentifier(peek(), "if")) {
                StatementPtr nested = parseIf();
                if (nested)
                    elseBlock.content.statements.push_back(std::move(nested));
            } else if (isSymbol(peek(), "{")) {
                advance();
                elseBlock = parseBraceBlock();
            } else {
                incomplete_ = true;
            }
        }

        auto statement = std::make_unique<Statement>();
        statement->classification.kind = Statement::Kind::If;
        statement->branch.statement = std::make_unique<IfStatement>();
        statement->branch.statement->condition.expression = std::move(condition);
        statement->branch.statement->branches.thenBlock = std::move(thenBlock);
        statement->branch.statement->branches.elseBlock = std::move(elseBlock);
        return statement;
    }

    void pushWord(
        Command& command,
        std::string text,
        QuoteKind quote,
        std::size_t start,
        std::size_t end
    ) {
        command.content.words.push_back(Word {
            {std::move(text), quote != QuoteKind::None, quote},
            {start, end}
        });
    }

    Command parseCommand() {
        Command command;
        std::size_t commandStart = std::string::npos;
        std::size_t commandEnd = 0;

        const auto endsCommand = [&](const Token& token) {
            return isSeparator(token) || isSymbol(token, "|") ||
                   isSymbol(token, "&&") || isSymbol(token, "||") ||
                   isSymbol(token, "}");
        };

        while (!atEnd() && !endsCommand(peek())) {
            Token current = peek();
            const std::size_t start = current.location.start;
            std::size_t end = current.location.end;
            QuoteKind quote = current.content.quote;
            std::string text = current.content.text;

            advance();

            // Tokens that touch in the source form one shell word. This keeps
            // paths such as /tmp/file, options such as -la/--all, assignments
            // such as name=value and redirections such as 2>&1 intact, while
            // "a - b" stays three separate words because of the spaces.
            while (!atEnd() && !endsCommand(peek()) &&
                   peek().location.start == end) {
                current = peek();
                text += current.content.text;
                end = current.location.end;
                quote = mergeQuoteKinds(quote, current.content.quote);
                advance();
            }

            pushWord(command, text, quote, start, end);

            if (commandStart == std::string::npos)
                commandStart = start;

            commandEnd = end;
        }

        if (!source_.empty() && commandStart != std::string::npos &&
            commandEnd >= commandStart)
            command.content.source =
                source_.substr(commandStart, commandEnd - commandStart);

        return command;
    }

    StatementPtr parsePipeline() {
        auto statement = std::make_unique<Statement>();
        statement->classification.kind = Statement::Kind::Command;
        statement->pipeline.commands.push_back(parseCommand());

        while (isSymbol(peek(), "|")) {
            advance();
            statement->pipeline.commands.push_back(parseCommand());
        }

        // A pipe needs a command on both sides: "echo hi |" and "| echo hi"
        // must not execute a half-built pipeline.
        for (const Command& command : statement->pipeline.commands) {
            if (command.content.words.empty()) {
                fail("empty pipeline stage");
                return nullptr;
            }
        }

        return statement;
    }
};

} // namespace Pixel::Shell::Detail
