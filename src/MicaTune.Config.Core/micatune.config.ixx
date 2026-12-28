// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

module;

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

export module micatune.config;

export namespace micatune::config
{
    enum class DiagnosticSeverity : std::uint8_t
    {
        Error
    };

    enum class DiagnosticCode : std::uint16_t
    {
        None = 0,
        Utf8Bom,
        InvalidUtf8,
        InvalidControlCharacter,
        LoneCarriageReturn,
        UnterminatedQuotedArgument,
        UnexpectedQuoteInBareArgument,
        UnexpectedCharacterAfterQuote,
        InvalidCommandIdentifier,
        MissingVersionHeader,
        InvalidVersionHeader,
        ReservedVersionCommand,
        ExpectedCommand,
        MissingCommandArguments,
        InvalidCommandName,
        InvalidBareArgument,
        InvalidQuotedArgument
    };

    struct SourceSpan
    {
        std::uint64_t offset = 0;
        std::uint64_t length = 0;
        std::uint32_t line = 0;
        std::uint32_t column = 0;
    };

    struct Diagnostic
    {
        DiagnosticCode code = DiagnosticCode::None;
        DiagnosticSeverity severity = DiagnosticSeverity::Error;
        SourceSpan span;
        std::string message;
    };

    enum class TokenKind : std::uint8_t
    {
        Command,
        BareArgument,
        QuotedArgument,
        Comment,
        LineBreak,
        Invalid,
        EndOfFile
    };

    struct Token
    {
        TokenKind kind = TokenKind::Invalid;
        SourceSpan span;
    };

    struct LexResult
    {
        std::vector<Token> tokens;
        std::vector<Diagnostic> diagnostics;

        [[nodiscard]] bool Ok() const noexcept
        {
            return diagnostics.empty();
        }
    };

    struct CommandArgument
    {
        std::string value;
        SourceSpan span;
        bool quoted = false;
    };

    struct Command
    {
        std::string name;
        SourceSpan span;
        std::vector<CommandArgument> arguments;
    };

    struct ConfigDocument
    {
        std::uint32_t version = 0;
        std::vector<Command> commands;
    };

    struct ParseResult
    {
        ConfigDocument document;
        std::vector<Diagnostic> diagnostics;

        [[nodiscard]] bool Ok() const noexcept
        {
            return diagnostics.empty();
        }
    };

    struct SerializeResult
    {
        std::string text;
        std::vector<Diagnostic> diagnostics;

        [[nodiscard]] bool Ok() const noexcept
        {
            return diagnostics.empty();
        }
    };

    [[nodiscard]] LexResult Lex(std::string_view input);

    [[nodiscard]] ParseResult Parse(std::string_view input);

    [[nodiscard]] SerializeResult Serialize(const ConfigDocument& document);

    [[nodiscard]] std::string_view GetLexeme(
        std::string_view input,
        const Token& token) noexcept;
}

namespace micatune::config::detail
{
    struct Utf8Scalar
    {
        bool valid = false;
        std::uint32_t codePoint = 0;
        std::size_t length = 1;
    };

