// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#include <cstdint>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

import micatune.config;

namespace
{
    namespace cfg = micatune::config;

    int g_checks = 0;
    int g_failures = 0;

    void Check(bool condition, std::string_view expression, int line)
    {
        ++g_checks;
        if (condition)
        {
            return;
        }

        ++g_failures;
        std::cerr << "FAIL line " << line << ": " << expression << '\n';
    }

#define CHECK(expression) Check((expression), #expression, __LINE__)

    bool HasDiagnostic(
        const std::vector<cfg::Diagnostic>& diagnostics,
        cfg::DiagnosticCode code)
    {
        for (const auto& diagnostic : diagnostics)
        {
            if (diagnostic.code == code)
            {
                return true;
            }
        }

        return false;
    }

    std::string_view Lexeme(
        std::string_view input,
        const cfg::LexResult& result,
        std::size_t index)
    {
        if (index >= result.tokens.size())
        {
            return {};
        }

        return cfg::GetLexeme(input, result.tokens[index]);
    }

    cfg::CommandArgument MakeArgument(std::string value, bool quoted)
    {
        cfg::CommandArgument argument;
        argument.value = std::move(value);
        argument.quoted = quoted;
        return argument;
    }

    cfg::Command MakeCommand(
        std::string name,
        std::vector<cfg::CommandArgument> arguments)
    {
        cfg::Command command;
        command.name = std::move(name);
        command.arguments = std::move(arguments);
        return command;
    }

    void TestLexerTokensAndComments()
    {
        constexpr std::string_view input =
            "// header\r\n"
            "version 1\n"
            "accent_color #0078D4 // inline\n"
            "track a1 \"D:\\Music\\Library\" \"夜曲\"\n";

        const auto result = cfg::Lex(input);
        CHECK(result.Ok());
        CHECK(result.tokens.size() == 15);

        CHECK(result.tokens[0].kind == cfg::TokenKind::Comment);
        CHECK(Lexeme(input, result, 0) == "// header");
        CHECK(result.tokens[1].kind == cfg::TokenKind::LineBreak);
        CHECK(result.tokens[1].span.length == 2);

        CHECK(result.tokens[2].kind == cfg::TokenKind::Command);
        CHECK(Lexeme(input, result, 2) == "version");
        CHECK(result.tokens[2].span.line == 2);
        CHECK(result.tokens[2].span.column == 1);
        CHECK(result.tokens[3].kind == cfg::TokenKind::BareArgument);
        CHECK(Lexeme(input, result, 3) == "1");

        CHECK(result.tokens[6].kind == cfg::TokenKind::BareArgument);
        CHECK(Lexeme(input, result, 6) == "#0078D4");
        CHECK(result.tokens[7].kind == cfg::TokenKind::Comment);
        CHECK(Lexeme(input, result, 7) == "// inline");

        CHECK(Lexeme(input, result, 11) == "\"D:\\Music\\Library\"");
        CHECK(Lexeme(input, result, 12) == "\"夜曲\"");
        CHECK(result.tokens.back().kind == cfg::TokenKind::EndOfFile);
    }

    void TestLexerUnicodeColumns()
    {
        constexpr std::string_view input =
            "version 1\n"
            "track a \"夜曲\" tail\n";

        const auto result = cfg::Lex(input);
        CHECK(result.Ok());
        CHECK(result.tokens.size() == 9);
        CHECK(result.tokens[6].kind == cfg::TokenKind::BareArgument);
        CHECK(Lexeme(input, result, 6) == "tail");
        CHECK(result.tokens[6].span.line == 2);
        CHECK(result.tokens[6].span.column == 14);
    }

