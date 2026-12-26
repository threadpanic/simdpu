/* Turns the text of a program into tokens. */

%option noyywrap nounput noinput nodefault yylineno never-interactive

%{
#include "ast.h"
#include "parser.h"

#include <string.h>

static int column = 1;

static void advance(void);
static int string_token(void);

#define YY_USER_ACTION advance();
%}

%x COMMENT

%%

"bit"           { return BIT; }
"void"          { return VOID; }
"simd"          { uses_simd = 1; return SIMD; }
"return"        { return RETURN; }
"if"            { return IF; }
"else"          { return ELSE; }
"while"         { return WHILE; }
"do"            { return DO; }
"printf"        { return PRINTF; }

"0"|"false"     { yylval.value = 0; return LITERAL; }
"1"|"true"      { yylval.value = 1; return LITERAL; }

"~~"            { return NAND; }
"!!"            { return NOR; }

"!"             { return NOT; }
"&&"            { return AND; }
"||"            { return OR; }
[(){},;=]       { return yytext[0]; }

"for"           {
        error_at((Pos){ yylloc.first_line, yylloc.first_column },
                 "there is no 'for' here, use 'while'");
        return YYerror;
    }

"int"|"char"    {
        error_at((Pos){ yylloc.first_line, yylloc.first_column },
                 "there is no '%s' here, 'bit' is the only type of value",
                 yytext);
        return YYerror;
    }

[a-zA-Z_][a-zA-Z0-9_]*  {
        yylval.name = pool_string(yytext, yyleng);
        return NAME;
    }

[0-9][a-zA-Z0-9_]*      {
        error_at((Pos){ yylloc.first_line, yylloc.first_column },
                 "'%s' is not a bit, only 0 and 1 are", yytext);
        return YYerror;
    }

\"([^"\\\n]|\\.)*\"     { return string_token(); }

\"              {
        error_at((Pos){ yylloc.first_line, yylloc.first_column },
                 "this string has no closing quote on the same line");
        return YYerror;
    }

[ \t\r\f\v\n]+  { }
"//"[^\n]*      { }

"/*"            { BEGIN(COMMENT); }
<COMMENT>{
"*/"            { BEGIN(INITIAL); }
[^*]+|"*"       { }
<<EOF>>         {
        error_at((Pos){ yylloc.first_line, yylloc.first_column },
                 "the file ends inside a comment");
        BEGIN(INITIAL);
        return YYerror;
    }
}

.               {
        Pos pos = { yylloc.first_line, yylloc.first_column };
        unsigned char c = (unsigned char)yytext[0];
        if (c > 32 && c < 127)
            error_at(pos, "'%c' means nothing in this language", c);
        else
            error_at(pos, "unexpected byte 0x%02x", c);
        return YYerror;
    }

%%

/* Keep yylloc on the token just read. */
static void advance(void)
{
    yylloc.first_line = yylloc.last_line;
    yylloc.first_column = column;
    for (int i = 0; i < yyleng; i++) {
        if (yytext[i] == '\n')
            column = 1;
        else
            column++;
    }
    yylloc.last_line = yylineno;
    yylloc.last_column = column;
}

static int digit_value(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return 99;
}

/* Replace the escapes of C (\n, \", \033, \x1b, ...) by what they mean. */
static int string_token(void)
{
    static const char letters[] = "abfnrtv\\\"'?";
    static const char meaning[] = "\a\b\f\n\r\t\v\\\"'?";
    Pos pos = { yylloc.first_line, yylloc.first_column };
    char *text = pool_string(yytext + 1, yyleng - 2);
    const char *in = text, *end = text + yyleng - 2;
    char *out = text;

    while (in < end) {
        if (*in == '\0') {
            error_at(pos, "a string cannot contain a zero byte");
            return YYerror;
        }
        if (*in != '\\') {
            *out++ = *in++;
            continue;
        }
        in++;
        const char *letter = *in ? strchr(letters, *in) : NULL;
        if (letter) {
            *out++ = meaning[letter - letters];
            in++;
            continue;
        }
        int value = 0, digits = 0;
        if (*in == 'x') {
            for (in++; digit_value(*in) < 16 && value < 256; in++, digits++)
                value = value * 16 + digit_value(*in);
        } else {
            for (; digit_value(*in) < 8 && digits < 3; in++, digits++)
                value = value * 8 + digit_value(*in);
        }
        if (digits == 0) {
            error_at(pos, "unknown escape in this string: '\\%c'", *in);
            return YYerror;
        }
        if (value == 0 || value > 255) {
            error_at(pos, "a character code in a string goes from 1 to 255");
            return YYerror;
        }
        *out++ = (char)value;
    }
    *out = '\0';
    yylval.name = text;
    return STRING;
}
