/* Turns the text of a program into tokens. */

%option noyywrap nounput noinput nodefault yylineno never-interactive

%{
#include "ast.h"
#include "parser.h"

#include <string.h>

static int column = 1;

static void advance(void);
static int number_token(void);
static int string_token(void);

#define YY_USER_ACTION advance();
%}

%x COMMENT

%%

"bit"           { return BIT; }
"int"           { uses_int = 1; return INT; }
"void"          { return VOID; }
"simd"          { uses_simd = 1; return SIMD; }
"return"        { return RETURN; }
"if"            { return IF; }
"else"          { return ELSE; }
"while"         { return WHILE; }
"for"           { return FOR; }
"do"            { return DO; }
"printf"        { return PRINTF; }

"false"         { yylval.value = 0; return LITERAL; }
"true"          { yylval.value = 1; return LITERAL; }

"++"            { return PLUS_PLUS; }
"--"            { return MINUS_MINUS; }

"~~"            { return NAND; }
"!!"            { return NOR; }

"!"             { return NOT; }
"&&"            { return AND; }
"||"            { return OR; }
"=="            { return EQUAL; }
"!="            { return UNEQUAL; }
"<="            { return AT_MOST; }
">="            { return AT_LEAST; }
"<<"            { return LEFT; }
">>"            { return RIGHT; }
[][(){},;=+*/%<>-] { return yytext[0]; }

"char"          {
        error_at((Pos){ yylloc.first_line, yylloc.first_column },
                 "there is no 'char' here, only 'bit' and 'int'");
        return YYerror;
    }

[a-zA-Z_][a-zA-Z0-9_]*  {
        yylval.name = pool_string(yytext, yyleng);
        return NAME;
    }

[0-9][a-zA-Z0-9_]*      { return number_token(); }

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

/* 42, 0x2a or 0b101010, up to 64 bits. In C a number like 010 is in base eight,
   which nobody expects, so that is an error. */
static int number_token(void)
{
    const char *digits = yytext;
    unsigned long long value = 0;
    int base = 10;

    if (digits[0] == '0' && (digits[1] == 'x' || digits[1] == 'b')) {
        base = digits[1] == 'x' ? 16 : 2;
        digits += 2;
    }
    if (!*digits || (base == 10 && digits[0] == '0' && digits[1]))
        base = 0;
    for (; base && *digits; digits++) {
        int digit = digit_value(*digits);
        if (digit >= base || value > (~0ull - digit) / base)
            base = 0;
        else
            value = value * base + digit;
    }
    if (!base) {
        error_at((Pos){ yylloc.first_line, yylloc.first_column },
                 "'%s' is not a number; write 42, 0x2a or 0b101010, with at"
                 " most 64 bits", yytext);
        return YYerror;
    }
    yylval.number.value = (long long)value;
    yylval.number.typed = pool_string(yytext, yyleng);
    return NUMBER;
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