    void TestLexerQuotedCommentAndLiteralBackslash()
    {
        constexpr std::string_view input =
            "name \"a//b\" // tail\n"
            "root id \"D:\\Music\\\"\n"
            "empty \"\"\n";

        const auto result = cfg::Lex(input);
        CHECK(result.Ok());
        CHECK(result.tokens.size() == 12);
        CHECK(result.tokens[0].kind == cfg::TokenKind::Command);
        CHECK(result.tokens[1].kind == cfg::TokenKind::QuotedArgument);
        CHECK(Lexeme(input, result, 1) == "\"a//b\"");
        CHECK(result.tokens[2].kind == cfg::TokenKind::Comment);

        CHECK(Lexeme(input, result, 6) == "\"D:\\Music\\\"");
        CHECK(Lexeme(input, result, 9) == "\"\"");
    }

    void TestLexerDiagnostics()
    {
        {
            const std::string input =
                std::string("\xEF\xBB\xBF") + "version 1\n";
            const auto result = cfg::Lex(input);
            CHECK(!result.Ok());
            CHECK(HasDiagnostic(
                result.diagnostics,
                cfg::DiagnosticCode::Utf8Bom));
        }

        {
            const std::string input =
                std::string("version 1\nname ") + "\xC0\xAF" + "\n";
            const auto result = cfg::Lex(input);
            CHECK(!result.Ok());
            CHECK(HasDiagnostic(
                result.diagnostics,
                cfg::DiagnosticCode::InvalidUtf8));
        }

        {
            constexpr std::string_view input = "version 1\rname value\n";
            const auto result = cfg::Lex(input);
            CHECK(!result.Ok());
            CHECK(HasDiagnostic(
                result.diagnostics,
                cfg::DiagnosticCode::LoneCarriageReturn));
        }

        {
            constexpr std::string_view input =
                "version 1\nname \"unterminated\n";
            const auto result = cfg::Lex(input);
            CHECK(!result.Ok());
            CHECK(HasDiagnostic(
                result.diagnostics,
                cfg::DiagnosticCode::UnterminatedQuotedArgument));
        }

        {
            constexpr std::string_view input =
                "version 1\nname abc\"def\n";
            const auto result = cfg::Lex(input);
            CHECK(!result.Ok());
            CHECK(HasDiagnostic(
                result.diagnostics,
                cfg::DiagnosticCode::UnexpectedQuoteInBareArgument));
        }

        {
            constexpr std::string_view input =
                "version 1\nname \"x\"tail\n";
            const auto result = cfg::Lex(input);
            CHECK(!result.Ok());
            CHECK(HasDiagnostic(
                result.diagnostics,
                cfg::DiagnosticCode::UnexpectedCharacterAfterQuote));
        }

        {
            constexpr std::string_view input = "1volume value\n";
            const auto result = cfg::Lex(input);
            CHECK(!result.Ok());
            CHECK(HasDiagnostic(
                result.diagnostics,
                cfg::DiagnosticCode::InvalidCommandIdentifier));
        }
    }

    void TestLexerTabsControlAndAdjacentComments()
    {
        {
            constexpr std::string_view input =
                "version\t1\n"
                "name\t\"a\tb\"\tvalue\n";
            const auto result = cfg::Lex(input);
            CHECK(result.Ok());
            CHECK(result.tokens.size() == 8);
            CHECK(Lexeme(input, result, 0) == "version");
            CHECK(Lexeme(input, result, 1) == "1");
            CHECK(Lexeme(input, result, 3) == "name");
            CHECK(Lexeme(input, result, 4) == "\"a\tb\"");
            CHECK(Lexeme(input, result, 5) == "value");
        }

        {
            std::string input = "version 1\nname a";
            input.push_back('\0');
            input += "b\n";
            const auto result = cfg::Lex(input);
            CHECK(!result.Ok());
            CHECK(HasDiagnostic(
                result.diagnostics,
                cfg::DiagnosticCode::InvalidControlCharacter));
        }

        {
            constexpr std::string_view input =
                "version 1\n"
                "accent_color #0078D4//comment\n"
                "name \"x\"//comment\n";
            const auto result = cfg::Lex(input);
            CHECK(result.Ok());
            CHECK(result.tokens.size() == 12);
            CHECK(result.tokens[5].kind == cfg::TokenKind::Comment);
            CHECK(result.tokens.back().kind == cfg::TokenKind::EndOfFile);
        }
    }