    [[nodiscard]] Utf8Scalar DecodeUtf8(
        std::string_view input,
        std::size_t offset) noexcept
    {
        if (offset >= input.size())
        {
            return {};
        }

        const auto byte0 =
            static_cast<unsigned char>(input[offset]);
        if (byte0 <= 0x7F)
        {
            return { true, byte0, 1 };
        }

        if (byte0 >= 0xC2 && byte0 <= 0xDF)
        {
            if (offset + 1 >= input.size())
            {
                return {};
            }

            const auto byte1 =
                static_cast<unsigned char>(input[offset + 1]);
            if ((byte1 & 0xC0) != 0x80)
            {
                return {};
            }

            return {
                true,
                (static_cast<std::uint32_t>(byte0 & 0x1F) << 6)
                    | static_cast<std::uint32_t>(byte1 & 0x3F),
                2
            };
        }

        if (byte0 >= 0xE0 && byte0 <= 0xEF)
        {
            if (offset + 2 >= input.size())
            {
                return {};
            }

            const auto byte1 =
                static_cast<unsigned char>(input[offset + 1]);
            const auto byte2 =
                static_cast<unsigned char>(input[offset + 2]);
            if ((byte2 & 0xC0) != 0x80)
            {
                return {};
            }

            bool validSecond = false;
            if (byte0 == 0xE0)
            {
                validSecond = byte1 >= 0xA0 && byte1 <= 0xBF;
            }
            else if (byte0 == 0xED)
            {
                validSecond = byte1 >= 0x80 && byte1 <= 0x9F;
            }
            else
            {
                validSecond = byte1 >= 0x80 && byte1 <= 0xBF;
            }

            if (!validSecond)
            {
                return {};
            }

            return {
                true,
                (static_cast<std::uint32_t>(byte0 & 0x0F) << 12)
                    | (static_cast<std::uint32_t>(byte1 & 0x3F) << 6)
                    | static_cast<std::uint32_t>(byte2 & 0x3F),
                3
            };
        }

        if (byte0 >= 0xF0 && byte0 <= 0xF4)
        {
            if (offset + 3 >= input.size())
            {
                return {};
            }

            const auto byte1 =
                static_cast<unsigned char>(input[offset + 1]);
            const auto byte2 =
                static_cast<unsigned char>(input[offset + 2]);
            const auto byte3 =
                static_cast<unsigned char>(input[offset + 3]);
            if ((byte2 & 0xC0) != 0x80 || (byte3 & 0xC0) != 0x80)
            {
                return {};
            }

            bool validSecond = false;
            if (byte0 == 0xF0)
            {
                validSecond = byte1 >= 0x90 && byte1 <= 0xBF;
            }
            else if (byte0 == 0xF4)
            {
                validSecond = byte1 >= 0x80 && byte1 <= 0x8F;
            }
            else
            {
                validSecond = byte1 >= 0x80 && byte1 <= 0xBF;
            }

            if (!validSecond)
            {
                return {};
            }

            return {
                true,
                (static_cast<std::uint32_t>(byte0 & 0x07) << 18)
                    | (static_cast<std::uint32_t>(byte1 & 0x3F) << 12)
                    | (static_cast<std::uint32_t>(byte2 & 0x3F) << 6)
                    | static_cast<std::uint32_t>(byte3 & 0x3F),
                4
            };
        }

        return {};
    }

    [[nodiscard]] bool IsDisallowedControl(
        std::uint32_t codePoint) noexcept
    {
        if (codePoint == 0x09)
        {
            return false;
        }

        return (codePoint <= 0x1F)
            || (codePoint >= 0x7F && codePoint <= 0x9F);
    }

    [[nodiscard]] constexpr bool IsAsciiLetter(char value) noexcept
    {
        return (value >= 'A' && value <= 'Z')
            || (value >= 'a' && value <= 'z');
    }

    [[nodiscard]] constexpr bool IsAsciiDigit(char value) noexcept
    {
        return value >= '0' && value <= '9';
    }

    [[nodiscard]] constexpr bool IsCommandNameCharacter(char value) noexcept
    {
        return IsAsciiLetter(value)
            || IsAsciiDigit(value)
            || value == '_';
    }

    [[nodiscard]] constexpr char AsciiLower(char value) noexcept
    {
        return value >= 'A' && value <= 'Z'
            ? static_cast<char>(value - 'A' + 'a')
            : value;
    }

    [[nodiscard]] bool IsCommandName(std::string_view value) noexcept
    {
        if (value.empty() || !IsAsciiLetter(value.front()))
        {
            return false;
        }

        return std::ranges::all_of(
            value,
            [](char character) { return IsCommandNameCharacter(character); });
    }

    [[nodiscard]] std::string AsciiLower(std::string_view value)
    {
        std::string result(value);
        std::ranges::transform(
            result,
            result.begin(),
            [](char character) { return AsciiLower(character); });
        return result;
    }

