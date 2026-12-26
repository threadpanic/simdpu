/* The rules a grammar does not express:
   - a variable is declared before it is used, and its name is used once
   - operators and turn work on qbits, putbit on a bit, and only look goes
     from a qbit to a bit
   - a call passes the right values
   - simd and plain qbits do not mix; a plain bit may stand for a simd bit,
     which then has the same bit in every lane
   - a function for plain values also takes simd ones, and then it runs in
     every lane
   - a function never calls itself, also not through other functions
   - 'return' is the last statement, and gives what the function promises
   - the program starts at 'void main()' */
#include "ast.h"

#include <string.h>

static Function *all;           /* the whole program */
static Function *current;       /* the function being checked */
static Var *scope;              /* visible variables, newest first */

static const char *const type_names[] = {
    [TYPE_VOID] = "nothing", [TYPE_BIT] = "a bit", [TYPE_QBIT] = "a qbit",
    [TYPE_SIMD_BIT] = "a simd bit", [TYPE_SIMD_QBIT] = "a simd qbit"
};

static int is_simd(Type type)
{
    return type == TYPE_SIMD_BIT || type == TYPE_SIMD_QBIT;
}

static Type simd_of(Type type)
{
    return type == TYPE_BIT ? TYPE_SIMD_BIT
         : type == TYPE_QBIT ? TYPE_SIMD_QBIT : type;
}

static Type plain_of(Type type)
{
    return type == TYPE_SIMD_BIT ? TYPE_BIT
         : type == TYPE_SIMD_QBIT ? TYPE_QBIT : type;
}

Function *find_function(Function *program, const char *name)
{
    for (Function *f = program; f; f = f->next)
        if (strcmp(f->name, name) == 0)
            return f;
    return NULL;
}

static Var *find_variable(const char *name)
{
    for (Var *v = scope; v; v = v->outer)
        if (strcmp(v->name, name) == 0)
            return v;
    return NULL;
}

static void declare(Var *var)
{
    if (find_variable(var->name))
        error_at(var->pos, "'%s' is already declared", var->name);
    var->outer = scope;
    scope = var;
}

static int find_type(Expr *expr, Type wanted);
static void check_expr(Expr *expr, Type wanted);

static void mixed(Pos pos)
{
    error_at(pos, "this mixes one qbit with simd qbits, and a qbit cannot be"
             " copied to every lane");
}

static void check_call(Expr *call)
{
    Expr *arg = call->args;
    const Expr *one_qbit = NULL;

    call->function = find_function(all, call->name);
    if (!call->function) {
        error_at(call->pos, "there is no function '%s'", call->name);
        return;
    }

    Call *edge = pool_alloc(sizeof *edge);
    edge->callee = call->function;
    edge->pos = call->pos;
    edge->next = current->calls;
    current->calls = edge;

    for (Var *p = call->function->params; p; p = p->next) {
        if (!arg) {
            error_at(call->pos, "'%s' also needs '%s'", call->name, p->name);
            return;
        }
        if (is_simd(p->type)) {
            check_expr(arg, p->type);
        } else if (find_type(arg, p->type)) {
            if (plain_of(arg->type) != p->type)
                error_at(arg->pos, "this is %s, but %s is needed here",
                         type_names[arg->type], type_names[p->type]);
            else if (is_simd(arg->type))
                call->in_lanes = 1;
            else if (p->type == TYPE_QBIT && !arg->loose)
                one_qbit = arg;
        }
        arg = arg->next;
    }
    if (arg)
        error_at(arg->pos, "'%s' does not take this many values", call->name);
    if (call->in_lanes && one_qbit)
        mixed(one_qbit->pos);
    call->type = call->in_lanes ? simd_of(call->function->type)
                                : call->function->type;
}

/* Fills in the type of 'expr'. 0 and 1 become what is wanted. Returns 0 when
   something was wrong already. */
