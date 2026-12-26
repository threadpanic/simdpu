/* The grammar.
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
static Expr *not(Expr *expr);
static Expr *new_step(Expr *place, int up, int old);
static Assign *new_assign(const char *name, Pos pos, Expr *value);
static Stmt *new_for(Pos pos, Stmt *start, Expr *expr, Stmt *step, Stmt *body);
static long long array_size(long long size, Pos pos);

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
    Number number;
    Type type;
    Function *function;
    Var *var;
    Stmt *stmt;
    Expr *expr;
}

%token END 0    "end of file"
%token BIT      "bit"
%token SIMD     "simd"
%token INT      "int"
%token VOID     "void"
%token RETURN   "return"
%token IF       "if"
%token ELSE     "else"
%token WHILE    "while"
%token DO       "do"
%token FOR      "for"
%token PLUS_PLUS "++"
%token MINUS_MINUS "--"
%token PRINTF   "printf"
%token NAND     "~~"
%token NOR      "!!"
%token NOT      "!"
%token AND      "&&"
%token OR       "||"
%token EQUAL    "=="
%token UNEQUAL  "!="
%token AT_MOST  "<="
%token AT_LEAST ">="
%token LEFT     "<<"
%token RIGHT    ">>"
%token <value> LITERAL "literal"
%token <number> NUMBER "number"
%token <name>  NAME    "name"
%token <name>  STRING  "string"

%type <function> program function
%type <type>     type value_type
%type <var>      params param_list param
%type <stmt>     block statements statement declaration change
%type <expr>     expr or_expr and_expr equal_expr less_expr shift_expr
%type <expr>     sum_expr product not_expr simple step place call args arg_list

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
    | INT                           { $$ = TYPE_INT; }
    | SIMD INT                      { $$ = TYPE_SIMD_INT; }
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
    | value_type NAME '[' NUMBER ']'
        {
            $$ = pool_alloc(sizeof *$$);
            $$->type = $1;
            $$->name = $2;
            $$->size = array_size($4.value, at(@4));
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
      declaration ';'
    | value_type NAME '[' NUMBER ']' ';'
        {
            error_at(at(@2), "'%s' has to start with values, like %s[%lld]"
                     " = { 0 }; the ones that you leave out are 0",
                     $2, $2, $4.value);
            YYABORT;
        }
    | value_type NAME '[' NUMBER ']' '=' '{' arg_list '}' ';'
        {
            $$ = new_stmt(STMT_DECLARE, at(@$));
            $$->type = $1;
            $$->assign = new_assign($2, at(@2), $8);
            $$->assign->size = array_size($4.value, at(@4));
        }
    | change ';'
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
    | FOR '(' declaration ';' expr ';' change ')' block
        { $$ = new_for(at(@$), $3, $5, $7, $9); }
    | FOR '(' change ';' expr ';' change ')' block
        { $$ = new_for(at(@$), $3, $5, $7, $9); }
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

declaration:
      value_type NAME '=' expr
        {
            $$ = new_stmt(STMT_DECLARE, at(@$));
            $$->type = $1;
            $$->assign = new_assign($2, at(@2), $4);
        }
    ;

change:
      place '=' expr
        {
            $$ = new_stmt(STMT_ASSIGN, at(@$));
            $$->assign = new_assign($1->name, $1->pos, $3);
            $$->assign->index = $1->left;
        }
    | step
        { $$ = new_stmt(STMT_STEP, at(@$)); $$->expr = $1; }
    ;

place:
      NAME
        { $$ = new_expr(EXPR_NAME, at(@1)); $$->name = $1; }
    | NAME '[' expr ']'
        {
            $$ = new_expr(EXPR_INDEX, at(@1));
            $$->name = $1;
            $$->left = $3;
        }
    ;

step:
      PLUS_PLUS place               { $$ = new_step($2, 1, 0); }
    | MINUS_MINUS place             { $$ = new_step($2, 0, 0); }
    | place PLUS_PLUS               { $$ = new_step($1, 1, 1); }
    | place MINUS_MINUS             { $$ = new_step($1, 0, 1); }
    ;

expr:
      or_expr
    | simple NAND simple
        { $$ = new_operator(EXPR_NAND, at(@2), $1, $3); }
    | simple NOR simple
        { $$ = new_operator(EXPR_NOR, at(@2), $1, $3); }
    ;

/* As in C, ! and - come first, then * / and %, + and -, the shifts, the
   comparisons, && and ||. */