    [[nodiscard]] bool EqualsAsciiIgnoreCase(
        std::string_view left,
        std::string_view right) noexcept
    {
        if (left.size() != right.size())
        {
            return false;
        }

        for (std::size_t index = 0; index < left.size(); ++index)
        {
            if (AsciiLower(left[index]) != AsciiLower(right[index]))
            {
                return false;
            }
        }

        return true;
    }

    [[nodiscard]] bool IsHorizontalWhitespace(char value) noexcept
    {
        return value == ' ' || value == '\t';
    }

    [[nodiscard]] bool IsLineBreak(char value) noexcept
    {
        return value == '\r' || value == '\n';
    }

    [[nodiscard]] bool StartsComment(
        std::string_view input,
        std::size_t offset) noexcept
    {
        return offset + 1 < input.size()
            && input[offset] == '/'
            && input[offset + 1] == '/';
    }

    [[nodiscard]] SourceSpan MakeSpan(
        std::size_t offset,
        std::size_t length,
        std::uint32_t line,
        std::uint32_t column) noexcept
    {
        return {
            static_cast<std::uint64_t>(offset),
            static_cast<std::uint64_t>(length),
            line,
            column
        };
    }

    [[nodiscard]] SourceSpan SpanTo(
        std::size_t startOffset,
        std::size_t endOffset,
        std::uint32_t line,
        std::uint32_t column) noexcept
    {
        return MakeSpan(
            startOffset,
            endOffset - startOffset,
            line,
            column);
    }

    [[nodiscard]] Diagnostic MakeDiagnostic(
        DiagnosticCode code,
        SourceSpan span,
        std::string message)
    {
        return {
            code,
            DiagnosticSeverity::Error,
            span,
            std::move(message)
        };
    }

    [[nodiscard]] bool TryParseVersion(
        std::string_view value,
        std::uint32_t& version) noexcept
    {
        if (value.empty()
            || (value.size() > 1 && value.front() == '0')
            || !std::ranges::all_of(
                value,
                [](char character) { return IsAsciiDigit(character); }))
        {
            return false;
        }

        std::uint32_t parsed = 0;
        const auto result = std::from_chars(
            value.data(),
            value.data() + value.size(),
            parsed);
        if (result.ec != std::errc{}
            || result.ptr != value.data() + value.size())
        {
            return false;
        }

        version = parsed;
        return true;
    }

    [[nodiscard]] bool ContainsDoubleSlash(
        std::string_view value) noexcept
    {
        return value.find("//") != std::string_view::npos;
    }

    [[nodiscard]] bool IsValidBareValue(std::string_view value) noexcept
    {
        if (value.empty() || ContainsDoubleSlash(value))
        {
            return false;
        }

        for (std::size_t offset = 0; offset < value.size();)
        {
            const auto decoded = DecodeUtf8(value, offset);
            if (!decoded.valid || IsDisallowedControl(decoded.codePoint))
            {
                return false;
            }

            if (decoded.length == 1)
            {
                const auto character = value[offset];
                if (IsHorizontalWhitespace(character)
                    || IsLineBreak(character)
                    || character == '"')
                {
                    return false;
                }
            }

            offset += decoded.length;
        }

        return true;
    }

    [[nodiscard]] bool IsValidQuotedValue(std::string_view value) noexcept
    {
        for (std::size_t offset = 0; offset < value.size();)
        {
            const auto decoded = DecodeUtf8(value, offset);
            if (!decoded.valid || IsDisallowedControl(decoded.codePoint))
            {
                return false;
            }

            if (decoded.length == 1)
            {
                const auto character = value[offset];
                if (IsLineBreak(character) || character == '"')
                {
                    return false;
                }
            }

            offset += decoded.length;
        }

        return true;
    }
}

namespace micatune::config
{
    using namespace detail;

