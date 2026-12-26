/* The tree the parser builds, and the passes that walk over it. */
#ifndef AST_H
#define AST_H

#include <stddef.h>
#include <stdio.h>

typedef struct { int line, column; } Pos;

/* A number in the program, and how it was typed: 42, 0x2a or 0b101010. */
typedef struct { long long value; const char *typed; } Number;

/* How wide something has to be, and the number that needs it. 0: no number. */
typedef struct { int bits; const char *typed; } Need;

typedef enum {
    TYPE_VOID, TYPE_BIT, TYPE_QBIT, TYPE_SIMD_BIT, TYPE_SIMD_QBIT, TYPE_INT,
    TYPE_QUNSIGNED
} Type;

/* A declared variable or parameter. */
typedef struct Var {
    const char *name;
    Pos pos;
    Type type;
    struct Wire *wire;          /* what it stands for, used by gates.c */
    int changes;                /* there is an = or a ++ for it somewhere */
    int changed_in;             /* the last statement with a ++ or -- of it, */
    int depth;                  /* and how many 'if's with a qbit are around it,
                                   both used by check.c */
    struct Var *next;           /* next parameter */
    struct Var *outer;          /* next variable in scope, used by check.c */
} Var;

typedef enum {
    EXPR_LITERAL, EXPR_NAME, EXPR_CALL,
    EXPR_NAND, EXPR_NOR,            /* ~~ and !! */
    EXPR_NOT, EXPR_AND, EXPR_OR,    /* !, && and || */
    EXPR_TURN, EXPR_LOOK,
    EXPR_ANY, EXPR_ALL,
    EXPR_WIDTH, EXPR_QFT,
    EXPR_STEP,                      /* ++ or --, 'left' is what it changes */
    EXPR_ADD, EXPR_SUB, EXPR_LEFT, EXPR_RIGHT,  /* + - << >>, on int */
    EXPR_MUL, EXPR_DIV, EXPR_REST,              /* * / %, on int */
    EXPR_EQUAL, EXPR_LESS, EXPR_GREATER         /* two ints, one bit */
} ExprKind;

typedef struct Expr {
    ExprKind kind;
    Pos pos;
    Type type;                  /* filled in by check.c */
    int loose;                  /* made of numbers only, so it becomes simd
                                   where that is needed; see check.c */
    int can_be;                 /* the types it can still become, or 0 */
    int in_lanes;               /* EXPR_CALL: run this one in every lane */
    long long value;            /* EXPR_LITERAL */
    const char *typed;          /* and how it was typed; NULL for true, false,
                                   and what the compiler added */
    int negated;                /* there is a - in front of it */
    struct Expr *next_literal;  /* see 'literals' */
    int beside_quantum;         /* EXPR_LITERAL: an int next to a qunsigned, that
                                   has to fit in one */
    int only_bit;               /* EXPR_LITERAL: true or false */
    int up, old;                /* EXPR_STEP: ++ or --? is its value the one
                                   from before, as in i++? */
    int is_statement;           /* EXPR_STEP: nobody wants its value */
    int has_rest;               /* EXPR_MUL: a % comes behind it */
    int from_right;             /* arithmetic on a qunsigned: the right side is
                                   the one that changes */
    int copied;                 /* EXPR_NAME: a ++ or -- in the same statement
                                   changes it, so keep what it is now */
    const char *name;           /* EXPR_NAME, EXPR_CALL */
    const char *angle;          /* EXPR_TURN, as it was typed: "45.0d" */
    Var *var;                   /* EXPR_NAME, filled in by check.c */
    struct Expr *next_name;     /* used by check.c */
    struct Function *function;  /* EXPR_CALL, filled in by check.c */
    struct Expr *left, *right;  /* operators; most others have only left */
    struct Expr *args;          /* EXPR_CALL */
    struct Expr *next;          /* next argument */
} Expr;

typedef enum {
    STMT_DECLARE, STMT_ASSIGN, STMT_STEP, STMT_EXPR, STMT_PUTBIT, STMT_PUTINT,
    STMT_PRINTF, STMT_RETURN, STMT_IF, STMT_WHILE, STMT_DO, STMT_FOR
} StmtKind;

