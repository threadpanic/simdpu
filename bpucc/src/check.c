/* The rules a grammar does not express:
   - a variable is declared before it is used
   - a call passes the right number of values, and a bit is never an int. Only
     0 and 1 can be both, and what they are used for decides
   - a call to a void function is not used as a value
   - a function never calls itself, also not through other functions
   - a bit or int function always returns one, a void function never does
   - a plain value may stand for a simd one, which then is the same in every
     lane, but not the other way round
   - a function for plain values also takes simd ones, unless it has an 'if' or a
     loop: it can only go one way, and every lane may want another. It cannot
     use any or all either, because those are about all lanes together
   - an array is not a value. Only one place of it is, or all of it for a function
     that asks for an array of the same size
   - printf gets one value for every %b or %d in its text */
#include "ast.h"

#include <string.h>

static Function *all;           /* the whole program */
static Function *current;       /* the function being checked */
static Var *scope;              /* visible variables, innermost first */
static int variable_count;
static Var **last_variable;    /* where the next declared one is linked */
static Expr *names;             /* the variables read in this statement */
static int statement = 1;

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
    if (var->size && !current->first_array.line)
        current->first_array = var->pos;
    if (var->size && is_simd_type(var->type))
        error_at(var->pos, "there are no simd arrays yet, only 'bit' and"
                 " 'int' ones");
}

/* Call this behind all expressions that belong together. In a[i] = i++ the first
   i is read before the second one changes it. So whoever writes this down has
   to keep a copy. */
static void end_expressions(void)
{
    for (; names; names = names->next_name)
        names->copied = names->var->changed_in == statement;
    statement++;
}

int is_simd_type(Type type)
{
    return type == TYPE_SIMD || type == TYPE_SIMD_INT;
}

int is_int_type(Type type)
{
    return type == TYPE_INT || type == TYPE_SIMD_INT;
}

int reads(const Function *f)
{
    return f->kind == GETBIT || f->kind == GETINT;
}

static int is_question(const Function *f)
{
    return f->kind == ANY || f->kind == ALL;
}

/* any(n) and all(n) of a plain int are about its own bits. So in a function
   that runs in every lane, each lane gets its own answer. */
int asks_bits(const Expr *call)
{
    return is_question(call->function) && call->args
        && call->args->kind_of_value == IS_INT && !is_simd(call->args, 0);
}

static int has_plain_param(const Function *f)
{
    for (const Var *p = f->params; p; p = p->next)
        if (!is_simd_type(p->type))
            return 1;
    return 0;
}

int call_in_lanes(const Expr *call, int in_lanes)
{
    return in_lanes ? has_plain_param(call->function) || asks_bits(call)
                    : call->in_lanes;
}

int wants_simd(const Expr *call, const Var *param, int in_lanes)
{
    return call_in_lanes(call, in_lanes)
        || (is_simd_type(param->type) && !asks_bits(call));
}

int is_simd(const Expr *expr, int in_lanes)
{
    switch (expr->kind) {
    case EXPR_LITERAL:
        return 0;
    case EXPR_NAME:
        return in_lanes || (expr->var && is_simd_type(expr->var->type));
    case EXPR_INDEX:
        return 0;
    case EXPR_STEP:
        return is_simd(expr->left, in_lanes);
    case EXPR_CALL:
        return expr->function
            && (expr->reads_lanes || call_in_lanes(expr, in_lanes)
                || is_simd_type(expr->function->type));
    default:
        return is_simd(expr->left, in_lanes)
            || (expr->right && is_simd(expr->right, in_lanes));
    }
}

static void check_expr(Expr *expr);

static const char *name_of(Kind kind)
{
    return kind == IS_INT ? "int" : "bit";
}

/* This 0 or 1, or an expression made of those, turns out to be a 'kind'. */
static void settle(Expr *expr, Kind kind)
{
    if (kind == IS_INT)
        uses_int = 1;
    if (expr->kind_of_value != EITHER)
        return;
    expr->kind_of_value = kind;
    if (expr->left)
        settle(expr->left, kind);
    if (expr->right)
        settle(expr->right, kind);
}

/* Returns 0 after a complaint. */
static int need_kind(Expr *expr, Kind kind, const char *hint)
{
    settle(expr, kind);
    if (expr->kind_of_value == kind || expr->kind_of_value == UNKNOWN)
        return 1;
    error_at(expr->pos, "this is %s %s, but %s %s is needed here%s",
             kind == IS_INT ? "a" : "an", name_of(expr->kind_of_value),
             kind == IS_INT ? "an" : "a", name_of(kind), hint);
    return 0;
}