    void TestParserValidDocument()
    {
        constexpr std::string_view input =
            "// leading comment\n"
            "\n"
            "Version 1\n"
            "repeat_mode all\n"
            "shuffle false\n"
            "accent_color #0078D4 // inline\n"
            "playlist_name \"夜曲\"\n"
            "empty \"\"\n"
            "root a1 \"D:\\Music\\Library\"\n";

        const auto result = cfg::Parse(input);
        CHECK(result.Ok());
        CHECK(result.document.version == 1);
        CHECK(result.document.commands.size() == 6);

        CHECK(result.document.commands[0].name == "repeat_mode");
        CHECK(result.document.commands[0].arguments.size() == 1);
        CHECK(result.document.commands[0].arguments[0].value == "all");
        CHECK(!result.document.commands[0].arguments[0].quoted);

        CHECK(result.document.commands[3].name == "playlist_name");
        CHECK(result.document.commands[3].arguments[0].value == "夜曲");
        CHECK(result.document.commands[3].arguments[0].quoted);

        CHECK(result.document.commands[4].arguments[0].value.empty());
        CHECK(result.document.commands[4].arguments[0].quoted);
        CHECK(result.document.commands[5].arguments[1].value
            == "D:\\Music\\Library");
    }

    void TestParserHeaderDiagnostics()
    {
        {
            const auto result = cfg::Parse("repeat_mode All\n");
            CHECK(!result.Ok());
            CHECK(HasDiagnostic(
                result.diagnostics,
                cfg::DiagnosticCode::MissingVersionHeader));
        }

        {
            const auto result = cfg::Parse("");
            CHECK(!result.Ok());
            CHECK(HasDiagnostic(
                result.diagnostics,
                cfg::DiagnosticCode::MissingVersionHeader));
        }

        {
            const auto result = cfg::Parse("version x\n");
            CHECK(!result.Ok());
            CHECK(HasDiagnostic(
                result.diagnostics,
                cfg::DiagnosticCode::InvalidVersionHeader));
        }

        {
            const auto result = cfg::Parse("version 01\n");
            CHECK(!result.Ok());
            CHECK(HasDiagnostic(
                result.diagnostics,
                cfg::DiagnosticCode::InvalidVersionHeader));
        }

        {
            const auto result = cfg::Parse("version 4294967296\n");
            CHECK(!result.Ok());
            CHECK(HasDiagnostic(
                result.diagnostics,
                cfg::DiagnosticCode::InvalidVersionHeader));
        }

        {
            const auto result = cfg::Parse("version 1 extra\n");
            CHECK(!result.Ok());
            CHECK(HasDiagnostic(
                result.diagnostics,
                cfg::DiagnosticCode::InvalidVersionHeader));
        }

        {
            const auto result = cfg::Parse("version 1\nversion 1\n");
            CHECK(!result.Ok());
            CHECK(HasDiagnostic(
                result.diagnostics,
                cfg::DiagnosticCode::ReservedVersionCommand));
        }
    }

    void TestParserStatementDiagnostics()
    {
        {
            const auto result = cfg::Parse("version 1\nshuffle\n");
            CHECK(!result.Ok());
            CHECK(HasDiagnostic(
                result.diagnostics,
                cfg::DiagnosticCode::MissingCommandArguments));
        }

        {
            const auto result = cfg::Parse("version 1\n\"quoted\" value\n");
            CHECK(!result.Ok());
            CHECK(HasDiagnostic(
                result.diagnostics,
                cfg::DiagnosticCode::ExpectedCommand));
        }

        {
            const auto result = cfg::Parse(
                "version 1\n"
                "shuffle\n"
                "repeat_mode All\n");
            CHECK(!result.Ok());
            CHECK(HasDiagnostic(
                result.diagnostics,
                cfg::DiagnosticCode::MissingCommandArguments));
            CHECK(result.document.commands.size() == 1);
            CHECK(result.document.commands[0].name == "repeat_mode");
        }
    }

