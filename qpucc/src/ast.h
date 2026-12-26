/* The tree the parser builds, and the passes that walk over it. */
#ifndef AST_H
#define AST_H

#include <stddef.h>
#include <stdio.h>

typedef struct { int line, column; } Pos;

typedef enum {
    TYPE_VOID, TYPE_BIT, TYPE_QBIT, TYPE_SIMD_BIT, TYPE_SIMD_QBIT
} Type;

/* A declared variable or parameter. */
typedef struct Var {
    const char *name;
    Pos pos;
    Type type;
    struct Wire *wire;          /* what it stands for, used by gates.c */
    struct Var *next;           /* next parameter */
    struct Var *outer;          /* next variable in scope, used by check.c */
} Var;

typedef enum {
    EXPR_LITERAL, EXPR_NAME, EXPR_CALL,
    EXPR_NAND, EXPR_NOR,            /* ~~ and !! */
    EXPR_NOT, EXPR_AND, EXPR_OR,    /* !, && and || */
    EXPR_TURN, EXPR_LOOK
} ExprKind;

typedef struct Expr {
    ExprKind kind;
    Pos pos;
    Type type;                  /* filled in by check.c */
    int loose;                  /* made of 0 and 1 only, so it becomes simd
                                   where that is needed; see check.c */
    int in_lanes;               /* EXPR_CALL: run this one in every lane */
    int value;                  /* EXPR_LITERAL */
    const char *name;           /* EXPR_NAME, EXPR_CALL */
    const char *angle;          /* EXPR_TURN, as it was typed: "45.0d" */
    Var *var;                   /* EXPR_NAME, filled in by check.c */
    struct Function *function;  /* EXPR_CALL, filled in by check.c */
    struct Expr *left, *right;  /* operators; not, turn and look: only left */
    struct Expr *args;          /* EXPR_CALL */
    struct Expr *next;          /* next argument */
} Expr;

typedef enum {
    STMT_DECLARE, STMT_EXPR, STMT_PUTBIT, STMT_RETURN,
    STMT_IF, STMT_WATCH, STMT_DO
} StmtKind;

typedef struct Stmt {
    StmtKind kind;
    Pos pos;
    Var *var;                   /* DECLARE */
    Expr *expr;                 /* all; NULL for 'return;' */
    struct Stmt *body;          /* IF, WATCH, DO */
    struct Stmt *otherwise;     /* IF */
    int has_else;
    struct Stmt *next;
} Stmt;

/* One place where a function calls another, collected by check.c. */
typedef struct Call {
    struct Function *callee;
    Pos pos;
    struct Call *next;
} Call;

typedef struct Function {
    Type type;
    const char *name;
    Pos pos;
    Var *params;
    Stmt *body;
    Pos end;                    /* the closing brace */
    Call *calls;                /* filled in by check.c */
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
void put_source_line(int number, FILE *out);

/* check.c: the rules a grammar does not express. */
Function *find_function(Function *program, const char *name);
void check_program(Function *program);

/* gates.c: turn a checked program into one flat list of instructions. */
void build_gates(Function *program);

/* listing.c: write that list for one machine. */
typedef enum {
    MACHINE_IDEAL, MACHINE_IBM, MACHINE_IONQ, MACHINE_QUANTINUUM
} Machine;
void list_gates(Machine machine, FILE *out);

/* The list itself. A wire is one qbit or one bit. */
typedef struct Wire {
    const char *name;           /* NULL: the compiler added it */
    int constant;               /* for bits: 0 or 1 when known, or -1 */
    int wide;                   /* one for every lane */
    const void *owner;          /* the call whose variable gave the name */
} Wire;

typedef enum {
    GATE_SET0, GATE_TURN, GATE_FLIP, GATE_LOOK, GATE_PUTBIT,
    GATE_LABEL, GATE_JUMP, GATE_JUMP0
} GateKind;

typedef struct Gate {
    GateKind kind;
    Wire *to;                   /* GATE_PUTBIT, GATE_JUMP0: the bit to read */
    Wire **inputs;              /* TURN and FLIP only happen where these are */
    int input_count;            /* all 1; for LOOK, the one to look at */
    int label;                  /* GATE_LABEL, GATE_JUMP, GATE_JUMP0 */
    const char *angle;          /* GATE_TURN */
    int wide;                   /* happens in every lane */
    int line;                   /* where in the program it comes from */
    struct Gate *next;
} Gate;

extern Gate *gates;

#endif
