/* Turns the text of a program into tokens. */

%option noyywrap nounput noinput nodefault yylineno never-interactive

%{
#include "ast.h"
#include "parser.h"

static int column = 1;

static void advance(void);
static Pos here(void);

#define YY_USER_ACTION advance();
%}

%x COMMENT

%%

"qbit"          { return QBIT; }
"bit"           { return BIT; }
"simd"          { uses_simd = 1; return SIMD; }
"void"          { return VOID; }
"return"        { return RETURN; }
"if"            { return IF; }
"else"          { return ELSE; }
"watch"         { return WATCH; }
"do"            { return DO; }
"turn"          { return TURN; }
"look"          { return LOOK; }
"putbit"        { return PUTBIT; }

"0"|"false"     { yylval.value = 0; return LITERAL; }
"1"|"true"      { yylval.value = 1; return LITERAL; }

"~~"            { return NAND; }
"!!"            { return NOR; }
"!"             { return NOT; }
"&&"            { return AND; }
"||"            { return OR; }
[(){},;=]       { return yytext[0]; }

"while"|"for"   {
        error_at(here(), "there is no '%s' here, use 'watch'", yytext);
        return YYerror;
    }

"int"|"char"|"float"|"double"   {
        error_at(here(), "there is no '%s' here, only 'qbit' and 'bit'",
                 yytext);
        return YYerror;
    }

[a-zA-Z_][a-zA-Z0-9_]*  {
        yylval.name = pool_string(yytext, yyleng);
        return NAME;
    }

-?[0-9]+(\.[0-9]*)?[dr] {
        yylval.name = pool_string(yytext, yyleng);
        return ANGLE;
    }

-?[0-9][a-zA-Z0-9_.]*   {
        error_at(here(), "'%s' is not 0 or 1, and an angle ends in d"
                 " (degrees) or r (radians)", yytext);
        return YYerror;
    }

[ \t\r\f\v\n]+  { }
"//"[^\n]*      { }

"/*"            { BEGIN(COMMENT); }
<COMMENT>{
"*/"            { BEGIN(INITIAL); }
[^*]+|"*"       { }
<<EOF>>         {
        error_at(here(), "the file ends inside a comment");
        BEGIN(INITIAL);
        return YYerror;
    }
}

.               {
        unsigned char c = (unsigned char)yytext[0];
        if (c > 32 && c < 127)
            error_at(here(), "'%c' means nothing in this language", c);
        else
            error_at(here(), "unexpected byte 0x%02x", c);
        return YYerror;
    }

%%

static Pos here(void)
{
    return (Pos){ yylloc.first_line, yylloc.first_column };
}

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