    std::string_view GetLexeme(
        std::string_view input,
        const Token& token) noexcept
    {
        if (token.span.offset > input.size())
        {
            return {};
        }

        const auto offset = static_cast<std::size_t>(token.span.offset);
        const auto remaining = input.size() - offset;
        const auto length = static_cast<std::size_t>(
            std::min<std::uint64_t>(token.span.length, remaining));
        return input.substr(offset, length);
    }

    LexResult Lex(std::string_view input)
    {
        LexResult result;
        result.tokens.reserve(input.size() / 8 + 4);

        std::size_t offset = 0;
        std::uint32_t line = 1;
        std::uint32_t column = 1;
        bool atLineStart = true;

        if (input.size() >= 3
            && static_cast<unsigned char>(input[0]) == 0xEF
            && static_cast<unsigned char>(input[1]) == 0xBB
            && static_cast<unsigned char>(input[2]) == 0xBF)
        {
            result.diagnostics.push_back(MakeDiagnostic(
                DiagnosticCode::Utf8Bom,
                MakeSpan(0, 3, 1, 1),
                "UTF-8 BOM is not allowed."));
            offset = 3;
        }

        const auto addScalarError =
            [&result](
                DiagnosticCode code,
                std::size_t errorOffset,
                std::uint32_t errorLine,
                std::uint32_t errorColumn,
                std::string message)
            {
                result.diagnostics.push_back(MakeDiagnostic(
                    code,
                    MakeSpan(errorOffset, 1, errorLine, errorColumn),
                    std::move(message)));
            };

        while (offset < input.size())
        {
            if (StartsComment(input, offset))
            {
                const auto startOffset = offset;
                const auto startLine = line;
                const auto startColumn = column;
                offset += 2;
                column += 2;

                while (offset < input.size()
                    && !IsLineBreak(input[offset]))
                {
                    const auto decoded = DecodeUtf8(input, offset);
                    if (!decoded.valid)
                    {
                        addScalarError(
                            DiagnosticCode::InvalidUtf8,
                            offset,
                            line,
                            column,
                            "Invalid UTF-8 sequence in comment.");
                        ++offset;
                        ++column;
                    }
                    else
                    {
                        if (IsDisallowedControl(decoded.codePoint))
                        {
                            addScalarError(
                                DiagnosticCode::InvalidControlCharacter,
                                offset,
                                line,
                                column,
                                "Invalid control character in comment.");
                        }

                        offset += decoded.length;
                        ++column;
                    }
                }

                result.tokens.push_back({
                    TokenKind::Comment,
                    SpanTo(startOffset, offset, startLine, startColumn)
                });
                continue;
            }

            const auto character = input[offset];
            if (IsHorizontalWhitespace(character))
            {
                ++offset;
                ++column;
                continue;
            }

            if (character == '\r' || character == '\n')
            {
                const auto startOffset = offset;
                const auto startLine = line;
                const auto startColumn = column;
                std::size_t length = 1;

                if (character == '\r')
                {
                    if (offset + 1 < input.size() && input[offset + 1] == '\n')
                    {
                        length = 2;
                    }
                    else
                    {
                        addScalarError(
                            DiagnosticCode::LoneCarriageReturn,
                            offset,
                            line,
                            column,
                            "A carriage return must be followed by a line feed.");
                    }
                }

                offset += length;
                ++line;
                column = 1;
                atLineStart = true;
                result.tokens.push_back({
                    TokenKind::LineBreak,
                    MakeSpan(startOffset, length, startLine, startColumn)
                });
                continue;
            }

            if (character == '"')
            {
                const auto startOffset = offset;
                const auto startLine = line;
                const auto startColumn = column;
                ++offset;
                ++column;
                bool closed = false;
                bool tokenValid = true;

                while (offset < input.size())
                {
                    if (input[offset] == '"')
                    {
                        ++offset;
                        ++column;
                        closed = true;
                        break;
                    }

                    if (IsLineBreak(input[offset]))
                    {
                        break;
                    }

                    const auto decoded = DecodeUtf8(input, offset);
                    if (!decoded.valid)
                    {
                        tokenValid = false;
                        addScalarError(
                            DiagnosticCode::InvalidUtf8,
                            offset,
                            line,
                            column,
                            "Invalid UTF-8 sequence in quoted argument.");
                        ++offset;
                        ++column;
                        continue;
                    }

                    if (IsDisallowedControl(decoded.codePoint))
                    {
                        tokenValid = false;
                        addScalarError(
                            DiagnosticCode::InvalidControlCharacter,
                            offset,
                            line,
                            column,
                            "Invalid control character in quoted argument.");
                    }

                    offset += decoded.length;
                    ++column;
                }

                if (!closed)
                {
                    result.diagnostics.push_back(MakeDiagnostic(
                        DiagnosticCode::UnterminatedQuotedArgument,
                        SpanTo(startOffset, offset, startLine, startColumn),
                        "Quoted argument is not terminated."));
                    result.tokens.push_back({
                        TokenKind::Invalid,
                        SpanTo(startOffset, offset, startLine, startColumn)
                    });
                    atLineStart = false;
                    continue;
                }

                if (offset < input.size()
                    && !IsHorizontalWhitespace(input[offset])
                    && !IsLineBreak(input[offset])
                    && !StartsComment(input, offset))
                {
                    result.diagnostics.push_back(MakeDiagnostic(
                        DiagnosticCode::UnexpectedCharacterAfterQuote,
                        MakeSpan(offset, 1, line, column),
                        "Quoted argument must be followed by whitespace, a comment, or a line break."));
                }

                result.tokens.push_back({
                    tokenValid
                        ? TokenKind::QuotedArgument
                        : TokenKind::Invalid,
                    SpanTo(startOffset, offset, startLine, startColumn)
                });
                atLineStart = false;
                continue;
            }

            const auto startOffset = offset;
            const auto startLine = line;
            const auto startColumn = column;
            bool tokenValid = true;
            bool quoteReported = false;

            while (offset < input.size()
                && !IsHorizontalWhitespace(input[offset])
                && !IsLineBreak(input[offset])
                && !StartsComment(input, offset))
            {
                const auto decoded = DecodeUtf8(input, offset);
                if (!decoded.valid)
                {
                    tokenValid = false;
                    addScalarError(
                        DiagnosticCode::InvalidUtf8,
                        offset,
                        line,
                        column,
                        "Invalid UTF-8 sequence.");
                    ++offset;
                    ++column;
                    continue;
                }

                if (IsDisallowedControl(decoded.codePoint))
                {
                    tokenValid = false;
                    addScalarError(
                        DiagnosticCode::InvalidControlCharacter,
                        offset,
                        line,
                        column,
                        "Invalid control character.");
                }

                if (decoded.length == 1
                    && input[offset] == '"'
                    && !quoteReported)
                {
                    tokenValid = false;
                    quoteReported = true;
                    addScalarError(
                        DiagnosticCode::UnexpectedQuoteInBareArgument,
                        offset,
                        line,
                        column,
                        "A double quote inside a bare argument must start a quoted argument at token boundary.");
                }

                offset += decoded.length;
                ++column;
            }

            const auto tokenText = input.substr(
                startOffset,
                offset - startOffset);
            const auto span = SpanTo(
                startOffset,
                offset,
                startLine,
                startColumn);

            if (atLineStart)
            {
                if (tokenValid && IsCommandName(tokenText))
                {
                    result.tokens.push_back({ TokenKind::Command, span });
                }
                else
                {
                    if (tokenValid)
                    {
                        result.diagnostics.push_back(MakeDiagnostic(
                            DiagnosticCode::InvalidCommandIdentifier,
                            span,
                            "Command names must match [A-Za-z][A-Za-z0-9_]*."));
                    }

                    result.tokens.push_back({ TokenKind::Invalid, span });
                }

                atLineStart = false;
            }
            else
            {
                result.tokens.push_back({
                    tokenValid
                        ? TokenKind::BareArgument
                        : TokenKind::Invalid,
                    span
                });
            }
        }

        result.tokens.push_back({
            TokenKind::EndOfFile,
            MakeSpan(offset, 0, line, column)
        });
        return result;
    }