    void TestParserLineAndCommentEdges()
    {
        {
            constexpr std::string_view input =
                "version 0\n"
                "shuffle false // comment";
            const auto result = cfg::Parse(input);
            CHECK(result.Ok());
            CHECK(result.document.version == 0);
            CHECK(result.document.commands.size() == 1);
            CHECK(result.document.commands[0].name == "shuffle");
            CHECK(result.document.commands[0].arguments[0].value == "false");
        }

        {
            constexpr std::string_view input =
                "version 1\n"
                "name \"x\"//comment";
            const auto result = cfg::Parse(input);
            CHECK(result.Ok());
            CHECK(result.document.commands.size() == 1);
            CHECK(result.document.commands[0].arguments[0].value == "x");
        }

        {
            constexpr std::string_view input =
                "// only\n"
                "\n"
                "// comments\n";
            const auto result = cfg::Parse(input);
            CHECK(!result.Ok());
            CHECK(HasDiagnostic(
                result.diagnostics,
                cfg::DiagnosticCode::MissingVersionHeader));
        }
    }

    void TestSerializerCanonicalOutput()
    {
        cfg::ConfigDocument document;
        document.version = 1;
        document.commands.push_back(MakeCommand(
            "Repeat_Mode",
            { MakeArgument("All", false) }));
        document.commands.push_back(MakeCommand(
            "playlist_name",
            { MakeArgument("夜曲", true) }));
        document.commands.push_back(MakeCommand(
            "empty",
            { MakeArgument("", true) }));
        document.commands.push_back(MakeCommand(
            "root",
            {
                MakeArgument("a1", false),
                MakeArgument("D:\\Music\\", true)
            }));
        document.commands.push_back(MakeCommand(
            "Shuffle",
            { MakeArgument("false", false) }));

        const auto result = cfg::Serialize(document);
        CHECK(result.Ok());
        const std::string expected =
            "version 1\n"
            "repeat_mode All\n"
            "playlist_name \"夜曲\"\n"
            "empty \"\"\n"
            "root a1 \"D:\\Music\\\"\n"
            "shuffle false\n";
        CHECK(result.text == expected);
        CHECK(result.text.find('\r') == std::string::npos);
    }

    void TestSerializerRoundTrip()
    {
        constexpr std::string_view original =
            "version 1\n"
            "repeat_mode All\n"
            "volume 0.8\n"
            "accent_color #0078D4\n"
            "playlist_name \"夜曲 // live\"\n"
            "root a1 \"\\\\server\\music\\\"\n";

        const auto parsed = cfg::Parse(original);
        CHECK(parsed.Ok());

        const auto serialized = cfg::Serialize(parsed.document);
        CHECK(serialized.Ok());

        const auto reparsed = cfg::Parse(serialized.text);
        CHECK(reparsed.Ok());
        CHECK(reparsed.document.version == parsed.document.version);
        CHECK(reparsed.document.commands.size()
            == parsed.document.commands.size());

        for (std::size_t commandIndex = 0;
            commandIndex < parsed.document.commands.size();
            ++commandIndex)
        {
            const auto& expected = parsed.document.commands[commandIndex];
            const auto& actual = reparsed.document.commands[commandIndex];
            CHECK(actual.name == expected.name);
            CHECK(actual.arguments.size() == expected.arguments.size());

            for (std::size_t argumentIndex = 0;
                argumentIndex < expected.arguments.size();
                ++argumentIndex)
            {
                CHECK(actual.arguments[argumentIndex].value
                    == expected.arguments[argumentIndex].value);
                CHECK(actual.arguments[argumentIndex].quoted
                    == expected.arguments[argumentIndex].quoted);
            }
        }
    }

