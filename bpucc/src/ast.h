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
    TYPE_VOID, TYPE_BIT, TYPE_SIMD, TYPE_INT, TYPE_SIMD_INT
} Type;

/* A declared variable or parameter. The number keeps two variables with
   the same name apart in the generated C. */
typedef struct Var {
    const char *name;
    Pos pos;
    Type type;
    long long size;             /* of an array; 0 for anything else */
    int number;
    int changed_in;             /* the last statement with a ++ or -- of it,
                                   used by check.c */
    struct Var *next;           /* next parameter */
    struct Var *outer;          /* next variable in scope, used by check.c */
    struct Var *listed;         /* next variable of the same function */
} Var;

/* What an instruction reads: a constant, a variable, or an added place. */
typedef struct {
    const Var *var;             /* NULL: not a variable */
    int place;                  /* 0: not an added place */
    long long constant;
} Operand;

typedef enum {
    EXPR_LITERAL, EXPR_NAME, EXPR_CALL,
    EXPR_INDEX,                     /* a[left] */
    EXPR_STEP,                      /* ++ or --, 'left' is what it changes */
    EXPR_NAND, EXPR_NOR,            /* ~~ and !! */
    EXPR_NOT, EXPR_AND, EXPR_OR,    /* !, && and || */
    EXPR_ADD, EXPR_SUB, EXPR_LEFT, EXPR_RIGHT,  /* + - << >>, on int */
    EXPR_MUL, EXPR_DIV, EXPR_REST,              /* * / %, on int */
    EXPR_EQUAL, EXPR_LESS, EXPR_GREATER         /* two ints, one bit */
} ExprKind;

/* EITHER is a 0 or 1 that can still become both. */
typedef enum { UNKNOWN, IS_BIT, IS_INT, EITHER } Kind;

typedef struct Expr {
    ExprKind kind;
    Pos pos;
    long long value;            /* EXPR_LITERAL */
    const char *typed;          /* and how it was typed; NULL for true, false,
                                   and what the compiler added */
    int negated;                /* there is a - in front of it */
    struct Expr *next_literal;  /* see 'literals' */
    Kind kind_of_value;         /* a bit or an int? filled in by check.c */
    int in_lanes;               /* EXPR_CALL: run this one in every lane */
    int reads_lanes;            /* EXPR_CALL: a getbit() or getint() for every
                                   lane */
    int up, old;                /* EXPR_STEP: ++ or --? is its value the one
                                   from before, as in i++? */
    int copied;                 /* EXPR_NAME: a ++ or -- in the same statement
                                   changes it, so keep what it is now */
    const char *name;           /* EXPR_NAME, EXPR_CALL, EXPR_INDEX */
    Var *var;                   /* EXPR_NAME, EXPR_INDEX, filled in by check.c */
    struct Expr *next_name;     /* used by check.c */
    struct Function *function;  /* EXPR_CALL, filled in by check.c */
    struct Expr *left, *right;  /* all operators; EXPR_NOT has only left */
    struct Expr *args;          /* EXPR_CALL */
    struct Expr *next;          /* next argument */
    Operand operand;            /* an argument's value, used by listing.c */
} Expr;

typedef struct {
    const char *name;
    Pos pos;
    Expr *index;                /* a[index] = value, or NULL */
    Expr *value;                /* for a new array all of them, linked */
    long long size;             /* of a new array, or 0 */
    Var *var;                   /* filled in by check.c */
} Assign;

typedef enum {
    STMT_DECLARE, STMT_ASSIGN, STMT_CALL, STMT_RETURN,
    STMT_IF, STMT_WHILE, STMT_DO, STMT_FOR, STMT_STEP, STMT_PRINTF
} StmtKind;

typedef struct Stmt {
    StmtKind kind;
    Pos pos;
    Type type;                  /* DECLARE */
    Assign *assign;             /* DECLARE, ASSIGN */
    Expr *expr;                 /* CALL, STEP, RETURN (or NULL), conditions */
    struct Stmt *start, *step;  /* FOR */
    struct Stmt *body;          /* IF, WHILE, DO, FOR */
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

typedef enum {
    USER_FUNCTION, GETBIT, PUTBIT, GETINT, PUTINT, ANY, ALL
} FunctionKind;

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
    Pos first_question;         /* its first any or all, or line 0 */
    Pos first_array;            /* its first array, or line 0 */
    enum { NEW, OPEN, DONE } visit; /* used by check.c to find recursion */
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

/* main.c: print "file:line:column: error: ..." and count it. */
#if defined(__GNUC__)
__attribute__((format(printf, 2, 3)))
#endif
void error_at(Pos pos, const char *format, ...);
extern int error_count;
extern int uses_simd;           /* the word simd is in the program */
extern int uses_int;            /* and so is a number */
extern Need int_need;           /* filled in by check.c */
void put_source_line(int number, FILE *out);

/* check.c: the rules a grammar does not express. */
Function *find_function(Function *program, const char *name);
void check_program(Function *program);

/* A function for plain values also takes simd values, and then it runs in every
   lane: all values in it are simd. emit.c and listing.c write such a function
   once more for that. 'in_lanes' says whether we are inside such a copy. */
int call_in_lanes(const Expr *call, int in_lanes);  /* calls it such a copy? */
int is_simd(const Expr *expr, int in_lanes);        /* is its value simd? */
int wants_simd(const Expr *call, const Var *param, int in_lanes);
int is_simd_type(Type type);
int is_int_type(Type type);
int reads(const Function *f);       /* getbit or getint */
int asks_bits(const Expr *call);    /* an any or all about the bits of an int */

/* emit.c: write a checked program as C, for one of four machines. They differ
   in the operators they have as an instruction: only nand, only nor, the three
   of not/and/or, or all five. The others are built from those. */
typedef enum { MACHINE_NAND, MACHINE_NOR, MACHINE_BOOL, MACHINE_ALL } Machine;
void emit_program(Function *program, Machine machine, FILE *out);

/* listing.c: write it as a list of simple instructions, to read. */
void list_program(Function *program, Machine machine, FILE *out);

#endif
