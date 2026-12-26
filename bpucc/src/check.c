/* The rules a grammar does not express:
   - a variable is declared before it is used
   - a call passes the right number of bits
   - a call to a void function is not used as a value
   - a function never calls itself, also not through other functions
   - a bit function always returns a bit, a void function never does
   - a plain bit may stand for a simd bit, which then has the same bit in every
     lane, but not the other way round
   - a function for plain bits also takes simd bits, unless it has an 'if' or a
     loop: it can only go one way, and every lane may want another
   - printf gets one bit for every %b or %d in its text */
#include "ast.h"

#include <string.h>

static Function *all;           /* the whole program */
static Function *current;       /* the function being checked */
static Var *scope;              /* visible variables, innermost first */
static int variable_count;
static Var **last_variable;    /* where the next declared one is linked */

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

/* 'block' is the scope as it was when the current block opened. */
static void declare(Var *var, Var *block)
{
    for (Var *v = scope; v != block; v = v->outer)
        if (strcmp(v->name, var->name) == 0) {
            error_at(var->pos, "'%s' is already declared in this block",
                     var->name);
            break;
        }
    var->number = ++variable_count;
    *last_variable = var;
    last_variable = &var->listed;
    var->outer = scope;
    scope = var;
}

static int has_plain_param(const Function *f)
{
    for (const Var *p = f->params; p; p = p->next)
        if (p->type == TYPE_BIT)
            return 1;
    return 0;
}

int call_in_lanes(const Expr *call, int in_lanes)
{
    return in_lanes ? has_plain_param(call->function) : call->in_lanes;
}

int is_simd(const Expr *expr, int in_lanes)
{
    switch (expr->kind) {
    case EXPR_LITERAL:
        return 0;
    case EXPR_NAME:
        return in_lanes || (expr->var && expr->var->type == TYPE_SIMD);
    case EXPR_CALL:
        return expr->function
            && (expr->reads_lanes || call_in_lanes(expr, in_lanes)
                || expr->function->type == TYPE_SIMD);
    default:
        return is_simd(expr->left, in_lanes)
            || (expr->right && is_simd(expr->right, in_lanes));
    }
}

static void check_expr(Expr *expr);

/* Check a value where only a plain bit will do. */
static void check_plain(Expr *expr)
{
    check_expr(expr);
    if (is_simd(expr, 0))
        error_at(expr->pos, "this is a simd bit, but one bit is needed here");
}

static int check_args(Expr *args)
{
    int count = 0;
    for (; args; args = args->next, count++)
        check_expr(args);
    return count;
}

static void check_call(Expr *call)
{
    int given = check_args(call->args), wanted = 0;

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

    Expr *arg = call->args;
    for (Var *p = call->function->params; p; p = p->next) {
        wanted++;
        if (arg && p->type == TYPE_BIT && is_simd(arg, 0))
            call->in_lanes = edge->in_lanes = 1;
        arg = arg ? arg->next : NULL;
    }
    if (given != wanted)
        error_at(call->pos, "'%s' takes %d bit%s, but gets %d",
                 call->name, wanted, wanted == 1 ? "" : "s", given);
}

/* Check an expression that is used as a value. */
static void check_expr(Expr *expr)
{
    switch (expr->kind) {
    case EXPR_LITERAL:
        break;
    case EXPR_NAME:
        expr->var = find_variable(expr->name);
        if (!expr->var)
            error_at(expr->pos, "'%s' is used but not declared", expr->name);
        break;
    case EXPR_NOT:
        check_expr(expr->left);
        break;
    case EXPR_NAND:
    case EXPR_NOR:
    case EXPR_AND:
    case EXPR_OR:
        check_expr(expr->left);
        check_expr(expr->right);
        break;
    case EXPR_CALL:
        check_call(expr);
        if (expr->function && expr->function->type == TYPE_VOID)
            error_at(expr->pos, "'%s' returns nothing, so it has no value",
                     expr->name);
        break;
    }
}

static void check_assign(Assign *assign)
{
    check_expr(assign->value);
    assign->var = find_variable(assign->name);
    if (!assign->var)
        error_at(assign->pos, "'%s' is used but not declared", assign->name);
    else if (assign->var->type == TYPE_BIT && is_simd(assign->value, 0))
        error_at(assign->value->pos, "this is a simd bit, but '%s' is one bit",
                 assign->name);
}

static void check_printf(Stmt *stmt)
{
    int given = check_args(stmt->args), wanted = 0;

    for (const char *s = stmt->format; *s; s++) {
        if (*s != '%')
            continue;
        s++;
        if (*s == 'b' || *s == 'd') {
            wanted++;
        } else if (*s != '%') {
            error_at(stmt->pos,
                     "printf only knows %%b and %%d for a bit, and %%%%");
            return;
        }
    }
    if (given != wanted)
        error_at(stmt->pos, "printf wants %d bit%s here, but gets %d",
                 wanted, wanted == 1 ? "" : "s", given);
}

static void check_choice(Expr *condition, Pos pos)
{
    check_plain(condition);
    if (!current->first_choice.line)
        current->first_choice = pos;
}

static int is_true(const Expr *expr)
{
    return expr->kind == EXPR_LITERAL && expr->value == 1;
}

/* Check a list of statements. Returns 1 when the program can get past its
   end, and 0 when it always returns or loops forever first. */
