/* Turns a program into one flat list of instructions, as if every function
   were written out where it is called. That works because there is no
   recursion, and it is what a drawing of the hardware would show: every qbit is
   a wire, every instruction something on it.

   Every operator is the same gate: flip a fresh qbit when a and b are both 1.

       and     the fresh qbit starts at 0
       nand    it starts at 1
       nor     like and,  with a and b flipped before, and flipped back after
       or      like nand, with a and b flipped before, and flipped back after

   So a and b always stay what they were, and nothing is forgotten.

   There are two kinds of 'if'. When it gets a bit, it becomes a jump. When it
   gets a qbit nobody looks, and there is no jump: the qbit becomes one more
   input of everything inside, so that only happens where the qbit is 1.

   A simd qbit is one 'wide' wire: every instruction on it happens in all lanes.
   When a plain function gets simd values, everything in it is wide. */
#include "ast.h"

Gate *gates;
static Gate **end_of_gates;
static int line, label_count;
static int in_lanes;            /* inside a function that runs in every lane */

/* The qbits that decide the 'if's we are inside of, innermost first. */
typedef struct Condition {
    Wire *wire;                 /* everything inside gets this input */
    Wire *asked;                /* what stood in the 'if' */
    struct Condition *outer;
} Condition;

static Condition *conditions;

static Gate *add(GateKind kind, Wire *to)
{
    Gate *gate = pool_alloc(sizeof *gate);
    gate->kind = kind;
    gate->to = to;
    gate->line = line;
    gate->wide = to && to->wide;
    *end_of_gates = gate;
    end_of_gates = &gate->next;
    return gate;
}

/* An input that is there already adds nothing: "a and a" is just a. */
static void add_input(Gate *gate, Wire *wire)
{
    Wire **inputs;

    if (!wire)
        return;
    for (int i = 0; i < gate->input_count; i++)
        if (gate->inputs[i] == wire)
            return;
    inputs = pool_alloc((gate->input_count + 1) * sizeof *inputs);
    for (int i = 0; i < gate->input_count; i++)
        inputs[i] = gate->inputs[i];
    inputs[gate->input_count++] = wire;
    gate->inputs = inputs;
}

static Pos here;                /* the statement we are in */

static void add_conditions(Gate *gate)
{
    for (Condition *c = conditions; c; c = c->outer) {
        if (c->wire->wide != gate->wide)
            error_at(here, "an 'if' with simd qbits only works on simd qbits,"
                     " and one with a plain qbit only on plain ones");
        add_input(gate, c->wire);
    }
}

static Wire *new_wire(int wide)
{
    Wire *wire = pool_alloc(sizeof *wire);
    wire->constant = -1;
    wire->wide = wide;
    return wire;
}

/* This one happens always, also inside an 'if'. It is for flips that come in
   pairs, where the second undoes the first. */
static Gate *flip_always(Wire *to, Wire *a, Wire *b)
{
    Gate *gate = add(GATE_FLIP, to);
    add_input(gate, a);
    add_input(gate, b);
    return gate;
}

static void flip(Wire *to, Wire *a, Wire *b)
{
    add_conditions(flip_always(to, a, b));
}

static Wire *fresh(int value, int wide)
{
    Wire *wire = new_wire(wide);
    add(GATE_SET0, wire);
    if (value)
        flip(wire, NULL, NULL);
    return wire;
}

/* Does this qbit decide an 'if' we are in? */
static int decides(const Wire *wire)
{
    for (Condition *c = conditions; c; c = c->outer)
        if (c->wire == wire || c->asked == wire)
            return 1;
    return 0;
}

/* Is it certainly 1 here, because it is an input of everything? */
static int is_1_here(const Wire *wire)
{
    for (Condition *c = conditions; c; c = c->outer)
        if (c->wire == wire)
            return 1;
    return 0;
}

