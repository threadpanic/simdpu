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
static Expr *not(Expr *expr);
static Expr *new_step(Expr *place, int up, int old);
static Var *new_var(Type type, const char *name, Pos pos);
static Stmt *new_loop(StmtKind kind, Pos pos, Expr *expr, Stmt *body);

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
%token QBIT     "qbit"
%token BIT      "bit"
%token SIMD     "simd"
%token INT      "int"
%token QUNSIGNED "qunsigned"
%token VOID     "void"
%token RETURN   "return"
%token IF       "if"
%token ELSE     "else"
%token WHILE    "while"
%token WATCH    "watch"
%token DO       "do"
%token FOR      "for"
%token PLUS_PLUS "++"
%token MINUS_MINUS "--"
%token PRINTF   "printf"
%token TURN     "turn"
%token LOOK     "look"
%token PUTBIT   "putbit"
%token PUTINT   "putint"
%token ANY      "any"
%token WIDTH    "width"
%token QFT   "qft"
%token ALL      "all"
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
%token <name>  ANGLE   "angle"

%type <function> program function
%type <type>     type value_type
%type <var>      params param_list param
%type <stmt>     block statements statement choice declaration change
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
      QBIT                          { $$ = TYPE_QBIT; }
    | BIT                           { $$ = TYPE_BIT; }
    | SIMD QBIT                     { $$ = TYPE_SIMD_QBIT; }
    | SIMD BIT                      { $$ = TYPE_SIMD_BIT; }
    | INT                           { $$ = TYPE_INT; }
    | QUNSIGNED                     { $$ = TYPE_QUNSIGNED; }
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
      value_type NAME               { $$ = new_var($1, $2, at(@2)); }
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
    | change ';'
    | call ';'
        { $$ = new_stmt(STMT_EXPR, at(@$)); $$->expr = $1; }
    | PUTBIT '(' expr ')' ';'
        { $$ = new_stmt(STMT_PUTBIT, at(@$)); $$->expr = $3; }
    | PUTINT '(' expr ')' ';'
        { $$ = new_stmt(STMT_PUTINT, at(@$)); $$->expr = $3; }
    | PRINTF '(' STRING ')' ';'
        { $$ = new_stmt(STMT_PRINTF, at(@$)); $$->format = $3; }
    | PRINTF '(' STRING ',' arg_list ')' ';'
        {
            $$ = new_stmt(STMT_PRINTF, at(@$));
            $$->format = $3;
            $$->args = $5;
        }
    | RETURN ';'
        { $$ = new_stmt(STMT_RETURN, at(@$)); }
    | RETURN expr ';'
        { $$ = new_stmt(STMT_RETURN, at(@$)); $$->expr = $2; }
    | choice
    | choice ELSE block
        { $$ = $1; $$->otherwise = $3; $$->has_else = 1; }
    | WHILE '(' expr ')' block
        { $$ = new_loop(STMT_WHILE, at(@$), $3, $5); }
    | WATCH '(' expr ')' block
        {
            Expr *seen = new_operator(EXPR_LOOK, at(@1), $3, NULL);
            $$ = new_loop(STMT_WHILE, at(@$), seen, $5);
        }
    | DO block WHILE '(' expr ')' ';'
        { $$ = new_loop(STMT_DO, at(@$), $5, $2); }
    | DO block WATCH '(' expr ')' ';'
        {
            Expr *seen = new_operator(EXPR_LOOK, at(@3), $5, NULL);
            $$ = new_loop(STMT_DO, at(@$), seen, $2);
        }
    | FOR '(' declaration ';' expr ';' change ')' block
        {
            $$ = new_loop(STMT_FOR, at(@$), $5, $9);
            $$->start = $3;
            $$->step = $7;
        }
    | FOR '(' change ';' expr ';' change ')' block
        {
            $$ = new_loop(STMT_FOR, at(@$), $5, $9);
            $$->start = $3;
            $$->step = $7;
        }
    ;

declaration:
      value_type NAME '=' expr
        {
            $$ = new_stmt(STMT_DECLARE, at(@$));
            $$->var = new_var($1, $2, at(@2));
            $$->expr = $4;
        }
    ;

change:
      place '=' expr
        {
            $$ = new_stmt(STMT_ASSIGN, at(@$));
            $$->place = $1;
            $$->expr = $3;
        }
    | step
        { $$ = new_stmt(STMT_STEP, at(@$)); $$->expr = $1; }
    ;

place:
      NAME
        { $$ = new_expr(EXPR_NAME, at(@1)); $$->name = $1; }
    ;

step:
      PLUS_PLUS place               { $$ = new_step($2, 1, 0); }
    | MINUS_MINUS place             { $$ = new_step($2, 0, 0); }
    | place PLUS_PLUS               { $$ = new_step($1, 1, 1); }
    | place MINUS_MINUS             { $$ = new_step($1, 0, 1); }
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
            $$->only_bit = 1;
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

/* turn, look, any and so on are built in; the rest are functions of the program. */
call:
      NAME '(' args ')'
        { $$ = new_expr(EXPR_CALL, at(@1)); $$->name = $1; $$->args = $3; }
    | TURN '(' expr ',' ANGLE ')'
        { $$ = new_operator(EXPR_TURN, at(@1), $3, NULL); $$->angle = $5; }
    | LOOK '(' expr ')'
        { $$ = new_operator(EXPR_LOOK, at(@1), $3, NULL); }
    | ANY '(' expr ')'
        { $$ = new_operator(EXPR_ANY, at(@1), $3, NULL); }
    | ALL '(' expr ')'
        { $$ = new_operator(EXPR_ALL, at(@1), $3, NULL); }
    | WIDTH '(' expr ')'
        { $$ = new_operator(EXPR_WIDTH, at(@1), $3, NULL); }
    | QFT '(' expr ')'
        { $$ = new_operator(EXPR_QFT, at(@1), $3, NULL); }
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

static Var *new_var(Type type, const char *name, Pos pos)
{
    Var *var = pool_alloc(sizeof *var);
    var->type = type;
    var->name = name;
    var->pos = pos;
    return var;
}

static Expr *new_step(Expr *place, int up, int old)
{
    Expr *expr = new_operator(EXPR_STEP, place->pos, place, NULL);
    expr->up = up;
    expr->old = old;
    return expr;
}

static Stmt *new_loop(StmtKind kind, Pos pos, Expr *expr, Stmt *body)
{
    Stmt *stmt = new_stmt(kind, pos);
    stmt->expr = expr;
    stmt->body = body;
    return stmt;
}

static Expr *not(Expr *expr)
{
    return new_operator(EXPR_NOT, expr->pos, expr, NULL);
}

static void yyerror(const char *message)
{
    error_at(at(yylloc), "%s", message);
}