/* Check a value for something of this type. */
static void need_type(Expr *expr, Type type, const char *hint)
{
    Kind kind = is_int_type(type) ? IS_INT : IS_BIT;

    if (need_kind(expr, kind, hint) && !is_simd_type(type) && is_simd(expr, 0))
        error_at(expr->pos, "this is a simd %s, but one %s is needed here",
                 name_of(kind), name_of(kind));
}

/* A whole array, for a function that wants 'param'. */
static void check_array(Expr *arg, const Var *param)
{
    if (arg->kind == EXPR_NAME)
        arg->var = find_variable(arg->name);
    if (arg->kind != EXPR_NAME || !arg->var || arg->var->size != param->size
        || arg->var->type != param->type)
        error_at(arg->pos, "this has to be an array like %s %s[%lld]",
                 is_int_type(param->type) ? "int" : "bit", param->name,
                 param->size);
}

/* 'param' is the first one of the function, or NULL when it does not matter. */
static int check_args(Expr *args, const Var *param)
{
    int count = 0;
    for (; args; args = args->next, count++) {
        if (param && param->size)
            check_array(args, param);
        else
            check_expr(args);
        param = param ? param->next : NULL;
    }
    return count;
}

static void check_call(Expr *call)
{
    int given, wanted = 0;

    call->function = find_function(all, call->name);
    given = check_args(call->args, call->function ? call->function->params : NULL);
    if (!call->function) {
        error_at(call->pos, "there is no function '%s'", call->name);
        return;
    }
    if (call->function->type != TYPE_VOID)
        call->kind_of_value = is_int_type(call->function->type) ? IS_INT : IS_BIT;
    if (call->kind_of_value == IS_INT)
        uses_int = 1;
    Call *edge = pool_alloc(sizeof *edge);
    edge->callee = call->function;
    edge->pos = call->pos;
    edge->next = current->calls;
    current->calls = edge;

    Expr *arg = call->args;
    for (Var *p = call->function->params; p; p = p->next) {
        wanted++;
        if (arg && is_question(call->function))
            settle(arg, IS_BIT);        /* it takes both, but 0 is a bit */
        else if (arg && !p->size)
            need_kind(arg, is_int_type(p->type) ? IS_INT : IS_BIT, "");
        if (arg && !p->size && !is_simd_type(p->type) && is_simd(arg, 0))
            call->in_lanes = edge->in_lanes = 1;
        arg = arg ? arg->next : NULL;
    }
    if (is_question(call->function) && !asks_bits(call)) {
        uses_simd = 1;
        if (!current->first_question.line)
            current->first_question = call->pos;
    }
    if (given != wanted)
        error_at(call->pos, "'%s' takes %d value%s, but gets %d",
                 call->name, wanted, wanted == 1 ? "" : "s", given);
}

/* Both sides of ~~, !!, && and || are of the same kind. */
static void check_same_kind(Expr *expr)
{
    Expr *a = expr->left, *b = expr->right;

    settle(a, b->kind_of_value);
    settle(b, a->kind_of_value);
    expr->kind_of_value = a->kind_of_value;
    if (a->kind_of_value == b->kind_of_value)
        return;
    expr->kind_of_value = UNKNOWN;
    if (a->kind_of_value != UNKNOWN && b->kind_of_value != UNKNOWN)
        error_at(expr->pos, "one side is a bit and the other is an int");
}

/* Check the name in front of a value, a = or a ++. Returns its variable. */
static Var *check_place(const char *name, Pos pos, Expr *index)
{
    Var *var = find_variable(name);

    if (index) {
        check_expr(index);
        need_type(index, TYPE_INT, "");
    }
    if (!var)
        error_at(pos, "'%s' is used but not declared", name);
    else if (var->size && !index)
        error_at(pos, "'%s' is an array, so say which place: %s[0]", name, name);
    else if (!var->size && index)
        error_at(pos, "'%s' is not an array", name);
    else
        return var;
    return NULL;
}