typedef struct Stmt {
    StmtKind kind;
    Pos pos;
    Var *var;                   /* DECLARE */
    Expr *place;                /* ASSIGN: what gets the value */
    Expr *expr;                 /* all but PRINTF; NULL for 'return;' */
    struct Stmt *start, *step;  /* FOR */
    const char *format;         /* PRINTF */
    Expr *args;                 /* PRINTF */
    struct Stmt *body;          /* IF, WHILE, DO, FOR */
    struct Stmt *otherwise;     /* IF */
    int has_else;
    int is_last;                /* RETURN: at the very end of the function */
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
    int returns_early;          /* a 'return' is not at the end */
    enum { NEW, OPEN, DONE } visit; /* used by check.c to find recursion */
    int is_copy;                /* written for a bit or int, but it gets a qbit
                                   or qunsigned; see check.c */
    struct Function *original;  /* of a copy */
    unsigned long long asked;   /* which parameters of it are quantum: a bit */
    Pos asked_at;               /* for each, and the first call that did so */
    int busy;                   /* a copy is being made */
    struct Function *next;
} Function;

/* ast.c: all memory comes from one pool and is given back at the end. */
void *pool_alloc(size_t size);  /* zeroed; exits when memory runs out */
char *pool_string(const char *text, size_t length);
void pool_free(void);

Expr *new_expr(ExprKind kind, Pos pos);
extern Expr *literals;          /* all of them, the last one first */
Expr *new_operator(ExprKind kind, Pos pos, Expr *left, Expr *right);
Stmt *new_stmt(StmtKind kind, Pos pos);
Function *copy_function(const Function *f);

/* main.c: print "file:line:column: error: ..." and count it. */
#if defined(__GNUC__)
__attribute__((format(printf, 2, 3)))
#endif
void error_at(Pos pos, const char *format, ...);
extern int error_count;
extern int quiet;               /* do not print or count them now */
extern int uses_simd;           /* the word simd is in the program */
extern int uses_int;            /* and so is a number */
extern int uses_qunsigned;      /* or one in superposition */
extern Need int_need, qunsigned_need;   /* filled in by check.c */
void put_source_line(int number, FILE *out);

/* check.c: the rules a grammar does not express. */
int is_simd_type(Type type);
int is_quantum(Type type);
int is_number(Type type);
Function *find_function(Function *program, const char *name);
void check_program(Function *program);

/* gates.c: turn a checked program into one flat list of instructions. */
void build_gates(Function *program);

/* listing.c: write that list for one machine. */
typedef enum {
    MACHINE_IDEAL, MACHINE_IBM, MACHINE_IONQ, MACHINE_QUANTINUUM
} Machine;
void list_gates(Machine machine, FILE *out);

/* The list itself. A wire is one qbit, one bit or one int, or a row of qbits:
   one for every lane, or one for every digit of a qunsigned. */
enum { ONE, LANES, DIGITS };

typedef struct Wire {
    const char *name;           /* NULL: the compiler added it */
    int is_constant;            /* a bit or int that is always 'constant' */
    long long constant;
    int is_int;
    int changes;                /* it can get another value later */
    int wide;                   /* ONE, LANES or DIGITS */
    const void *owner;          /* the call whose variable gave the name */
    int cleans;                 /* used by gates.c to clean up after an 'if' */
} Wire;

typedef enum {
    GATE_SET0, GATE_SET, GATE_TURN, GATE_FLIP, GATE_LOOK, GATE_PUTBIT,
    GATE_ANY, GATE_ALL,         /* one bit from a simd bit or an int */
    GATE_LABEL, GATE_JUMP, GATE_JUMP0,
    GATE_QFT,
    GATE_QADD, GATE_QSUB,       /* + and - in place */
    GATE_QMUL, GATE_QUNMUL,     /* * a % n in place, and the way back */
    /* These have nothing to do with qbits. */
    GATE_ARG,                   /* a value from the command line */
    GATE_COPY,
    GATE_OPERATOR,              /* 'operator' says which one */
    GATE_WIDTH, GATE_PUTINT, GATE_PRINT
} GateKind;

typedef struct Gate {
    GateKind kind;
    Wire *to;                   /* GATE_PUTBIT, GATE_JUMP0: the bit to read */
    Wire **inputs;              /* TURN and FLIP only happen where these are */
    int input_count;            /* all 1; for the others, what they read. A
                                   wide input of one qbit means all lanes */
    int label;                  /* GATE_LABEL, GATE_JUMP, GATE_JUMP0 */
    const char *angle;          /* GATE_TURN */
    ExprKind operator;          /* GATE_OPERATOR */
    const char *format;         /* GATE_PRINT */
    int operands;               /* how many of the inputs are no condition */
    int wide;                   /* happens in every lane, or for every digit */
    int line;                   /* where in the program it comes from */
    int paired;                 /* FLIP: another one right after takes it back */
    int undoes;                 /* cleans up after an 'if' */
    struct Gate *next;
} Gate;

extern Gate *gates;

#endif