static Wire *operate(ExprKind kind, Wire *a, Wire *b)
{
    int starts_at_1 = kind != EXPR_AND && kind != EXPR_NOR;
    int flip_inputs = kind == EXPR_NOR || kind == EXPR_OR;
    Wire *to;

    if (a == b) {               /* and, or: copy the 0 or 1; the rest: not */
        to = fresh(kind != EXPR_AND && kind != EXPR_OR, a->wide);
        flip(to, a, NULL);
        return to;
    }
    /* An input that decides must not be flipped, but then we know it is 1. */
    if (flip_inputs && (is_1_here(a) || is_1_here(b)))
        return fresh(kind == EXPR_OR, a->wide);

    to = fresh(starts_at_1, a->wide);
    for (int i = 0; i < 2; i++) {
        if (flip_inputs) {
            flip_always(a, NULL, NULL);
            flip_always(b, NULL, NULL);
        }
        if (i == 0)
            flip(to, a, b);
    }
    return to;
}

static Wire *call(Expr *expr);
static int returns_simd;        /* the function we are in */

/* 'wide' says whether simd is wanted; that only matters for a loose one. */
static int is_wide(const Expr *expr, int wide)
{
    return in_lanes || (expr->loose ? wide : expr->type == TYPE_SIMD_BIT
                                          || expr->type == TYPE_SIMD_QBIT);
}

static Wire *evaluate(Expr *expr, int wide)
{
    Wire *a, *b, *to;
    Gate *gate;

    wide = is_wide(expr, wide);
    switch (expr->kind) {
    case EXPR_LITERAL:
        if (expr->type == TYPE_QBIT)
            return fresh(expr->value, wide);
        to = new_wire(wide);
        to->constant = expr->value;
        return to;
    case EXPR_NAME:
        return expr->var->wire;
    case EXPR_CALL:
        return call(expr);
    case EXPR_TURN:             /* the answer is the same qbit, turned */
        a = evaluate(expr->left, wide);
        if (decides(a))
            error_at(expr->pos, "this qbit decides the 'if' around it, so it"
                     " cannot be turned here");
        gate = add(GATE_TURN, a);
        gate->angle = expr->angle;
        add_conditions(gate);
        return a;
    case EXPR_LOOK:
        a = evaluate(expr->left, wide);
        to = new_wire(wide);
        if (conditions)
            error_at(expr->pos, "you cannot look inside an 'if' with a qbit,"
                     " use 'look' instead of 'if'");
        add_input(add(GATE_LOOK, to), a);
        return to;
    default:
        a = evaluate(expr->left, wide);
        b = expr->right ? evaluate(expr->right, wide) : a;
        return operate(expr->kind, a, b);
    }
}

/* Let 'var' stand for 'wire', which takes its name if it has none yet. */
static void bind(Var *var, Wire *wire, const void *owner)
{
    var->wire = wire;
    if (!wire->name) {
        wire->name = var->name;
        wire->owner = owner;
    }
}

static void add_jump(GateKind kind, Wire *bit, int label)
{
    add(kind, bit)->label = label;
}

static Wire *statements(Stmt *stmt, const void *owner);

/* Everything in 'body' only happens where 'wire' is 1. */
static void where_1(Wire *wire, Wire *asked, Stmt *body, const void *owner)
{
    Condition condition = { wire, asked, conditions };
    conditions = &condition;
    statements(body, owner);
    conditions = condition.outer;
}

/* A jump goes one way, so it needs one bit. */
static Wire *one_bit(Expr *expr)
{
    Wire *wire = evaluate(expr, 0);
    if (is_wide(expr, 0) && wire->constant < 0)
        error_at(expr->pos, "every lane has its own answer here, but the"
                 " program can only go one way");
    return wire;
}

static void choose(Stmt *stmt, const void *owner)
{
    if (stmt->expr->type == TYPE_QBIT || stmt->expr->type == TYPE_SIMD_QBIT) {
        Wire *wire = evaluate(stmt->expr, 0);
        where_1(wire, wire, stmt->body, owner);
        if (stmt->has_else) {   /* a helper that is 'not wire', cleaned up */
            Wire *opposite = new_wire(wire->wide);
            add(GATE_SET0, opposite);
            flip_always(opposite, NULL, NULL);
            flip_always(opposite, wire, NULL);
            where_1(opposite, wire, stmt->otherwise, owner);
            flip_always(opposite, wire, NULL);
            flip_always(opposite, NULL, NULL);
        }
    } else {
        Wire *wire = one_bit(stmt->expr);
        int otherwise = ++label_count, end = 0;
        add_jump(GATE_JUMP0, wire, otherwise);
        statements(stmt->body, owner);
        if (stmt->has_else) {
            end = ++label_count;
            add_jump(GATE_JUMP, NULL, end);
        }
        add_jump(GATE_LABEL, NULL, otherwise);
        if (stmt->has_else) {
            statements(stmt->otherwise, owner);
            add_jump(GATE_LABEL, NULL, end);
        }
    }
}