    ParseResult Parse(std::string_view input)
    {
        auto lexResult = Lex(input);
        ParseResult result;
        result.diagnostics = std::move(lexResult.diagnostics);

        bool headerHandled = false;
        bool lineHasInvalidToken = false;
        std::vector<const Token*> lineTokens;

        const auto processLine =
            [&]
            {
                if (lineTokens.empty())
                {
                    lineHasInvalidToken = false;
                    return;
                }

                if (lineHasInvalidToken)
                {
                    lineTokens.clear();
                    lineHasInvalidToken = false;
                    return;
                }

                if (!headerHandled)
                {
                    headerHandled = true;
                    const auto& first = *lineTokens.front();
                    const auto firstText = GetLexeme(input, first);
                    if (first.kind != TokenKind::Command
                        || !EqualsAsciiIgnoreCase(firstText, "version"))
                    {
                        result.diagnostics.push_back(MakeDiagnostic(
                            DiagnosticCode::MissingVersionHeader,
                            first.span,
                            "The first statement must be version <n>."));
                        lineTokens.clear();
                        return;
                    }

                    if (lineTokens.size() != 2
                        || lineTokens[1]->kind != TokenKind::BareArgument)
                    {
                        result.diagnostics.push_back(MakeDiagnostic(
                            DiagnosticCode::InvalidVersionHeader,
                            first.span,
                            "The version header requires exactly one unsigned decimal argument."));
                        lineTokens.clear();
                        return;
                    }

                    const auto versionText = GetLexeme(input, *lineTokens[1]);
                    if (!TryParseVersion(versionText, result.document.version))
                    {
                        result.diagnostics.push_back(MakeDiagnostic(
                            DiagnosticCode::InvalidVersionHeader,
                            lineTokens[1]->span,
                            "The version number is not a valid unsigned 32-bit integer."));
                    }

                    lineTokens.clear();
                    return;
                }

                const auto& commandToken = *lineTokens.front();
                if (commandToken.kind != TokenKind::Command)
                {
                    result.diagnostics.push_back(MakeDiagnostic(
                        DiagnosticCode::ExpectedCommand,
                        commandToken.span,
                        "Each non-empty line must begin with a command name."));
                    lineTokens.clear();
                    return;
                }

                const auto commandText = GetLexeme(input, commandToken);
                if (EqualsAsciiIgnoreCase(commandText, "version"))
                {
                    result.diagnostics.push_back(MakeDiagnostic(
                        DiagnosticCode::ReservedVersionCommand,
                        commandToken.span,
                        "The version command is reserved for the file header."));
                    lineTokens.clear();
                    return;
                }

                if (lineTokens.size() == 1)
                {
                    result.diagnostics.push_back(MakeDiagnostic(
                        DiagnosticCode::MissingCommandArguments,
                        commandToken.span,
                        "A command requires at least one argument."));
                    lineTokens.clear();
                    return;
                }

                Command command;
                command.name = std::string(commandText);
                command.span = commandToken.span;
                command.arguments.reserve(lineTokens.size() - 1);

                for (std::size_t index = 1; index < lineTokens.size(); ++index)
                {
                    const auto& argumentToken = *lineTokens[index];
                    const auto lexeme = GetLexeme(input, argumentToken);
                    CommandArgument argument;
                    argument.span = argumentToken.span;
                    argument.quoted =
                        argumentToken.kind == TokenKind::QuotedArgument;

                    if (argument.quoted)
                    {
                        argument.value = std::string(
                            lexeme.substr(1, lexeme.size() - 2));
                    }
                    else
                    {
                        argument.value = std::string(lexeme);
                    }

                    command.arguments.push_back(std::move(argument));
                }

                result.document.commands.push_back(std::move(command));
                lineTokens.clear();
            };

        for (const auto& token : lexResult.tokens)
        {
            if (token.kind == TokenKind::LineBreak)
            {
                processLine();
                continue;
            }

            if (token.kind == TokenKind::EndOfFile)
            {
                processLine();
                break;
            }

            if (token.kind == TokenKind::Comment)
            {
                continue;
            }

            if (token.kind == TokenKind::Invalid)
            {
                lineHasInvalidToken = true;
            }

            lineTokens.push_back(&token);
        }

        if (!headerHandled)
        {
            const auto eofSpan = lexResult.tokens.empty()
                ? SourceSpan{}
                : lexResult.tokens.back().span;
            result.diagnostics.push_back(MakeDiagnostic(
                DiagnosticCode::MissingVersionHeader,
                eofSpan,
                "The file must begin with a version header."));
        }

        return result;
    }

