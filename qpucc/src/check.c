/* The rules a grammar does not express:
   - a variable is declared before it is used
   - turn works on qbits, putbit on a bit, and only look goes from a qbit to a
     bit
   - an operator works on two of the same kind. A bit next to a qbit first
     becomes a fresh qbit; the other way round would be a look
   - a new qbit may start as a bit too: 'qbit r = b;'
   - a bit is never an int. Only 0 and 1 can be both, and what they are used for
     decides
   - a call passes the right values
   - simd and plain qbits do not mix; a plain bit may stand for a simd bit,
     which then has the same bit in every lane
   - a function for plain values also takes simd ones, and then it runs in
     every lane
   - any and all make one of all lanes, a bit of bits and a qbit of qbits. Of an
     int they ask its own bits
   - '=' gives a bit or an int any new value. A qbit or qunsigned must not
     forget what it was, so there the new value has to be made of the old one, in
     a way that can be taken back
   - what an 'if' with a qbit decides cannot be a bit or an int
   - a function for bits and ints also takes qbits and qunsigneds, see
     quantum_copy
   - a function never calls itself, also not through other functions
   - a function that promises a value always returns one
   - printf gets one value for every %b or %d in its text
   - the program starts at 'void main' */
#include "ast.h"

#include <string.h>

static Function *all;           /* the whole program */
static Function *current;       /* the function being checked */
static Var *scope;              /* visible variables, newest first */
static int qbit_ifs;            /* how many 'if's with a qbit we are inside of */
static Expr *names;             /* the bits and ints read in this statement */
static int statement = 1;

static const char *const type_names[] = {
    [TYPE_VOID] = "nothing", [TYPE_BIT] = "a bit", [TYPE_QBIT] = "a qbit",
    [TYPE_SIMD_BIT] = "a simd bit", [TYPE_SIMD_QBIT] = "a simd qbit",
    [TYPE_INT] = "an int", [TYPE_QUNSIGNED] = "a qunsigned"
};

int is_simd_type(Type type)
{
    return type == TYPE_SIMD_BIT || type == TYPE_SIMD_QBIT;
}

int is_quantum(Type type)
{
    return type == TYPE_QBIT || type == TYPE_SIMD_QBIT
        || type == TYPE_QUNSIGNED;
}