or_expr:
      and_expr
    | or_expr OR and_expr
        { $$ = new_operator(EXPR_OR, at(@2), $1, $3); }
    ;

and_expr:
      equal_expr
    | and_expr AND equal_expr
        { $$ = new_operator(EXPR_AND, at(@2), $1, $3); }
    ;

equal_expr:
      less_expr
    | equal_expr EQUAL less_expr
        { $$ = new_operator(EXPR_EQUAL, at(@2), $1, $3); }
    | equal_expr UNEQUAL less_expr
        { $$ = not(new_operator(EXPR_EQUAL, at(@2), $1, $3)); }
    ;

less_expr:
      shift_expr
    | less_expr '<' shift_expr
        { $$ = new_operator(EXPR_LESS, at(@2), $1, $3); }
    | less_expr '>' shift_expr
        { $$ = new_operator(EXPR_GREATER, at(@2), $1, $3); }
    | less_expr AT_MOST shift_expr
        { $$ = not(new_operator(EXPR_GREATER, at(@2), $1, $3)); }
    | less_expr AT_LEAST shift_expr
        { $$ = not(new_operator(EXPR_LESS, at(@2), $1, $3)); }
    ;

shift_expr:
      sum_expr
    | shift_expr LEFT sum_expr
        { $$ = new_operator(EXPR_LEFT, at(@2), $1, $3); }
    | shift_expr RIGHT sum_expr
        { $$ = new_operator(EXPR_RIGHT, at(@2), $1, $3); }
    ;

sum_expr:
      product
    | sum_expr '+' product
        { $$ = new_operator(EXPR_ADD, at(@2), $1, $3); }
    | sum_expr '-' product
        { $$ = new_operator(EXPR_SUB, at(@2), $1, $3); }
    ;

product:
      not_expr
    | product '*' not_expr
        { $$ = new_operator(EXPR_MUL, at(@2), $1, $3); }
    | product '/' not_expr
        { $$ = new_operator(EXPR_DIV, at(@2), $1, $3); }
    | product '%' not_expr
        { $$ = new_operator(EXPR_REST, at(@2), $1, $3); }
    ;

not_expr:
      simple
    | NOT not_expr
        { $$ = new_operator(EXPR_NOT, at(@1), $2, NULL); }
    | '-' not_expr          /* 0 - a */
        {
            Expr *zero = new_expr(EXPR_LITERAL, at(@1));
            $$ = new_operator(EXPR_SUB, at(@1), zero, $2);
            $2->negated = $2->kind == EXPR_LITERAL;
        }
    | NOR not_expr          /* in front of a value, !! is ! twice */
        {
            $$ = new_operator(EXPR_NOT, at(@1), $2, NULL);
            $$ = new_operator(EXPR_NOT, at(@1), $$, NULL);
        }
    ;

simple:
      place
    | step
    | LITERAL
        {
            $$ = new_expr(EXPR_LITERAL, at(@1));
            $$->value = $1;
            $$->kind_of_value = IS_BIT;
        }
    | NUMBER
        {
            $$ = new_expr(EXPR_LITERAL, at(@1));
            $$->value = $1.value;
            $$->typed = $1.typed;
        }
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

static Expr *new_step(Expr *place, int up, int old)
{
    Expr *expr = new_operator(EXPR_STEP, place->pos, place, NULL);
    expr->up = up;
    expr->old = old;
    return expr;
}

static Assign *new_assign(const char *name, Pos pos, Expr *value)
{
    Assign *assign = pool_alloc(sizeof *assign);
    assign->name = name;
    assign->pos = pos;
    assign->value = value;
    return assign;
}

static Stmt *new_for(Pos pos, Stmt *start, Expr *expr, Stmt *step, Stmt *body)
{
    Stmt *stmt = new_stmt(STMT_FOR, pos);
    stmt->start = start;
    stmt->expr = expr;
    stmt->step = step;
    stmt->body = body;
    return stmt;
}

/* Returns a size that is safe to go on with. */
static long long array_size(long long size, Pos pos)
{
    if (size >= 1 && size <= 1000000)
        return size;
    error_at(pos, "an array has 1 to 1000000 places");
    return 1;
}

static Expr *not(Expr *expr)
{
    return new_operator(EXPR_NOT, expr->pos, expr, NULL);
}

static void yyerror(const char *message)
{
    error_at(at(yylloc), "%s", message);
}