    SerializeResult Serialize(const ConfigDocument& document)
    {
        SerializeResult result;
        std::size_t estimatedSize = 24;
        for (const auto& command : document.commands)
        {
            estimatedSize += command.name.size() + 4;
            for (const auto& argument : command.arguments)
            {
                estimatedSize += argument.value.size() + 4;
            }
        }
        result.text.reserve(estimatedSize);

        char versionBuffer[16] = {};
        const auto versionResult = std::to_chars(
            versionBuffer,
            versionBuffer + sizeof(versionBuffer),
            document.version);
        if (versionResult.ec != std::errc{})
        {
            result.diagnostics.push_back(MakeDiagnostic(
                DiagnosticCode::InvalidVersionHeader,
                SourceSpan{},
                "Unable to format the document version."));
            return result;
        }

        result.text.append("version ");
        result.text.append(versionBuffer, versionResult.ptr);
        result.text.push_back('\n');

        for (const auto& command : document.commands)
        {
            if (EqualsAsciiIgnoreCase(command.name, "version"))
            {
                result.diagnostics.push_back(MakeDiagnostic(
                    DiagnosticCode::ReservedVersionCommand,
                    command.span,
                    "The version command is reserved for the file header."));
                continue;
            }

            if (!IsCommandName(command.name))
            {
                result.diagnostics.push_back(MakeDiagnostic(
                    DiagnosticCode::InvalidCommandName,
                    command.span,
                    "Command names must match [A-Za-z][A-Za-z0-9_]*."));
                continue;
            }

            if (command.arguments.empty())
            {
                result.diagnostics.push_back(MakeDiagnostic(
                    DiagnosticCode::MissingCommandArguments,
                    command.span,
                    "A serialized command requires at least one argument."));
                continue;
            }

            const auto normalizedName = AsciiLower(command.name);
            result.text.append(normalizedName);

            for (const auto& argument : command.arguments)
            {
                if (argument.quoted)
                {
                    if (!IsValidQuotedValue(argument.value))
                    {
                        result.diagnostics.push_back(MakeDiagnostic(
                            DiagnosticCode::InvalidQuotedArgument,
                            argument.span,
                            "Quoted argument contains a forbidden character."));
                        continue;
                    }

                    result.text.push_back(' ');
                    result.text.push_back('"');
                    result.text.append(argument.value);
                    result.text.push_back('"');
                }
                else
                {
                    if (!IsValidBareValue(argument.value))
                    {
                        result.diagnostics.push_back(MakeDiagnostic(
                            DiagnosticCode::InvalidBareArgument,
                            argument.span,
                            "Bare argument cannot be empty, contain whitespace or double quotes, or contain //."));
                        continue;
                    }

                    result.text.push_back(' ');
                    result.text.append(argument.value);
                }
            }

            result.text.push_back('\n');
        }

        if (!result.diagnostics.empty())
        {
            result.text.clear();
        }

        return result;
    }
}