static int find_type(Expr *expr, Type wanted)
{
    Expr *a = expr->left, *b = expr->right;

    switch (expr->kind) {
    case EXPR_LITERAL:
        expr->type = plain_of(wanted) == TYPE_BIT ? TYPE_BIT : TYPE_QBIT;
        expr->loose = 1;
        return 1;
    case EXPR_NAME:
        expr->var = find_variable(expr->name);
        if (!expr->var) {
            error_at(expr->pos, "'%s' is used but not declared", expr->name);
            return 0;
        }
        expr->type = expr->var->type;
        return 1;
    case EXPR_CALL:
        check_call(expr);
        return expr->function != NULL;
    default:                    /* they all take qbits */
        if (!find_type(a, TYPE_QBIT) || (b && !find_type(b, TYPE_QBIT)))
            return 0;
        for (Expr *side = a; side; side = side == a ? b : NULL)
            if (plain_of(side->type) != TYPE_QBIT) {
                error_at(side->pos, "this is %s, but a qbit is needed here",
                         type_names[side->type]);
                return 0;
            }
        if (b && !a->loose && !b->loose && a->type != b->type) {
            mixed(expr->pos);
            return 0;
        }
        expr->type = b && a->loose ? b->type : a->type;
        expr->loose = a->loose && (!b || b->loose);
        if (expr->kind == EXPR_LOOK)
            expr->type = is_simd(expr->type) ? TYPE_SIMD_BIT : TYPE_BIT;
        return 1;
    }
}

static void check_expr(Expr *expr, Type wanted)
{
    if (!find_type(expr, wanted) || expr->type == wanted)
        return;
    if (simd_of(expr->type) == wanted
        && (expr->loose || wanted == TYPE_SIMD_BIT))
        return;
    error_at(expr->pos, "this is %s, but %s is needed here",
             type_names[expr->type], type_names[wanted]);
}

/* 'last' says whether a return may stand at the end of this list. Returns 1
   when it does. */
static int check_statements(Stmt *stmt, int last)
{
    Var *block = scope;
    int returned = 0;

    for (; stmt; stmt = stmt->next) {
        switch (stmt->kind) {
        case STMT_DECLARE:
            check_expr(stmt->expr, stmt->var->type);
            declare(stmt->var);
            break;
        case STMT_EXPR:
            find_type(stmt->expr, TYPE_VOID);
            break;
        case STMT_PUTBIT:
            if (find_type(stmt->expr, TYPE_BIT)
                && plain_of(stmt->expr->type) != TYPE_BIT)
                error_at(stmt->expr->pos, "this is %s, but a bit is needed"
                         " here", type_names[stmt->expr->type]);
            break;
        case STMT_IF:           /* takes a qbit or a bit */
            if (find_type(stmt->expr, TYPE_BIT)
                && stmt->expr->type == TYPE_VOID)
                error_at(stmt->expr->pos, "this is nothing, but a qbit or a"
                         " bit is needed here");
            check_statements(stmt->body, 0);
            check_statements(stmt->otherwise, 0);
            break;
        case STMT_WATCH:
            check_expr(stmt->expr, TYPE_BIT);
            check_statements(stmt->body, 0);
            break;
        case STMT_DO:
            check_statements(stmt->body, 0);
            check_expr(stmt->expr, TYPE_BIT);
            break;
        case STMT_RETURN:
            if (stmt->next || !last)
                error_at(stmt->pos, "'return' must be the last statement of"
                         " the function");
            if (stmt->expr && current->type == TYPE_VOID)
                error_at(stmt->pos, "'%s' is void, so it cannot return a"
                         " value", current->name);
            else if (stmt->expr)
                check_expr(stmt->expr, current->type);
            else if (current->type != TYPE_VOID)
                error_at(stmt->pos, "'%s' must return %s", current->name,
                         type_names[current->type]);
            returned = 1;
            break;
        }
    }
    scope = block;
    return returned;
}

static void check_function(Function *f)
{
    current = f;
    scope = NULL;
    for (Var *p = f->params; p; p = p->next)
        declare(p);
    if (!check_statements(f->body, 1) && f->type != TYPE_VOID)
        error_at(f->end, "'%s' ends without returning %s", f->name,
                 type_names[f->type]);
}

/* Follow all calls from 'f'. A call to a function that is still open leads
   back to where we came from. */
static void check_recursion(Function *f)
{
    f->visit = OPEN;
    for (Call *call = f->calls; call; call = call->next) {
        if (call->callee->visit == OPEN)
            error_at(call->pos, "'%s' ends up calling itself, and recursion"
                     " is not allowed", call->callee->name);
        else if (call->callee->visit == NEW)
            check_recursion(call->callee);
    }
    f->visit = DONE;
}

void check_program(Function *program)
{
    Function *last = program, *start;

    all = program;
    for (Function *f = program; f; f = f->next) {
        if (find_function(program, f->name) != f)
            error_at(f->pos, "there are two functions called '%s'", f->name);
        check_function(f);
        last = f;
    }
    for (Function *f = program; f; f = f->next)
        if (f->visit == NEW)
            check_recursion(f);

    start = find_function(program, "main");
    if (!start)
        error_at(last->end, "a program needs a function called 'main'");
    else if (start->type != TYPE_VOID || start->params)
        error_at(start->pos, "this must be 'void main()'");
}
