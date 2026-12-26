/* The grammar of the qbit language. */

%define parse.error verbose
%define parse.lac full          /* so the error names what could follow */
%locations
%expect 0

%code requires {
#include "ast.h"
}

%code {
#include "lexer.h"

static void yyerror(const char *message);

static Pos at(YYLTYPE location)
{
    return (Pos){ location.first_line, location.first_column };
}
}

%code provides {
extern Function *program;       /* what yyparse() found */
}

%union {
    int value;
    const char *name;
    Type type;
    Function *function;
    Var *var;
    Stmt *stmt;
    Expr *expr;
}

%token END 0    "end of file"
%token QBIT     "qbit"
%token BIT      "bit"
%token SIMD     "simd"
%token VOID     "void"
%token RETURN   "return"
%token IF       "if"
%token ELSE     "else"
%token WATCH    "watch"
%token DO       "do"
%token TURN     "turn"
%token LOOK     "look"
%token PUTBIT   "putbit"
%token NAND     "~~"
%token NOR      "!!"
%token NOT      "!"
%token AND      "&&"
%token OR       "||"
%token <value> LITERAL "literal"
%token <name>  NAME    "name"
%token <name>  ANGLE   "angle"

%type <function> program function
%type <type>     type value_type
%type <var>      params param_list param
%type <stmt>     block statements statement choice
%type <expr>     expr or_expr and_expr not_expr simple call args arg_list

%%

start:
      program                       { program = $1; }
    ;

program:
      function
    | function program              { $1->next = $2; $$ = $1; }
    ;

function:
      type NAME '(' params ')' block
        {
            $$ = pool_alloc(sizeof *$$);
            $$->type = $1;
            $$->name = $2;
            $$->pos = at(@2);
            $$->params = $4;
            $$->body = $6;
            $$->end = (Pos){ @6.last_line, @6.last_column - 1 };
        }
    ;

type:
      value_type
    | VOID                          { $$ = TYPE_VOID; }
    ;

value_type:
      QBIT                          { $$ = TYPE_QBIT; }
    | BIT                           { $$ = TYPE_BIT; }
    | SIMD QBIT                     { $$ = TYPE_SIMD_QBIT; }
    | SIMD BIT                      { $$ = TYPE_SIMD_BIT; }
    ;

params:
      %empty                        { $$ = NULL; }
    | VOID                          { $$ = NULL; }
    | param_list
    ;

param_list:
      param
    | param ',' param_list          { $1->next = $3; $$ = $1; }
    ;

param:
      value_type NAME
        {
            $$ = pool_alloc(sizeof *$$);
            $$->type = $1;
            $$->name = $2;
            $$->pos = at(@2);
        }
    ;

block:
      '{' statements '}'            { $$ = $2; }
    ;

statements:
      %empty                        { $$ = NULL; }
    | statement statements          { $1->next = $2; $$ = $1; }
    ;

statement:
      param '=' expr ';'
        {
            $$ = new_stmt(STMT_DECLARE, at(@$));
            $$->var = $1;
            $$->expr = $3;
        }
    | call ';'
        { $$ = new_stmt(STMT_EXPR, at(@$)); $$->expr = $1; }
    | PUTBIT '(' expr ')' ';'
        { $$ = new_stmt(STMT_PUTBIT, at(@$)); $$->expr = $3; }
    | RETURN ';'
        { $$ = new_stmt(STMT_RETURN, at(@$)); }
    | RETURN expr ';'
        { $$ = new_stmt(STMT_RETURN, at(@$)); $$->expr = $2; }
    | choice
    | choice ELSE block
        { $$ = $1; $$->otherwise = $3; $$->has_else = 1; }
    | WATCH '(' expr ')' block
        {
            $$ = new_stmt(STMT_WATCH, at(@$));
            $$->expr = new_operator(EXPR_LOOK, at(@1), $3, NULL);
            $$->body = $5;
        }
    | DO block WATCH '(' expr ')' ';'
        {
            $$ = new_stmt(STMT_DO, at(@$));
            $$->body = $2;
            $$->expr = new_operator(EXPR_LOOK, at(@3), $5, NULL);
        }
    ;

/* 'look (a) { ... }' is short for 'if (look(a)) { ... }'. */
choice:
      IF '(' expr ')' block
        { $$ = new_stmt(STMT_IF, at(@$)); $$->expr = $3; $$->body = $5; }
    | LOOK '(' expr ')' block
        {
            $$ = new_stmt(STMT_IF, at(@$));
            $$->expr = new_operator(EXPR_LOOK, at(@1), $3, NULL);
            $$->body = $5;
        }
    ;

expr:
      or_expr
    | simple NAND simple
        { $$ = new_operator(EXPR_NAND, at(@2), $1, $3); }
    | simple NOR simple
        { $$ = new_operator(EXPR_NOR, at(@2), $1, $3); }
    ;

/* As in C, ! comes first, then &&, then ||. */

or_expr:
      and_expr
    | or_expr OR and_expr
        { $$ = new_operator(EXPR_OR, at(@2), $1, $3); }
    ;

and_expr:
      not_expr
    | and_expr AND not_expr
        { $$ = new_operator(EXPR_AND, at(@2), $1, $3); }
    ;

not_expr:
      simple
    | NOT not_expr
        { $$ = new_operator(EXPR_NOT, at(@1), $2, NULL); }
    | NOR not_expr          /* in front of a value, !! is ! twice */
        {
            $$ = new_operator(EXPR_NOT, at(@1), $2, NULL);
            $$ = new_operator(EXPR_NOT, at(@1), $$, NULL);
        }
    ;

simple:
      NAME
        { $$ = new_expr(EXPR_NAME, at(@1)); $$->name = $1; }
    | LITERAL
        { $$ = new_expr(EXPR_LITERAL, at(@1)); $$->value = $1; }
    | call
    | '(' expr ')'
        { $$ = $2; }
    ;

/* turn and look are built in; the rest are functions of the program. */
call:
      NAME '(' args ')'
        { $$ = new_expr(EXPR_CALL, at(@1)); $$->name = $1; $$->args = $3; }
    | TURN '(' expr ',' ANGLE ')'
        { $$ = new_operator(EXPR_TURN, at(@1), $3, NULL); $$->angle = $5; }
    | LOOK '(' expr ')'
        { $$ = new_operator(EXPR_LOOK, at(@1), $3, NULL); }
    ;

args:
      %empty                        { $$ = NULL; }
    | arg_list
    ;

arg_list:
      expr
    | expr ',' arg_list             { $1->next = $3; $$ = $1; }
    ;

%%

Function *program;

static void yyerror(const char *message)
{
    error_at(at(yylloc), "%s", message);
}