/* Check an expression that is used as a value. */
static void check_expr(Expr *expr)
{
    switch (expr->kind) {
    case EXPR_LITERAL:
        if (expr->kind_of_value == UNKNOWN)
            expr->kind_of_value = expr->value == 0 || expr->value == 1
                                ? EITHER : IS_INT;
        if (expr->kind_of_value == IS_INT)
            uses_int = 1;
        break;
    case EXPR_NAME:
    case EXPR_INDEX:
        expr->var = check_place(expr->name, expr->pos, expr->left);
        if (!expr->var)
            break;
        expr->kind_of_value = is_int_type(expr->var->type) ? IS_INT : IS_BIT;
        if (expr->kind == EXPR_NAME) {
            expr->next_name = names;
            names = expr;
        }
        break;
    case EXPR_STEP:
        check_expr(expr->left);
        if (need_kind(expr->left, IS_INT, "") && expr->left->var)
            expr->left->var->changed_in = statement;
        expr->kind_of_value = IS_INT;
        break;
    case EXPR_NOT:
        check_expr(expr->left);
        expr->kind_of_value = expr->left->kind_of_value;
        break;
    case EXPR_NAND:
    case EXPR_NOR:
    case EXPR_AND:
    case EXPR_OR:
        check_expr(expr->left);
        check_expr(expr->right);
        check_same_kind(expr);
        break;
    case EXPR_ADD:
    case EXPR_SUB:
    case EXPR_LEFT:
    case EXPR_RIGHT:
    case EXPR_MUL:
    case EXPR_DIV:
    case EXPR_REST:
    case EXPR_EQUAL:
    case EXPR_LESS:
    case EXPR_GREATER:
        check_expr(expr->left);
        check_expr(expr->right);
        if (need_kind(expr->left, IS_INT, ""))
            need_kind(expr->right, IS_INT, "");
        expr->kind_of_value = expr->kind < EXPR_EQUAL ? IS_INT : IS_BIT;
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
    assign->var = check_place(assign->name, assign->pos, assign->index);
    check_expr(assign->value);
    if (assign->var)
        need_type(assign->value, assign->var->type, "");
}

static void check_printf(Stmt *stmt)
{
    int given = check_args(stmt->args, NULL), wanted = 0;

    for (Expr *arg = stmt->args; arg; arg = arg->next)
        settle(arg, IS_BIT);
    for (const char *s = stmt->format; *s; s++) {
        if (*s != '%')
            continue;
        s++;
        if (*s == 'b' || *s == 'd') {
            wanted++;
        } else if (*s != '%') {
            error_at(stmt->pos, "printf only knows %%d for a number, %%b for"
                     " bits, and %%%%");
            return;
        }
    }
    if (given != wanted)
        error_at(stmt->pos, "printf wants %d value%s here, but gets %d",
                 wanted, wanted == 1 ? "" : "s", given);
}

static void check_choice(Expr *condition, Pos pos)
{
    check_expr(condition);
    need_type(condition, TYPE_BIT, ", like any(n) or n != 0");
    end_expressions();
    if (!current->first_choice.line)
        current->first_choice = pos;
}

static int is_true(const Expr *expr)
{
    return expr->kind == EXPR_LITERAL && expr->value == 1;
}

/* The values come first: in 'bit a = a;' the right-hand a is an outer one. */
static void check_declare(Stmt *stmt, Var *block)
{
    Assign *assign = stmt->assign;
    Var *var = pool_alloc(sizeof *var);
    long long count = 0;

    for (Expr *value = assign->value; value; value = value->next) {
        check_expr(value);
        need_type(value, stmt->type, "");
        if (++count == assign->size + 1 && assign->size)
            error_at(value->pos, "'%s' has only %lld place%s", assign->name,
                     assign->size, assign->size == 1 ? "" : "s");
    }
    var->type = stmt->type;
    var->size = assign->size;
    var->name = assign->name;
    var->pos = assign->pos;
    declare(var, block);
    assign->var = var;
}

/* Check a list of statements. Returns 1 when the program can get past its
   end, and 0 when it always returns or loops forever first. */
static int check_statements(Stmt *stmt, Var *block)
{
    int goes_on = 1;

    for (; stmt; stmt = stmt->next) {
        int past = 1, past_else = 1;
        switch (stmt->kind) {
        case STMT_DECLARE:
            check_declare(stmt, block);
            break;
        case STMT_ASSIGN:
            check_assign(stmt->assign);
            break;
        case STMT_CALL:
            check_call(stmt->expr);
            break;
        case STMT_RETURN:
            if (stmt->expr)
                check_expr(stmt->expr);
            if (stmt->expr && current->type == TYPE_VOID)
                error_at(stmt->pos, "'%s' is void, so it cannot return a value",
                         current->name);
            else if (stmt->expr)
                need_type(stmt->expr, current->type, "");
            else if (current->type != TYPE_VOID)
                error_at(stmt->pos, "'%s' must return %s", current->name,
                         is_int_type(current->type) ? "an int" : "a bit");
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
        case STMT_FOR: {
            Var *outside = scope;
            if (stmt->start->kind == STMT_DECLARE)
                check_declare(stmt->start, outside);
            else
                check_statements(stmt->start, scope);
            end_expressions();
            check_choice(stmt->expr, stmt->pos);
            check_statements(stmt->body, scope);
            check_statements(stmt->step, scope);
            scope = outside;
            past = !is_true(stmt->expr);
            break;
        }
        case STMT_STEP:
            check_expr(stmt->expr);
            break;
        case STMT_PRINTF:
            check_printf(stmt);
            break;
        }
        end_expressions();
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
        error_at(f->end, "'%s' can end here without returning %s", f->name,
                 is_int_type(f->type) ? "an int" : "a bit");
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
    else if (f->first_question.line)
        error_at(pos, "'%s' asks all lanes together on line %d, so it cannot"
                 " run in every lane", f->name, f->first_question.line);
    else if (f->first_array.line)
        error_at(pos, "'%s' has an array on line %d, so it cannot run in every"
                 " lane", f->name, f->first_array.line);
    for (Call *call = f->calls; call; call = call->next)
        if (has_plain_param(call->callee))
            mark_lanes(call->callee, pos);
}

/* How many bits does this number need? 42 is an amount, and an int also has a bit
   for the sign. 0x2a and 0b101010 say themselves which bits they want. */
static int bits_needed(const Expr *number)
{
    unsigned long long value = (unsigned long long)number->value;
    int is_amount = number->typed[1] != 'x' && number->typed[1] != 'b';
    int bits = 0;

    if (is_amount && number->negated && value)
        value--;                /* -128 is as wide as 127 */
    for (; value; value >>= 1)
        bits++;
    bits += is_amount;
    return bits ? bits : 1;
}

/* The width is chosen when the program runs, so all we can do here is to find out
   which number needs the most. */
static void make_room(const Expr *number)
{
    int bits = bits_needed(number);

    if (bits > 64)
        error_at(number->pos, "%s does not fit in an int, which has at most 64"
                 " bits", number->typed);
    else if (bits >= int_need.bits) {
        char *typed = pool_alloc(strlen(number->typed) + 2);
        *typed = '-';
        strcpy(typed + number->negated, number->typed);
        int_need = (Need){ bits, typed };
    }
}

void check_program(Function *program)
{
    static Var bit_to_put = { .name = "b", .type = TYPE_BIT };
    static Var int_to_put = { .name = "n", .type = TYPE_INT };
    static Var lanes_to_ask = { .name = "a", .type = TYPE_SIMD };
    static Function all_lanes = {
        .kind = ALL, .type = TYPE_BIT, .name = "all", .params = &lanes_to_ask
    };
    static Function any_lane = {
        .kind = ANY, .type = TYPE_BIT, .name = "any", .params = &lanes_to_ask,
        .next = &all_lanes
    };
    static Function putbit = {
        .kind = PUTBIT, .type = TYPE_VOID, .name = "putbit",
        .params = &bit_to_put, .next = &any_lane
    };
    static Function putint = {
        .kind = PUTINT, .type = TYPE_VOID, .name = "putint",
        .params = &int_to_put, .next = &putbit
    };
    static Function getint = {
        .kind = GETINT, .type = TYPE_INT, .name = "getint", .next = &putint
    };
    static Function getbit = {
        .kind = GETBIT, .type = TYPE_BIT, .name = "getbit", .next = &getint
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
    for (const Expr *number = literals; number; number = number->next_literal)
        if (number->typed && number->kind_of_value == IS_INT)
            make_room(number);

    Function *start = find_function(program, "main");
    if (!start)
        error_at(last->end, "a program needs a function called 'main'");
    else if (start->type != TYPE_BIT && start->type != TYPE_VOID)
        error_at(start->pos, "'main' returns one bit or nothing: write"
                 " 'bit main' or 'void main'");
    for (Var *p = start ? start->params : NULL; p; p = p->next)
        if (is_simd_type(p->type))
            error_at(p->pos, "'main' takes no simd, only a plain bit or int");
        else if (p->size)
            error_at(p->pos, "'main' takes no array, only a plain bit or int");
}
