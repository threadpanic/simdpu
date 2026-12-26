/* The tree the parser builds, and the passes that walk over it. */
#ifndef AST_H
#define AST_H

#include <stddef.h>
#include <stdio.h>

typedef struct { int line, column; } Pos;

typedef enum { TYPE_VOID, TYPE_BIT, TYPE_SIMD } Type;

/* A declared variable or parameter. The number keeps two variables with
   the same name apart in the generated C. */
typedef struct Var {
    const char *name;
    Pos pos;
    Type type;
    int number;
    struct Var *next;           /* next parameter */
    struct Var *outer;          /* next variable in scope, used by check.c */
    struct Var *listed;         /* next variable of the same function */
} Var;

/* What an instruction reads: a constant, a variable, or an added place. */
typedef struct {
    const Var *var;             /* NULL: not a variable */
    int place;                  /* 0: not an added place */
    int constant;
} Operand;

typedef enum {
    EXPR_LITERAL, EXPR_NAME, EXPR_CALL,
    EXPR_NAND, EXPR_NOR,            /* ~~ and !! */
    EXPR_NOT, EXPR_AND, EXPR_OR     /* !, && and || */
} ExprKind;

typedef struct Expr {
    ExprKind kind;
    Pos pos;
    int value;                  /* EXPR_LITERAL */
    int in_lanes;               /* EXPR_CALL: run this one in every lane */
    int reads_lanes;            /* EXPR_CALL: a getbit() for every lane */
    const char *name;           /* EXPR_NAME, EXPR_CALL */
    Var *var;                   /* EXPR_NAME, filled in by check.c */
    struct Function *function;  /* EXPR_CALL, filled in by check.c */
    struct Expr *left, *right;  /* all operators; EXPR_NOT has only left */
    struct Expr *args;          /* EXPR_CALL */
    struct Expr *next;          /* next argument */
    Operand operand;            /* an argument's value, used by listing.c */
} Expr;

typedef struct {
    const char *name;
    Pos pos;
    Expr *value;
    Var *var;                   /* filled in by check.c */
} Assign;

typedef enum {
    STMT_DECLARE, STMT_ASSIGN, STMT_CALL, STMT_RETURN,
    STMT_IF, STMT_WHILE, STMT_DO, STMT_PRINTF
} StmtKind;

typedef struct Stmt {
    StmtKind kind;
    Pos pos;
    Type type;                  /* DECLARE */
    Assign *assign;             /* DECLARE, ASSIGN */
    Expr *expr;                 /* CALL, RETURN (or NULL), all conditions */
    struct Stmt *body;          /* IF, WHILE, DO */
    struct Stmt *otherwise;     /* IF */
    int has_else;
    const char *format;         /* PRINTF */
    Expr *args;                 /* PRINTF */
    struct Stmt *next;
} Stmt;

/* One place where a function calls another, collected by check.c. */
typedef struct Call {
    struct Function *callee;
    Pos pos;
    int in_lanes;
    struct Call *next;
} Call;

typedef enum { USER_FUNCTION, GETBIT, PUTBIT } FunctionKind;

typedef struct Function {
    FunctionKind kind;
    Type type;
    const char *name;
    Pos pos;
    Var *params;
    Var *variables;             /* parameters too, filled in by check.c */
    Stmt *body;
    Pos end;                    /* the closing brace */
    Call *calls;                /* filled in by check.c */
    int lanes_too;              /* somebody runs it in every lane */
    Pos first_choice;           /* its first if, while or do, or line 0 */
    enum { NEW, OPEN, DONE } visit; /* used by check.c to find recursion */
    struct Function *next;
} Function;

/* ast.c: all memory comes from one pool and is given back at the end. */
void *pool_alloc(size_t size);  /* zeroed; exits when memory runs out */
char *pool_string(const char *text, size_t length);
void pool_free(void);

Expr *new_expr(ExprKind kind, Pos pos);
Expr *new_operator(ExprKind kind, Pos pos, Expr *left, Expr *right);
Stmt *new_stmt(StmtKind kind, Pos pos);

/* main.c: print "file:line:column: error: ..." and count it. */
#if defined(__GNUC__)
__attribute__((format(printf, 2, 3)))
#endif
void error_at(Pos pos, const char *format, ...);
extern int error_count;
extern int uses_simd;           /* the word simd is in the program */

/* check.c: the rules a grammar does not express. */
Function *find_function(Function *program, const char *name);
void check_program(Function *program);

/* A function for plain bits also takes simd bits, and then it runs in every
   lane: all bits in it are simd. emit.c and listing.c write such a function
   once more for that. 'in_lanes' says whether we are inside such a copy. */
int call_in_lanes(const Expr *call, int in_lanes);  /* calls it such a copy? */
int is_simd(const Expr *expr, int in_lanes);        /* is its value simd? */

/* emit.c: write a checked program as C, for one of four machines. They differ
   in the operators they have as an instruction: only nand, only nor, the three
   of not/and/or, or all five. The others are built from those. */
typedef enum { MACHINE_NAND, MACHINE_NOR, MACHINE_BOOL, MACHINE_ALL } Machine;
void emit_program(Function *program, Machine machine, FILE *out);

/* listing.c: write it as a list of simple instructions, to read. */
void list_program(Function *program, Machine machine, FILE *out);

#endif
