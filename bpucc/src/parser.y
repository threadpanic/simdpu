/* The grammar, version two: bits only.
   The rules follow the BNF line by line, with the same names. */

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
    Assign *assign;
    Expr *expr;
}

%token END 0    "end of file"
%token BIT      "bit"
%token SIMD     "simd"
%token VOID     "void"
%token RETURN   "return"
%token IF       "if"
%token ELSE     "else"
%token WHILE    "while"
%token DO       "do"
%token PRINTF   "printf"
%token NAND     "~~"
%token NOR      "!!"
%token NOT      "!"
%token AND      "&&"
%token OR       "||"
%token <value> LITERAL "literal"
%token <name>  NAME    "name"
%token <name>  STRING  "string"

%type <function> program function
%type <type>     type value_type
%type <var>      params param_list param
%type <stmt>     block statements statement
%type <assign>   assign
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
      BIT                           { $$ = TYPE_BIT; }
    | SIMD BIT                      { $$ = TYPE_SIMD; }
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
      value_type assign ';'
        {
            $$ = new_stmt(STMT_DECLARE, at(@$));
            $$->type = $1;
            $$->assign = $2;
        }
    | assign ';'
        { $$ = new_stmt(STMT_ASSIGN, at(@$)); $$->assign = $1; }
    | call ';'
        { $$ = new_stmt(STMT_CALL, at(@$)); $$->expr = $1; }
    | RETURN ';'
        { $$ = new_stmt(STMT_RETURN, at(@$)); }
    | RETURN expr ';'
        { $$ = new_stmt(STMT_RETURN, at(@$)); $$->expr = $2; }
    | IF '(' expr ')' block
        { $$ = new_stmt(STMT_IF, at(@$)); $$->expr = $3; $$->body = $5; }
    | IF '(' expr ')' block ELSE block
        {
            $$ = new_stmt(STMT_IF, at(@$));
            $$->expr = $3;
            $$->body = $5;
            $$->otherwise = $7;
            $$->has_else = 1;
        }
    | WHILE '(' expr ')' block
        { $$ = new_stmt(STMT_WHILE, at(@$)); $$->expr = $3; $$->body = $5; }
    | DO block WHILE '(' expr ')' ';'
        { $$ = new_stmt(STMT_DO, at(@$)); $$->body = $2; $$->expr = $5; }
    | PRINTF '(' STRING ')' ';'
        { $$ = new_stmt(STMT_PRINTF, at(@$)); $$->format = $3; }
    | PRINTF '(' STRING ',' arg_list ')' ';'
        {
            $$ = new_stmt(STMT_PRINTF, at(@$));
            $$->format = $3;
            $$->args = $5;
        }
    ;

assign:
      NAME '=' expr
        {
            $$ = pool_alloc(sizeof *$$);
            $$->name = $1;
            $$->pos = at(@1);
            $$->value = $3;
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

call:
      NAME '(' args ')'
        { $$ = new_expr(EXPR_CALL, at(@1)); $$->name = $1; $$->args = $3; }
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