/* 'owner' stands for the function call these statements belong to. Returns
   what 'return' gives, if there is one. */
static Wire *statements(Stmt *stmt, const void *owner)
{
    Wire *wire, *result = NULL;
    int start, end;

    for (; stmt; stmt = stmt->next) {
        line = stmt->pos.line;
        here = stmt->pos;
        switch (stmt->kind) {
        case STMT_DECLARE:
            wire = evaluate(stmt->expr, stmt->var->type == TYPE_SIMD_BIT
                                        || stmt->var->type == TYPE_SIMD_QBIT);
            if (stmt->var->type != TYPE_BIT && stmt->var->type != TYPE_SIMD_BIT
                && wire->name)
                error_at(stmt->expr->pos, "this is the qbit '%s' itself, and a"
                         " qbit cannot be copied", wire->name);
            bind(stmt->var, wire, owner);
            break;
        case STMT_PUTBIT:
            if (conditions)
                error_at(stmt->pos, "nothing can be shown inside an 'if' with"
                         " a qbit, use 'look' instead of 'if'");
            add(GATE_PUTBIT, evaluate(stmt->expr, 0))->wide = is_wide(stmt->expr, 0);
            break;
        case STMT_RETURN:
            result = stmt->expr ? evaluate(stmt->expr, returns_simd) : NULL;
            break;
        case STMT_EXPR:
            evaluate(stmt->expr, 0);
            break;
        case STMT_IF:
            choose(stmt, owner);
            break;
        case STMT_WATCH:
            start = ++label_count;
            end = ++label_count;
            add_jump(GATE_LABEL, NULL, start);
            add_jump(GATE_JUMP0, one_bit(stmt->expr), end);
            statements(stmt->body, owner);
            add_jump(GATE_JUMP, NULL, start);
            add_jump(GATE_LABEL, NULL, end);
            break;
        case STMT_DO:
            start = ++label_count;
            end = ++label_count;
            add_jump(GATE_LABEL, NULL, start);
            statements(stmt->body, owner);
            line = stmt->expr->pos.line;
            add_jump(GATE_JUMP0, one_bit(stmt->expr), end);
            add_jump(GATE_JUMP, NULL, start);
            add_jump(GATE_LABEL, NULL, end);
            break;
        }
    }
    return result;
}

static Wire *call(Expr *expr)
{
    Function *f = expr->function;
    Wire *result;
    int line_of_call = line, outer_in_lanes = in_lanes;
    int outer_returns_simd = returns_simd;
    Pos pos_of_call = here;
    Var *p = f->params;

    /* First all values, then the names: one function may be called twice in
       the same expression. */
    Wire **wires;
    int count = 0;
    for (Expr *arg = expr->args; arg; arg = arg->next)
        count++;
    wires = pool_alloc((count + 1) * sizeof *wires);
    count = 0;
    for (Expr *arg = expr->args; arg; arg = arg->next, p = p->next)
        wires[count++] = evaluate(arg, expr->in_lanes
                                       || p->type == TYPE_SIMD_BIT
                                       || p->type == TYPE_SIMD_QBIT);
    count = 0;
    for (p = f->params; p; p = p->next)
        bind(p, wires[count++], wires);

    in_lanes = in_lanes || expr->in_lanes;
    returns_simd = f->type == TYPE_SIMD_BIT || f->type == TYPE_SIMD_QBIT;
    result = statements(f->body, wires);
    in_lanes = outer_in_lanes;
    returns_simd = outer_returns_simd;
    /* What goes back to the caller loses the name it had in here. */
    if (result && result->owner == wires) {
        result->name = NULL;
        result->owner = NULL;
    }
    line = line_of_call;
    here = pos_of_call;
    return result;
}

void build_gates(Function *program)
{
    Expr start = { .kind = EXPR_CALL };

    gates = NULL;
    end_of_gates = &gates;
    conditions = NULL;
    label_count = in_lanes = returns_simd = 0;
    start.function = find_function(program, "main");
    call(&start);
}
