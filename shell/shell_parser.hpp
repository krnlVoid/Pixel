#pragma once

#include "shell_lexer.hpp"

#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace Pixel::Shell::Detail {

struct Expression {
    std::vector<Token> tokens;
};

using ExpressionPtr = std::unique_ptr<Expression>;

// A command word keeps its source offsets and whether it came from a quoted
// token. The offsets let the interpreter translate PowerShell cmdlets without
// destroying redirections such as "2>&1"; the quoted flag is needed by callers
// that rebuild a command line instead of using the original source.
struct Word {
    std::string text;
    bool quoted = false;
    std::size_t start = 0;
    std::size_t end = 0;
};

struct Command {
    std::vector<Word> words;
    std::string source;
};

inline std::vector<std::string> wordTexts(const Command& command) {
    std::vector<std::string> result;
    result.reserve(command.words.size());

    for (const Word& word : command.words)
        result.push_back(word.text);

    return result;
}

struct Statement;
using StatementPtr = std::unique_ptr<Statement>;

struct Block {
    std::vector<StatementPtr> statements;
};

struct IfStatement {
    ExpressionPtr condition;
    Block thenBlock;
    Block elseBlock;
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
    } kind = Kind::Empty;

    std::vector<Command> pipeline;
    std::string assignmentName;
    ExpressionPtr assignmentValue;
    std::unique_ptr<IfStatement> ifStatement;

    ChainOperator chainOperator = ChainOperator::And;
    StatementPtr chainLeft;
    StatementPtr chainRight;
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

private:
    std::vector<Token> tokens_;
    std::string source_;
    std::size_t position_ = 0;
    bool incomplete_ = false;

    const Token& peek(std::size_t offset = 0) const {
        const std::size_t index = std::min(
            position_ + offset,
            tokens_.size() - 1
        );
        return tokens_[index];
    }

    bool atEnd() const {
        return peek().kind == TokenKind::End;
    }

    void advance() {
        if (!atEnd())
            ++position_;
    }

    static bool isSeparator(const Token& token) {
        return token.kind == TokenKind::Newline ||
               (token.kind == TokenKind::Symbol &&
                token.text == ";");
    }

    static bool isSymbol(const Token& token, const char* text) {
        return token.kind == TokenKind::Symbol && token.text == text;
    }

    static bool isIdentifier(const Token& token, const char* text) {
        return token.kind == TokenKind::Identifier && token.text == text;
    }

    static bool touches(const Token& a, const Token& b) {
        return a.end == b.start && a.line == b.line;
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
                block.statements.push_back(std::move(statement));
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

        if (peek().kind == TokenKind::Identifier &&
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
            chain->kind = Statement::Kind::Chain;
            chain->chainOperator = ChainOperator::Or;
            chain->chainLeft = std::move(left);
            chain->chainRight = std::move(right);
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
            chain->kind = Statement::Kind::Chain;
            chain->chainOperator = ChainOperator::And;
            chain->chainLeft = std::move(left);
            chain->chainRight = std::move(right);
            left = std::move(chain);
        }

        return left;
    }

    StatementPtr parseAssignment() {
        auto statement = std::make_unique<Statement>();
        statement->kind = Statement::Kind::Assignment;
        statement->assignmentName = peek().text;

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

            expression->tokens.push_back(peek());
            advance();
        }

        statement->assignmentValue = std::move(expression);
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

            expression->tokens.push_back(peek());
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
                    elseBlock.statements.push_back(std::move(nested));
            } else if (isSymbol(peek(), "{")) {
                advance();
                elseBlock = parseBraceBlock();
            } else {
                incomplete_ = true;
            }
        }

        auto statement = std::make_unique<Statement>();
        statement->kind = Statement::Kind::If;
        statement->ifStatement = std::make_unique<IfStatement>();
        statement->ifStatement->condition = std::move(condition);
        statement->ifStatement->thenBlock = std::move(thenBlock);
        statement->ifStatement->elseBlock = std::move(elseBlock);
        return statement;
    }

    void pushWord(
        Command& command,
        std::string text,
        bool quoted,
        std::size_t start,
        std::size_t end
    ) {
        command.words.push_back(Word {
            std::move(text),
            quoted,
            start,
            end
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
            const std::size_t start = current.start;
            std::size_t end = current.end;
            bool quoted = current.kind == TokenKind::String;
            std::string text = current.text;

            advance();

            // Tokens that touch in the source form one shell word. This keeps
            // paths such as /tmp/file, options such as -la/--all, assignments
            // such as name=value and redirections such as 2>&1 intact, while
            // "a - b" stays three separate words because of the spaces.
            while (!atEnd() && !endsCommand(peek()) &&
                   peek().start == end) {
                current = peek();
                text += current.text;
                end = current.end;
                quoted = quoted || current.kind == TokenKind::String;
                advance();
            }

            pushWord(command, text, quoted, start, end);

            if (commandStart == std::string::npos)
                commandStart = start;

            commandEnd = end;
        }

        if (!source_.empty() && commandStart != std::string::npos &&
            commandEnd >= commandStart)
            command.source =
                source_.substr(commandStart, commandEnd - commandStart);

        return command;
    }

    StatementPtr parsePipeline() {
        auto statement = std::make_unique<Statement>();
        statement->kind = Statement::Kind::Command;
        statement->pipeline.push_back(parseCommand());

        while (isSymbol(peek(), "|")) {
            advance();
            statement->pipeline.push_back(parseCommand());
        }

        if (statement->pipeline.front().words.empty())
            return nullptr;

        return statement;
    }
};

} // namespace Pixel::Shell::Detail