    void TestSerializerDiagnostics()
    {
        {
            cfg::ConfigDocument document;
            document.version = 1;
            document.commands.push_back(MakeCommand(
                "version",
                { MakeArgument("1", false) }));
            const auto result = cfg::Serialize(document);
            CHECK(!result.Ok());
            CHECK(result.text.empty());
            CHECK(HasDiagnostic(
                result.diagnostics,
                cfg::DiagnosticCode::ReservedVersionCommand));
        }

        {
            cfg::ConfigDocument document;
            document.version = 1;
            document.commands.push_back(MakeCommand(
                "1bad",
                { MakeArgument("value", false) }));
            const auto result = cfg::Serialize(document);
            CHECK(!result.Ok());
            CHECK(HasDiagnostic(
                result.diagnostics,
                cfg::DiagnosticCode::InvalidCommandName));
        }

        {
            cfg::ConfigDocument document;
            document.version = 1;
            document.commands.push_back(MakeCommand(
                "empty_command",
                {}));
            const auto result = cfg::Serialize(document);
            CHECK(!result.Ok());
            CHECK(HasDiagnostic(
                result.diagnostics,
                cfg::DiagnosticCode::MissingCommandArguments));
        }

        {
            cfg::ConfigDocument document;
            document.version = 1;
            document.commands.push_back(MakeCommand(
                "name",
                { MakeArgument("a//b", false) }));
            document.commands.push_back(MakeCommand(
                "quoted",
                { MakeArgument("bad\"value", true) }));
            const auto result = cfg::Serialize(document);
            CHECK(!result.Ok());
            CHECK(result.text.empty());
            CHECK(HasDiagnostic(
                result.diagnostics,
                cfg::DiagnosticCode::InvalidBareArgument));
            CHECK(HasDiagnostic(
                result.diagnostics,
                cfg::DiagnosticCode::InvalidQuotedArgument));
        }

        {
            cfg::ConfigDocument document;
            document.version = 1;
            document.commands.push_back(MakeCommand(
                "name",
                { MakeArgument("line1\nline2", true) }));
            const auto result = cfg::Serialize(document);
            CHECK(!result.Ok());
            CHECK(result.text.empty());
            CHECK(HasDiagnostic(
                result.diagnostics,
                cfg::DiagnosticCode::InvalidQuotedArgument));
        }
    }

    void TestSerializerAllowsLiteralBackslashAndHash()
    {
        cfg::ConfigDocument document;
        document.version = 42;
        document.commands.push_back(MakeCommand(
            "accent_color",
            { MakeArgument("#0078D4", false) }));
        document.commands.push_back(MakeCommand(
            "root",
            {
                MakeArgument("a1", false),
                MakeArgument("\\\\server\\share", true)
            }));

        const auto result = cfg::Serialize(document);
        CHECK(result.Ok());
        CHECK(result.text
            == "version 42\n"
               "accent_color #0078D4\n"
               "root a1 \"\\\\server\\share\"\n");
    }
}

int main()
{
    TestLexerTokensAndComments();
    TestLexerUnicodeColumns();
    TestLexerQuotedCommentAndLiteralBackslash();
    TestLexerDiagnostics();
    TestLexerTabsControlAndAdjacentComments();
    TestParserValidDocument();
    TestParserHeaderDiagnostics();
    TestParserStatementDiagnostics();
    TestParserLineAndCommentEdges();
    TestSerializerCanonicalOutput();
    TestSerializerRoundTrip();
    TestSerializerDiagnostics();
    TestSerializerAllowsLiteralBackslashAndHash();

    if (g_failures == 0)
    {
        std::cout << "PASS " << g_checks << " checks\n";
        return 0;
    }

    std::cerr << "FAILED " << g_failures << " of "
        << g_checks << " checks\n";
    return 1;
}