int is_number(Type type)
{
    return type == TYPE_INT || type == TYPE_QUNSIGNED;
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

/* The same, but nobody looked yet. */
static Type quantum_of(Type type)
{
    return type == TYPE_BIT ? TYPE_QBIT
         : type == TYPE_SIMD_BIT ? TYPE_SIMD_QBIT
         : type == TYPE_INT ? TYPE_QUNSIGNED : type;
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

/* 'block' is the scope as it was when the current block opened. */
static void declare(Var *var, Var *block)
{
    for (Var *v = scope; v != block; v = v->outer)
        if (strcmp(v->name, var->name) == 0) {
            error_at(var->pos, "'%s' is already declared in this block",
                     var->name);
            break;
        }
    var->depth = qbit_ifs;
    var->outer = scope;
    scope = var;
}

/* Call this behind all expressions that belong together. In i + i++ the first i
   is read before the second one changes it. So whoever writes this down has to
   keep a copy. */
static void end_expressions(void)
{
    for (; names; names = names->next_name)
        names->copied = names->var->changed_in == statement;
    statement++;
}

static int find_type(Expr *expr);
static void check_expr(Expr *expr, Type wanted);

static void mixed(Pos pos)
{
    error_at(pos, "this mixes one qbit with simd qbits, and a qbit cannot be"
             " copied to every lane");
}

/* A number, or an expression made of numbers, can still become a few types.
   What it is used for decides: this one, or else the simplest. */
static void settle(Expr *expr, Type wanted)
{
    static const Type simplest[] = {
        TYPE_BIT, TYPE_INT, TYPE_QBIT, TYPE_QUNSIGNED
    };

    if (!expr->can_be)
        return;
    wanted = plain_of(wanted);
    for (int i = 0; !(expr->can_be & 1 << wanted); i++)
        wanted = simplest[i];
    if (wanted == TYPE_INT)
        uses_int = 1;
    expr->can_be = 0;
    expr->type = wanted;
    if (expr->left)
        settle(expr->left, wanted);
    if (expr->right)
        settle(expr->right, wanted);
}

static int needed(const Expr *expr, const char *what, const char *hint)
{
    error_at(expr->pos, "this is %s, but %s is needed here%s",
             type_names[expr->type], what, hint);
    return 0;
}

static int need_type(Expr *expr, Type wanted)
{
    settle(expr, wanted);
    if (expr->type == wanted
        || (simd_of(expr->type) == wanted
            && (expr->loose || wanted == TYPE_SIMD_BIT)))
        return 1;
    return needed(expr, type_names[wanted], "");
}

static int need_number(Expr *expr)
{
    settle(expr, TYPE_INT);
    return is_number(expr->type) || needed(expr, "an int", "");
}

/* Something for a bit or an int turns out to be a qbit or qunsigned. In a
   function that is written out once more it can become one too. */
static int again;               /* that happened, so check it once more */

static int make_quantum(Type *type)
{
    if (!current->is_copy)
        return 0;
    again = 1;
    *type = quantum_of(*type);
    return 1;
}

static Function *quantum_copy(Function *f, unsigned long long asked, Pos pos);
static void check_function(Function *f);

static void check_call(Expr *call)
{
    Expr *arg = call->args;
    const Expr *one_qbit = NULL;
    unsigned long long asked = 0, bit = 1;

    call->in_lanes = 0;
    call->type = TYPE_VOID;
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
        if (is_simd_type(p->type)) {
            check_expr(arg, p->type);
        } else if (find_type(arg)) {
            Type plain;
            settle(arg, p->type);
            plain = plain_of(arg->type);
            if (plain != p->type && plain == quantum_of(p->type) && bit)
                asked |= bit;
            else if (plain != p->type)
                needed(arg, type_names[p->type], "");
            if (is_simd_type(arg->type))
                call->in_lanes = 1;
            else if (plain == TYPE_QBIT && !arg->loose)
                one_qbit = arg;
        }
        arg = arg->next;
        bit <<= 1;
    }
    if (arg)
        error_at(arg->pos, "'%s' does not take this many values", call->name);
    if (call->in_lanes && one_qbit)
        mixed(one_qbit->pos);
    if (asked)
        call->function = quantum_copy(call->function, asked, call->pos);
    if (!call->function)
        return;
    call->type = call->in_lanes ? simd_of(call->function->type)
                                : call->function->type;
}

/* Two values for ~~, !!, && or ||. */
static int find_type_of_both(Expr *expr)
{
    Expr *a = expr->left, *b = expr->right;
    Type type;

    if (a->can_be && b->can_be) {
        expr->loose = 1;
        expr->can_be = a->can_be & b->can_be;
        if (expr->can_be)
            return 1;
        settle(a, a->can_be & 1 << TYPE_INT ? TYPE_INT : TYPE_BIT);
        settle(b, b->can_be & 1 << TYPE_INT ? TYPE_INT : TYPE_BIT);
    }
    settle(a, b->type);
    settle(b, a->type);
    if (is_number(a->type) != is_number(b->type)) {
        error_at(expr->pos, "one side is %s and the other is %s",
                 type_names[a->type], type_names[b->type]);
        return 0;
    }
    if ((a->type == TYPE_QBIT && !a->loose && is_simd_type(b->type))
        || (b->type == TYPE_QBIT && !b->loose && is_simd_type(a->type))) {
        mixed(expr->pos);
        return 0;
    }
    type = a->type;
    if (is_quantum(b->type))
        type = is_simd_type(type) ? TYPE_SIMD_QBIT : quantum_of(type);
    if (is_simd_type(b->type))
        type = simd_of(type);
    expr->type = type;
    expr->loose = a->loose && b->loose;
    return 1;
}

static int find_type_of_name(Expr *expr)
{
    expr->var = find_variable(expr->name);
    if (!expr->var) {
        error_at(expr->pos, "'%s' is used but not declared", expr->name);
        return 0;
    }
    expr->type = expr->var->type;
    if (!is_quantum(expr->type)) {
        expr->next_name = names;
        names = expr;
    }
    return 1;
}

/* This variable is going to change. Returns 0 when it cannot. */
static int check_change(const Expr *place)
{
    Var *var = place->var;

    if (var->depth < qbit_ifs && !is_quantum(var->type)
        && !make_quantum(&var->type)) {
        error_at(place->pos, "a qbit decides here, and nobody looked at it. So"
                 " nobody knows whether '%s' changes, and it cannot be %s",
                 var->name, type_names[var->type]);
        return 0;
    }
    var->changes = 1;
    return 1;
}

static int mentions(const Expr *expr, const Var *var)
{
    if (!expr)
        return 0;
    if (expr->var == var || mentions(expr->left, var)
        || mentions(expr->right, var))
        return 1;
    for (const Expr *arg = expr->args; arg; arg = arg->next)
        if (mentions(arg, var))
            return 1;
    return 0;
}

/* Is this value made of the old value of 'var' in a way that can be taken back?
   It can when we know everything else that was used. */
static int can_go_back(Expr *expr, const Var *var)
{
    Expr *a = expr->left, *b = expr->right;

    switch (expr->kind) {
    case EXPR_NAME:
        return expr->var == var;
    case EXPR_NOT:
        return can_go_back(a, var);
    case EXPR_ADD:
    case EXPR_MUL:
        if (can_go_back(b, var) && !mentions(a, var)) {
            expr->from_right = 1;
            return 1;
        }
        expr->from_right = 0;
        return can_go_back(a, var) && !mentions(b, var);
    case EXPR_SUB:
    case EXPR_REST:
        return can_go_back(a, var) && !mentions(b, var);
    default:
        return 0;
    }
}

/* Arithmetic with at least one qunsigned. The answer needs a fresh one, or takes
   the place of the old value. */
static int check_quantum(Expr *expr)
{
    Expr *a = expr->left, *b = expr->right;
    int both = is_quantum(a->type) && is_quantum(b->type);

    expr->from_right = !is_quantum(a->type);
    expr->type = TYPE_QUNSIGNED;
    if (expr->kind == EXPR_ADD || expr->kind == EXPR_SUB
        || expr->kind == EXPR_EQUAL)
        a->beside_quantum = b->beside_quantum = 1;
    switch (expr->kind) {
    case EXPR_ADD:
        return 1;
    case EXPR_SUB:
        if (!expr->from_right)
            return 1;
        error_at(expr->pos, "with a qunsigned behind the - this is not there"
                 " yet. Put it in front");
        return 0;
    case EXPR_EQUAL:
        expr->type = TYPE_QBIT;
        return 1;
    case EXPR_LESS:
    case EXPR_GREATER:
        error_at(expr->pos, "a qunsigned can only be compared with == and != here,"
                 " or look at it first");
        return 0;
    case EXPR_MUL:
        if (expr->has_rest && !both)
            return 1;
        break;
    case EXPR_REST:
        if (a->kind == EXPR_MUL && !both && !expr->from_right)
            return 1;
        break;
    default:
        break;
    }
    error_at(expr->pos, "this would forget something about a qunsigned. What can"
             " be taken back is x + n, x - n and x * a %% n, where a and n are"
             " known");
    return 0;
}

/* Fills in the type of 'expr', or what it can be. Returns 0 when something was
   wrong already, or when there is no value at all. */
static int find_type(Expr *expr)
{
    Expr *a = expr->left, *b = expr->right;

    expr->loose = expr->can_be = 0;
    switch (expr->kind) {
    case EXPR_LITERAL:
        expr->loose = 1;
        if (expr->value == 0 || expr->value == 1)
            expr->can_be = 1 << TYPE_BIT | 1 << TYPE_QBIT;
        if (!expr->only_bit)
            expr->can_be |= 1 << TYPE_INT | 1 << TYPE_QUNSIGNED;
        return 1;
    case EXPR_NAME:
        return find_type_of_name(expr);
    case EXPR_CALL:
        check_call(expr);
        if (expr->function && expr->type == TYPE_VOID)
            error_at(expr->pos, "'%s' returns nothing, so it has no value",
                     expr->name);
        return expr->function && expr->type != TYPE_VOID;
    case EXPR_TURN:
    case EXPR_LOOK:
        if (!find_type(a))
            return 0;
        expr->loose = a->loose;
        /* turn(0, 45.0d) can be a qbit or a qunsigned. */
        expr->can_be = a->can_be & (1 << TYPE_QBIT | 1 << TYPE_QUNSIGNED);
        if (expr->kind == EXPR_TURN && expr->can_be)
            return 1;
        expr->can_be = 0;
        settle(a, TYPE_QBIT);
        if (!is_quantum(a->type))
            return needed(a, "a qbit", "");
        expr->type = a->type;
        if (expr->kind == EXPR_LOOK)
            expr->type = is_simd_type(a->type) ? TYPE_SIMD_BIT
                       : is_number(a->type) ? TYPE_INT : TYPE_BIT;
        return 1;
    case EXPR_QFT:
        if (!find_type(a))
            return 0;
        expr->type = TYPE_QUNSIGNED;
        return need_type(a, TYPE_QUNSIGNED);
    case EXPR_WIDTH:
        if (!find_type(a))
            return 0;
        expr->type = TYPE_INT;
        return need_number(a);
    case EXPR_ANY:
    case EXPR_ALL:
        if (!find_type(a))
            return 0;
        if (a->type == TYPE_QBIT && !a->can_be && !a->loose)
            return needed(a, "a simd qbit or a simd bit", "");
        expr->loose = a->loose;
        expr->can_be = a->can_be & (1 << TYPE_BIT | 1 << TYPE_QBIT);
        if (expr->can_be) {
            uses_simd = 1;
            return 1;
        }
        settle(a, TYPE_INT);
        if (!is_number(a->type))
            uses_simd = 1;
        expr->type = !is_number(a->type) ? plain_of(a->type)
                   : is_quantum(a->type) ? TYPE_QBIT : TYPE_BIT;
        return 1;
    case EXPR_NOT:
        if (!find_type(a))
            return 0;
        expr->type = a->type;
        expr->loose = a->loose;
        expr->can_be = a->can_be;
        return 1;
    case EXPR_NAND:
    case EXPR_NOR:
    case EXPR_AND:
    case EXPR_OR:
        if (!find_type(a) || !find_type(b))
            return 0;
        return find_type_of_both(expr);
    case EXPR_STEP:
        if (!find_type(a) || !need_number(a) || !check_change(a))
            return 0;
        a->var->changed_in = statement;
        expr->type = a->var->type;
        if (is_quantum(expr->type) && !expr->is_statement) {
            error_at(expr->pos, "for a qunsigned this has to be a statement of its"
                     " own, because its old value cannot be kept");
            return 0;
        }
        return 1;
    default:                    /* arithmetic, and the comparisons */
        a->has_rest = expr->kind == EXPR_REST;
        if (!find_type(a) || !find_type(b) || !need_number(a) || !need_number(b))
            return 0;
        if (is_quantum(a->type) || is_quantum(b->type))
            return check_quantum(expr);
        expr->type = expr->kind < EXPR_EQUAL ? TYPE_INT : TYPE_BIT;
        return 1;
    }
}

static void check_expr(Expr *expr, Type wanted)
{
    if (find_type(expr))
        need_type(expr, wanted);
}

/* place = value. */
static void check_assign(Expr *place, Expr *value)
{
    Var *var;

    if (!find_type(place) || !check_change(place) || !find_type(value))
        return;
    var = place->var;
    settle(value, var->type);
    if (is_quantum(value->type) && !is_quantum(var->type)
        && plain_of(value->type) == plain_of(quantum_of(var->type)))
        make_quantum(&var->type);
    if (!is_quantum(var->type))
        need_type(value, var->type);
    else if (is_number(value->type) != is_number(var->type))
        needed(value, type_names[var->type], "");
    else if (!can_go_back(value, var))
        error_at(place->pos, "'%s' is %s, and with this new value it would forget"
                 " what it was. What can be taken back is %s", var->name,
                 type_names[var->type], is_number(var->type)
                 ? "x + n, x - n, x * a % n and !x" : "!q");
}

/* A value for a new variable, or for 'return'. A bit is known, so a qbit can start
   as the same, and a simd qbit too, in every lane. */
static void check_start(Expr *expr, Type *type)
{
    Type wanted = *type;

    if (!find_type(expr))
        return;
    settle(expr, wanted);
    if (is_quantum(expr->type) && !is_quantum(wanted)
        && plain_of(expr->type) == plain_of(quantum_of(wanted))
        && make_quantum(type))
        wanted = *type;
    if (is_quantum(wanted) && !is_quantum(expr->type)
        && (quantum_of(expr->type) == wanted
            || simd_of(quantum_of(expr->type)) == wanted))
        return;
    need_type(expr, wanted);
}

/* What decides a loop is known. */
static void check_loop(Expr *expr)
{
    if (!find_type(expr))
        return;
    settle(expr, TYPE_BIT);
    if (is_number(expr->type))
        needed(expr, "a bit", is_quantum(expr->type)
               ? ", like look(any(x))" : ", like any(n) or n != 0");
    else if (is_quantum(expr->type))
        needed(expr, "a bit", ", like look(q)");
    else
        need_type(expr, TYPE_BIT);
    end_expressions();
}

static void check_printf(Stmt *stmt)
{
    int given = 0, wanted = 0;

    for (Expr *arg = stmt->args; arg; arg = arg->next, given++) {
        if (!find_type(arg))
            continue;
        settle(arg, TYPE_BIT);
        if (is_quantum(arg->type))
            needed(arg, "a bit or an int", ", like look(q)");
    }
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

/* 'outermost' says whether this list is the function itself. */
static void check_return(Stmt *stmt, int outermost)
{
    stmt->is_last = outermost && !stmt->next;
    if (qbit_ifs)
        error_at(stmt->pos, "a qbit decides here, and nobody looked at it. So"
                 " nobody knows whether this is the end: 'return' has to stand"
                 " after the 'if'");
    if (!stmt->is_last) {
        current->returns_early = 1;
        if (is_quantum(current->type))
            error_at(stmt->pos, "'return' must be the last statement of a"
                     " function that gives %s", type_names[current->type]);
    }
    if (stmt->expr && current->type == TYPE_VOID)
        error_at(stmt->pos, "'%s' is void, so it cannot return a value",
                 current->name);
    else if (stmt->expr && current->is_copy)
        check_start(stmt->expr, &current->type);
    else if (stmt->expr)
        check_expr(stmt->expr, current->type);
    else if (current->type != TYPE_VOID)
        error_at(stmt->pos, "'%s' must return %s", current->name,
                 type_names[current->type]);
}

static int is_true(const Expr *expr)
{
    return expr->kind == EXPR_LITERAL && expr->value == 1;
}

/* Check a list of statements. Returns 1 when the program can get past its
   end, and 0 when it always returns or loops forever first. */
static int check_statements(Stmt *stmt, Var *block, int outermost)
{
    int goes_on = 1;

    for (; stmt; stmt = stmt->next) {
        int past = 1, past_else = 1, asks_qbit;
        Var *outside = scope;

        switch (stmt->kind) {
        case STMT_DECLARE:
            check_start(stmt->expr, &stmt->var->type);
            declare(stmt->var, block);
            break;
        case STMT_ASSIGN:
            check_assign(stmt->place, stmt->expr);
            break;
        case STMT_STEP:
            stmt->expr->is_statement = 1;
            find_type(stmt->expr);
            break;
        case STMT_EXPR:         /* this one may give nothing */
            if (stmt->expr->kind == EXPR_CALL)
                check_call(stmt->expr);
            else if (find_type(stmt->expr))
                settle(stmt->expr, TYPE_QBIT);
            break;
        case STMT_PUTBIT:
            if (!find_type(stmt->expr))
                break;
            settle(stmt->expr, TYPE_BIT);
            if (plain_of(stmt->expr->type) != TYPE_BIT)
                needed(stmt->expr, "a bit", "");
            break;
        case STMT_PUTINT:
            check_expr(stmt->expr, TYPE_INT);
            break;
        case STMT_PRINTF:
            check_printf(stmt);
            break;
        case STMT_IF:           /* takes a qbit or a bit */
            if (find_type(stmt->expr)) {
                settle(stmt->expr, TYPE_BIT);
                if (is_number(stmt->expr->type))
                    needed(stmt->expr, "a bit", ", like any(n) or n != 0");
            }
            end_expressions();
            asks_qbit = is_quantum(stmt->expr->type);
            qbit_ifs += asks_qbit;
            past = check_statements(stmt->body, scope, 0);
            past_else = check_statements(stmt->otherwise, scope, 0);
            past = past || past_else;
            qbit_ifs -= asks_qbit;
            break;
        case STMT_WHILE:
            check_loop(stmt->expr);
            check_statements(stmt->body, scope, 0);
            past = !is_true(stmt->expr);
            break;
        case STMT_DO:
            past = check_statements(stmt->body, scope, 0);
            check_loop(stmt->expr);
            past = past && !is_true(stmt->expr);
            break;
        case STMT_FOR:
            if (stmt->start->kind == STMT_DECLARE) {
                check_start(stmt->start->expr, &stmt->start->var->type);
                declare(stmt->start->var, outside);
            } else {
                check_statements(stmt->start, scope, 0);
            }
            end_expressions();
            check_loop(stmt->expr);
            check_statements(stmt->body, scope, 0);
            check_statements(stmt->step, scope, 0);
            scope = outside;
            past = !is_true(stmt->expr);
            break;
        case STMT_RETURN:
            check_return(stmt, outermost);
            past = 0;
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
    names = NULL;
    qbit_ifs = 0;
    f->calls = NULL;
    for (Var *p = f->params; p; p = p->next)
        declare(p, NULL);
    /* As in C, the parameters belong to the outermost block. */
    if (check_statements(f->body, NULL, 1) && f->type != TYPE_VOID)
        error_at(f->end, "'%s' can end here without returning %s", f->name,
                 type_names[f->type]);
}

/* A function for bits and ints is called with a qbit or a qunsigned. Then it is
   written out once more, for all values at once. In this copy a variable also
   becomes quantum when it depends on one: because such a value goes into it, or
   because it changes where a qbit decides. The others stay what they are, so a loop
   that counts can go on counting. */
static Function *copies;

static Function *quantum_copy(Function *f, unsigned long long asked, Pos pos)
{
    Function *copy, *outer = current;
    Var *outer_scope = scope;
    Expr *outer_names = names;
    int outer_ifs = qbit_ifs, outer_statement = statement, outer_again = again;
    unsigned long long bit = 1;

    if (f->is_copy)
        f = f->original;
    for (copy = copies; copy; copy = copy->next)
        if (copy->original == f && copy->asked == asked)
            return copy;
    if (f->busy)                /* recursion; check_recursion tells */
        return NULL;
    copy = copy_function(f);
    copy->is_copy = 1;
    copy->original = f;
    copy->asked = asked;
    copy->asked_at = pos;
    for (Var *p = copy->params; p; p = p->next, bit <<= 1)
        if (asked & bit)
            p->type = quantum_of(p->type);

    f->busy = 1;
    quiet++;
    do {
        again = 0;
        check_function(copy);
    } while (again);
    quiet--;
    f->busy = 0;

    current = outer;
    scope = outer_scope;
    names = outer_names;
    qbit_ifs = outer_ifs;
    statement = outer_statement;
    again = outer_again;
    copy->next = copies;
    copies = copy;
    return copy;
}

/* The mistakes in the copies, now that everything else is fine. */
static void check_copies(void)
{
    for (Function *copy = copies; copy && !error_count; copy = copy->next) {
        check_function(copy);
        if (error_count)
            error_at(copy->asked_at, "that is because '%s' is written for a bit"
                     " or an int, and gets a qbit or a qunsigned here",
                     copy->name);
    }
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

/* How many bits does this number need? 42 is an amount, and an int also has a bit
   for the sign. 0x2a and 0b101010 say themselves which bits they want. */
static int bits_needed(const Expr *number, int has_sign)
{
    unsigned long long value = (unsigned long long)number->value;
    int is_amount = number->typed[1] != 'x' && number->typed[1] != 'b';
    int bits = 0;

    if (is_amount && number->negated && value)
        value--;                /* -128 is as wide as 127 */
    for (; value; value >>= 1)
        bits++;
    bits += is_amount && has_sign;
    return bits ? bits : 1;
}

/* The width is chosen when the program runs, so all we can do here is to find out
   which number needs the most. */
static void make_room(Need *need, const Expr *number, int has_sign, int most)
{
    int bits = bits_needed(number, has_sign);

    if (bits > most)
        error_at(number->pos, "%s does not fit in %s, which has at most %d %s",
                 number->typed, has_sign ? "an int" : "a qunsigned", most,
                 has_sign ? "bits" : "qbits");
    else if (bits >= need->bits) {
        char *typed = pool_alloc(strlen(number->typed) + 2);
        *typed = '-';
        strcpy(typed + number->negated, number->typed);
        *need = (Need){ bits, typed };
    }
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
    if (!error_count)
        check_copies();

    start = find_function(program, "main");
    if (!start)
        error_at(last->end, "a program needs a function called 'main'");
    else if (start->type != TYPE_VOID)
        error_at(start->pos, "'main' gives nothing back: write 'void main'");
    for (Var *p = start ? start->params : NULL; p; p = p->next)
        if (p->type != TYPE_BIT && p->type != TYPE_INT)
            error_at(p->pos, "'main' only takes a plain bit or int");
    for (const Expr *number = literals; number; number = number->next_literal)
        if (!number->typed)
            continue;
        else if (number->type == TYPE_QUNSIGNED || number->beside_quantum)
            make_room(&qunsigned_need, number, 0, 20);
        else if (number->type == TYPE_INT)
            make_room(&int_need, number, 1, 64);
}