static int check_statements(Stmt *stmt, Var *block)
{
    int goes_on = 1;

    for (; stmt; stmt = stmt->next) {
        int past = 1, past_else = 1;
        switch (stmt->kind) {
        case STMT_DECLARE: {
            /* The value comes first: in 'bit a = a;' the right-hand a is
               an outer one. */
            Var *var = pool_alloc(sizeof *var);
            if (stmt->type == TYPE_BIT)
                check_plain(stmt->assign->value);
            else
                check_expr(stmt->assign->value);
            var->type = stmt->type;
            var->name = stmt->assign->name;
            var->pos = stmt->assign->pos;
            declare(var, block);
            stmt->assign->var = var;
            break;
        }
        case STMT_ASSIGN:
            check_assign(stmt->assign);
            break;
        case STMT_CALL:
            check_call(stmt->expr);
            break;
        case STMT_RETURN:
            if (stmt->expr && current->type == TYPE_BIT)
                check_plain(stmt->expr);
            else if (stmt->expr)
                check_expr(stmt->expr);
            if (stmt->expr && current->type == TYPE_VOID)
                error_at(stmt->pos, "'%s' is void, so it cannot return a bit",
                         current->name);
            if (!stmt->expr && current->type != TYPE_VOID)
                error_at(stmt->pos, "'%s' must return a bit", current->name);
            past = 0;
            break;
        case STMT_IF:
            check_choice(stmt->expr, stmt->pos);
            past = check_statements(stmt->body, scope);
            past_else = check_statements(stmt->otherwise, scope);
            past = past || past_else;
            break;
        case STMT_WHILE:
            check_choice(stmt->expr, stmt->pos);
            check_statements(stmt->body, scope);
            past = !is_true(stmt->expr);
            break;
        case STMT_DO:
            past = check_statements(stmt->body, scope);
            check_choice(stmt->expr, stmt->pos);
            past = past && !is_true(stmt->expr);
            break;
        case STMT_PRINTF:
            check_printf(stmt);
            break;
        }
        goes_on = goes_on && past;
    }
    scope = block;
    return goes_on;
}

static void check_function(Function *f)
{
    current = f;
    scope = NULL;
    last_variable = &f->variables;
    for (Var *p = f->params; p; p = p->next)
        declare(p, NULL);
    /* As in C, the parameters belong to the outermost block. */
    if (check_statements(f->body, NULL) && f->type != TYPE_VOID)
        error_at(f->end, "'%s' can end here without returning a bit",
                 f->name);
}

/* Follow all calls from 'f'. A call to a function that is still open leads
   back to where we came from. */
static void check_recursion(Function *f)
{
    f->visit = OPEN;
    for (Call *call = f->calls; call; call = call->next) {
        if (call->callee == f)
            error_at(call->pos, "'%s' calls itself, and recursion is not"
                     " allowed", f->name);
        else if (call->callee->visit == OPEN)
            error_at(call->pos, "'%s' calls itself through '%s', and"
                     " recursion is not allowed", call->callee->name, f->name);
        else if (call->callee->visit == NEW)
            check_recursion(call->callee);
    }
    f->visit = DONE;
}

/* 'f' runs in every lane, and so does all that it calls. */
static void mark_lanes(Function *f, Pos pos)
{
    if (f->lanes_too)
        return;
    f->lanes_too = 1;
    if (f->first_choice.line)
        error_at(pos, "'%s' has an 'if' or a loop on line %d, so it cannot run"
                 " in every lane", f->name, f->first_choice.line);
    for (Call *call = f->calls; call; call = call->next)
        if (has_plain_param(call->callee))
            mark_lanes(call->callee, pos);
}

void check_program(Function *program)
{
    static Var bit_to_put = { .name = "b", .type = TYPE_BIT };
    static Function putbit = {
        .kind = PUTBIT, .type = TYPE_VOID, .name = "putbit",
        .params = &bit_to_put
    };
    static Function getbit = {
        .kind = GETBIT, .type = TYPE_BIT, .name = "getbit", .next = &putbit
    };
    Function *last = program;

    for (Function *f = program; f; f = f->next) {
        Function *first = find_function(program, f->name);
        if (first != f)
            error_at(f->pos, "there are two functions called '%s'", f->name);
        else if (find_function(&getbit, f->name))
            error_at(f->pos, "'%s' is built in already", f->name);
        last = f;
    }

    last->next = &getbit;
    all = program;
    for (Function *f = program; f != &getbit; f = f->next)
        check_function(f);
    for (Function *f = program; f != &getbit; f = f->next)
        if (f->visit == NEW)
            check_recursion(f);
    for (Function *f = program; f != &getbit; f = f->next)
        for (Call *call = f->calls; call; call = call->next)
            if (call->in_lanes)
                mark_lanes(call->callee, call->pos);
    last->next = NULL;

    Function *start = find_function(program, "main");
    if (!start)
        error_at(last->end, "a program needs a function called 'main'");
    else if (start->type == TYPE_SIMD)
        error_at(start->pos, "'main' returns one bit, not a simd bit");
    for (Var *p = start ? start->params : NULL; p; p = p->next)
        if (p->type == TYPE_SIMD)
            error_at(p->pos, "'main' only takes plain bits");
}
