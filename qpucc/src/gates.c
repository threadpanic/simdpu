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

   The condition of such an 'if' may need helpers, as in 'if (a && !b)'. After
   the 'if' its flips are done once more, backwards. That makes the helpers 0
   again, so that they remember nothing; see clean_up.

   Bits and ints are places that hold a value. A loop can change them, so an
   instruction about them does its work whenever the program passes it. One that
   never gets another value needs no place of its own: it shares.

   A simd qbit is one 'wide' wire: every instruction on it happens in all lanes.
   When a plain function gets simd values, everything in it is wide. A qunsigned is
   wide in the same way, with one qbit for every digit. Only arithmetic lets the
   digits meet, and it always happens in place: x + 1 first makes a fresh qunsigned
   that follows x, and then adds 1 to that. */
#include "ast.h"

Gate *gates;
static Gate **end_of_gates, *last_gate;
static int line, label_count;
static int in_lanes;            /* inside a function that runs in every lane */

/* The qbits that decide the 'if's we are inside of, innermost first. */
typedef struct Condition {
    Wire *wire;                 /* everything inside gets this input */
    Wire **asked;               /* the qbits that its condition depends on */
    int asked_count;
    struct Condition *outer;
} Condition;

static Condition *conditions;

static Gate *add(GateKind kind, Wire *to)
{
    Gate *gate = pool_alloc(sizeof *gate);
    gate->kind = kind;
    gate->to = to;
    gate->line = line;
    gate->wide = to ? to->wide : ONE;
    *end_of_gates = gate;
    end_of_gates = &gate->next;
    last_gate = gate;
    return gate;
}

static void add_input(Gate *gate, Wire *wire)
{
    Wire **inputs;

    inputs = pool_alloc((gate->input_count + 1) * sizeof *inputs);
    for (int i = 0; i < gate->input_count; i++)
        inputs[i] = gate->inputs[i];
    inputs[gate->input_count++] = wire;
    gate->inputs = inputs;
}

/* For an input that must be 1. When it is there already it adds nothing: "a and
   a" is just a. */
static void add_condition(Gate *gate, Wire *wire)
{
    for (int i = 0; i < gate->input_count; i++)
        if (gate->inputs[i] == wire)
            return;
    if (wire)
        add_input(gate, wire);
}

static Pos here;                /* the statement we are in */

static void add_conditions(Gate *gate)
{
    for (Condition *c = conditions; c; c = c->outer) {
        if (c->wire->wide != gate->wide
            && !(c->wire->wide == ONE && gate->wide == DIGITS))
            error_at(here, "an 'if' with simd qbits only works on simd qbits,"
                     " and one with a plain qbit only on plain ones");
        add_condition(gate, c->wire);
    }
}

static Wire *new_wire(int wide)
{
    Wire *wire = pool_alloc(sizeof *wire);
    wire->wide = wide;
    return wire;
}

/* A place for a bit or an int. */
static Wire *new_place(int is_int, int wide)
{
    Wire *wire = new_wire(wide);
    wire->is_int = is_int;
    return wire;
}

static Wire *new_constant(long long value, int is_int, int wide)
{
    Wire *wire = new_place(is_int, wide);
    wire->is_constant = 1;
    wire->constant = value;
    return wire;
}

/* This one happens always, also inside an 'if'. It is for flips that come in
   pairs, where the second undoes the first. */
static Gate *flip_always(Wire *to, Wire *a, Wire *b)
{
    Gate *gate = add(GATE_FLIP, to);
    add_condition(gate, a);
    add_condition(gate, b);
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

/* A fresh qbit that starts as this bit, or a qunsigned as this int. Inside an 'if'
   with a qbit it does so everywhere, because nothing outside the block can see
   it. */
static Wire *fresh_from(Wire *known, int wide)
{
    Wire *wire;

    if (known->is_int)
        wide = DIGITS;
    else if (known->is_constant)
        return fresh((int)known->constant, wide);
    wire = new_wire(wide);
    add_input(add(GATE_SET, wire), known);
    return wire;
}

/* A fresh one that follows 'wire': where that is 1, so is this. It is no copy,
   because from now on they depend on each other. */
static Wire *follow(Wire *wire)
{
    Wire *to = fresh_from(new_constant(0, wire->wide == DIGITS, wire->wide),
                          wire->wide);
    flip_always(to, wire, NULL);
    return to;
}

/* Does this qbit decide an 'if' we are in? */
static int decides(const Wire *wire)
{
    for (Condition *c = conditions; c; c = c->outer) {
        if (c->wire == wire)
            return 1;
        for (int i = 0; i < c->asked_count; i++)
            if (c->asked[i] == wire)
                return 1;
    }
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
            flip_always(a, NULL, NULL)->paired = 1;
            flip_always(b, NULL, NULL)->paired = 1;
        }
        if (i == 0)
            flip(to, a, b);
    }
    return to;
}

/* Put a bit or an int in the place 'to'. When it was only just worked out, the
   instruction that did so can put it there itself. */
static void put_in(Wire *to, Wire *value)
{
    if (value == to)
        return;
    if (last_gate && last_gate->to == value && !value->name
        && value->wide == to->wide
        && (last_gate->kind == GATE_OPERATOR || last_gate->kind == GATE_LOOK
            || last_gate->kind == GATE_COPY || last_gate->kind == GATE_ANY
            || last_gate->kind == GATE_ALL || last_gate->kind == GATE_WIDTH))
        last_gate->to = to;
    else
        add_input(add(GATE_COPY, to), value);
}

/* A copy that stays what it is when the original changes. */
static Wire *copy(Wire *value)
{
    Wire *to = new_place(value->is_int, value->wide);
    add_input(add(GATE_COPY, to), value);
    return to;
}

/* An operator on bits or ints. */
static Wire *work_out(const Expr *expr, Wire *a, Wire *b, int wide)
{
    Wire *to = new_place(expr->type == TYPE_INT, wide);
    Gate *gate = add(GATE_OPERATOR, to);

    gate->operator = expr->kind == EXPR_GREATER ? EXPR_LESS : expr->kind;
    add_input(gate, expr->kind == EXPR_GREATER ? b : a);
    if (b)
        add_input(gate, expr->kind == EXPR_GREATER ? a : b);
    return to;
}

/* ++ or --. When 'wanted' its value is copied, because the variable can change
   once more in the same statement. */
static Wire *step(const Expr *expr, int wanted)
{
    Wire *place = expr->left->var->wire, *value = NULL;
    Gate *gate;

    if (wanted && expr->old)
        value = copy(place);
    gate = add(GATE_OPERATOR, place);
    gate->operator = expr->up ? EXPR_ADD : EXPR_SUB;
    add_input(gate, place);
    add_input(gate, new_constant(1, 1, 0));
    if (wanted && !expr->old)
        value = copy(place);
    return value;
}

static Wire *call(Expr *expr);
static int returns_simd;        /* the function we are in */

/* One answer from all lanes. For qbits it is the same gate as in 'operate', with
   every lane as an input: all is like and, any is like or. */
static Wire *ask_lanes(ExprKind kind, Wire *a, int is_bit)
{
    Wire *to;

    if (!a->wide && !a->is_int) /* the same bit in every lane */
        return a;
    if (is_bit) {
        to = new_wire(0);
        add_input(add(kind == EXPR_ANY ? GATE_ANY : GATE_ALL, to), a);
        return to;
    }
    to = fresh(kind == EXPR_ANY, 0);
    if (kind == EXPR_ANY)
        flip_always(a, NULL, NULL)->paired = 1;
    flip(to, a, NULL);
    if (kind == EXPR_ANY)
        flip_always(a, NULL, NULL)->paired = 1;
    return to;
}

/* 'wide' says whether simd is wanted; that only matters for a loose one. */
static int is_wide(const Expr *expr, int wide)
{
    if (expr->type == TYPE_QUNSIGNED)
        return DIGITS;
    return in_lanes || (expr->loose ? wide : is_simd_type(expr->type));
}

static Wire *evaluate(Expr *expr, int wide);

/* One side of an operator on qbits. A bit becomes a fresh qbit first. */
static Wire *as_qbit(Expr *expr, int wide)
{
    Wire *wire = evaluate(expr, wide);
    return is_quantum(expr->type) ? wire : fresh_from(wire, wide);
}

/* The inputs that are no conditions come first. */
static Gate *in_place(GateKind kind, Wire *to, Wire *a, Wire *b)
{
    Gate *gate = add(kind, to);

    for (Wire *input = a; input; input = input == a ? b : NULL) {
        add_input(gate, input);
        gate->operands++;
    }
    add_conditions(gate);
    return gate;
}

/* Work out x + n, x - n, x * a % n or !x in the place of x itself, which is the
   wire 'to' already. check.c found out which side is x. */
static void change(const Expr *expr, Wire *to)
{
    const Expr *both = expr->kind == EXPR_REST ? expr->left : expr;
    Wire *a, *n;

    if (expr->kind == EXPR_NOT) {
        flip(to, NULL, NULL);
        return;
    }
    a = evaluate(both->from_right ? both->left : both->right, 0);
    if (a == to)
        error_at(expr->pos, "both sides are the same qunsigned here, so this"
                 " would forget something");
    if (expr->kind == EXPR_REST) {
        n = evaluate(expr->right, 0);
        in_place(GATE_QMUL, to, a, n);
    } else {
        in_place(expr->kind == EXPR_ADD ? GATE_QADD : GATE_QSUB, to, a, NULL);
    }
}

static Expr *old_value(const Expr *expr)
{
    if (expr->kind == EXPR_REST)
        expr = expr->left;
    return expr->from_right ? expr->right : expr->left;
}

/* The same for x = x + 1 - 2: from the inside out, down to x. */
static void change_all(const Expr *expr, Wire *to)
{
    if (expr->kind == EXPR_NAME)
        return;
    change_all(old_value(expr), to);
    change(expr, to);
}

/* The value goes to a fresh qunsigned, if it is not in one already. */
static Wire *own(Expr *expr)
{
    Wire *wire = as_qbit(expr, 0);
    return wire->name ? follow(wire) : wire;
}

/* Are two numbers the same? Flip one where the other is 1, and flip it once more:
   then it has only ones if they are. After that everything is flipped back. */
static Wire *equal(Expr *expr)
{
    Wire *a = as_qbit(expr->from_right ? expr->right : expr->left, 0);
    Wire *b = as_qbit(expr->from_right ? expr->left : expr->right, 0), *to;

    if (a == b)
        return fresh(1, ONE);
    to = fresh(0, ONE);
    flip_always(a, b, NULL)->paired = 1;
    flip_always(a, NULL, NULL)->paired = 1;
    flip(to, a, NULL);
    flip_always(a, NULL, NULL)->paired = 1;
    flip_always(a, b, NULL)->paired = 1;
    return to;
}

static void cannot_change(Pos pos)
{
    error_at(pos, "this qbit decides the 'if' around it, so it cannot be changed"
             " here");
}

static Wire *evaluate(Expr *expr, int wide)
{
    Wire *a, *b, *to;
    Gate *gate;

    if (in_lanes && is_number(expr->type))
        error_at(expr->pos, "this is an int, but the function runs in every lane"
                 " here, and there are no simd ints");
    wide = is_wide(expr, wide);
    switch (expr->kind) {
    case EXPR_LITERAL:
        to = new_constant(expr->value, is_number(expr->type), wide);
        return is_quantum(expr->type) ? fresh_from(to, wide) : to;
    case EXPR_NAME:             /* a ++ is going to change a copied one */
        return expr->copied ? copy(expr->var->wire) : expr->var->wire;
    case EXPR_STEP:
        return step(expr, 1);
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
    case EXPR_QFT:
        a = evaluate(expr->left, wide);
        if (decides(a))
            cannot_change(expr->pos);
        in_place(GATE_QFT, a, NULL, NULL);
        return a;
    case EXPR_WIDTH:
        a = evaluate(expr->left, ONE);
        to = new_place(1, ONE);
        add_input(add(GATE_WIDTH, to), a);
        return to;
    case EXPR_LOOK:
        a = evaluate(expr->left, wide);
        to = new_place(a->wide == DIGITS, a->wide == DIGITS ? ONE : wide);
        if (conditions)
            error_at(expr->pos, "you cannot look inside an 'if' with a qbit,"
                     " use 'look' instead of 'if'");
        add_input(add(GATE_LOOK, to), a);
        return to;
    case EXPR_ANY:
    case EXPR_ALL:
        if (in_lanes && !is_number(expr->left->type))
            error_at(expr->pos, "this asks all lanes together, but the function"
                     " runs in every lane");
        return ask_lanes(expr->kind, evaluate(expr->left, 1),
                         expr->type == TYPE_BIT);
    default:
        if (!is_quantum(expr->type)) {
            a = evaluate(expr->left, wide);
            b = expr->right ? evaluate(expr->right, wide) : NULL;
            return work_out(expr, a, b, wide);
        }
        if (expr->kind == EXPR_EQUAL)
            return equal(expr);
        if (expr->kind > EXPR_OR) {
            a = own(old_value(expr));
            change(expr, a);
            return a;
        }
        a = as_qbit(expr->left, wide);
        b = expr->right ? as_qbit(expr->right, wide) : a;
        return operate(expr->kind, a, b);
    }
}

/* Let 'var' stand for 'wire', which takes its name if it has none yet. When a
   bit or an int can change, it needs a place of its own. */
static void bind(Var *var, Wire *wire, const void *owner)
{
    int wide = in_lanes || is_simd_type(var->type);

    if (!is_quantum(var->type) && (var->changes || wire->changes)
        && (wire->name || wire->is_constant || wire->wide != wide)) {
        Wire *own = new_place(wire->is_int, wide);
        put_in(own, wire);
        wire = own;
    }
    if (var->changes)
        wire->changes = 1;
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
static int end_of_function;     /* the label for an early 'return' */
static Wire *early_result;      /* and the place for its value */
static int is_copy;             /* it is a copy for qbits, made by check.c */

/* The instructions that work out a condition. */
typedef struct {
    Gate **gates;
    int count;
} Steps;

static Steps steps_from(Gate *first)
{
    Steps steps = { NULL, 0 };

    for (Gate *gate = first; gate; gate = gate->next)
        steps.count++;
    steps.gates = pool_alloc((steps.count + 1) * sizeof *steps.gates);
    for (int i = 0; i < steps.count; i++, first = first->next)
        steps.gates[i] = first;
    return steps;
}

/* The instructions that have a way back. */
static int can_undo(const Gate *gate)
{
    return gate->kind == GATE_FLIP
        || (gate->kind >= GATE_QADD && gate->kind <= GATE_QUNMUL);
}

static GateKind way_back(GateKind kind)
{
    return kind == GATE_QADD ? GATE_QSUB : kind == GATE_QSUB ? GATE_QADD
         : kind == GATE_QMUL ? GATE_QUNMUL : kind == GATE_QUNMUL ? GATE_QMUL
         : kind;
}

/* Does something after step 'i' change this input, in a way that going
   backwards does not take back? */
static int changes_later(Steps steps, int i, const Wire *input)
{
    for (i++; i < steps.count; i++) {
        const Gate *gate = steps.gates[i];
        if (gate->to != input)
            continue;
        if (gate->kind == GATE_TURN || gate->kind == GATE_QFT)
            return 1;
        if (can_undo(gate) && !gate->paired && !input->cleans)
            return 1;
    }
    return 0;
}

/* Make the helpers of a condition what they were at the start again, by doing its
   flips and its arithmetic backwards. What stands in the 'if' cannot change the qbits it depends on, so each flip finds the
   same inputs as the first time.

   Some qbits cannot be cleaned, and stay as they are:
   - one that was turned, as in 'if (turn(0, 45.0d))': that is a coin, and
     nothing can know how it fell without looking
   - one that depends on a qbit which was turned later in the same condition
   - all of them, when the condition has a jump: when it calls a function that
     looks and then chooses, or that has an 'if' with a bit */
static void clean_up(Steps steps)
{
    int changed = 1, found = 0;

    for (int i = 0; i < steps.count; i++) {
        Gate *gate = steps.gates[i];
        if (gate->kind == GATE_LABEL || gate->kind == GATE_JUMP
            || gate->kind == GATE_JUMP0)
            return;
        if (gate->to)
            gate->to->cleans = 0;
        for (int k = 0; k < gate->input_count; k++)
            gate->inputs[k]->cleans = 0;
    }
    for (int i = 0; i < steps.count; i++)
        if (steps.gates[i]->kind == GATE_SET0
            || steps.gates[i]->kind == GATE_SET)
            steps.gates[i]->to->cleans = 1;
    for (int i = 0; i < steps.count; i++)
        if (steps.gates[i]->kind == GATE_TURN
            || steps.gates[i]->kind == GATE_QFT)
            steps.gates[i]->to->cleans = 0;
    while (changed) {
        changed = found = 0;
        for (int i = 0; i < steps.count; i++) {
            Gate *gate = steps.gates[i];
            if (!can_undo(gate) || !gate->to->cleans)
                continue;
            found = 1;
            for (int k = 0; k < gate->input_count; k++)
                if (changes_later(steps, i, gate->inputs[k]))
                    gate->to->cleans = 0, changed = 1;
        }
    }
    for (int i = steps.count - 1; found && i >= 0; i--) {
        const Gate *gate = steps.gates[i];
        if (can_undo(gate) && (gate->paired || gate->to->cleans)) {
            Gate *again = add(way_back(gate->kind), gate->to);
            again->inputs = gate->inputs;
            again->input_count = gate->input_count;
            again->operands = gate->operands;
            again->paired = gate->paired;
            again->undoes = 1;
        }
    }
}

/* The qbits that a condition depends on: 'wire' itself, and all that its
   flips look at. */
static Condition ask(Wire *wire, Steps steps)
{
    Condition condition = { .wire = wire, .outer = conditions };
    int most = 1;

    for (int i = 0; i < steps.count; i++)
        most += steps.gates[i]->input_count;
    condition.asked = pool_alloc(most * sizeof *condition.asked);
    condition.asked[condition.asked_count++] = wire;
    for (int i = 0; i < steps.count; i++)
        for (int k = 0; k < steps.gates[i]->input_count; k++)
            if (can_undo(steps.gates[i]))
                condition.asked[condition.asked_count++]
                    = steps.gates[i]->inputs[k];
    return condition;
}

/* Everything in 'body' only happens where 'wire' is 1. */
static void where_1(Wire *wire, Condition condition, Stmt *body,
                    const void *owner)
{
    condition.wire = wire;
    conditions = &condition;
    statements(body, owner);
    conditions = condition.outer;
}

/* A jump goes one way, so it needs one bit. */
static Wire *one_bit(Expr *expr)
{
    Wire *wire = evaluate(expr, 0);
    if (is_wide(expr, 0) && !wire->is_constant)
        error_at(expr->pos, "every lane has its own answer here, but the"
                 " program can only go one way");
    return wire;
}

static void choose(Stmt *stmt, const void *owner)
{
    if (is_quantum(stmt->expr->type)) {
        Gate **start = end_of_gates;
        Wire *wire = evaluate(stmt->expr, 0);
        Steps steps = steps_from(*start);
        Condition condition = ask(wire, steps);
        where_1(wire, condition, stmt->body, owner);
        if (stmt->has_else) {   /* a helper that is 'not wire', cleaned up */
            Wire *opposite = new_wire(wire->wide);
            add(GATE_SET0, opposite);
            flip_always(opposite, NULL, NULL);
            flip_always(opposite, wire, NULL);
            where_1(opposite, condition, stmt->otherwise, owner);
            flip_always(opposite, wire, NULL);
            flip_always(opposite, NULL, NULL);
        }
        line = stmt->pos.line;
        clean_up(steps);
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

static void put_print(Stmt *stmt)
{
    Wire **values;
    int count = 0;
    Gate *gate;

    for (Expr *arg = stmt->args; arg; arg = arg->next)
        count++;
    values = pool_alloc((count + 1) * sizeof *values);
    count = 0;
    for (Expr *arg = stmt->args; arg; arg = arg->next) {
        Wire *value = evaluate(arg, 0);
        /* A number in the list does not say that it is an int. A place does. */
        if (value->is_constant && value->is_int)
            value = copy(value);
        values[count++] = value;
    }
    gate = add(GATE_PRINT, NULL);
    gate->format = stmt->format;
    for (int i = 0; i < count; i++)
        add_input(gate, values[i]);
}

/* A 'return' that is not at the end: keep the value, and jump. */
static void return_early(const Stmt *stmt)
{
    if (stmt->expr) {
        Wire *value = evaluate(stmt->expr, returns_simd);
        if (!early_result) {
            early_result = new_place(value->is_int, returns_simd || in_lanes);
            early_result->changes = 1;
        }
        put_in(early_result, value);
    }
    if (!stmt->is_last)
        add_jump(GATE_JUMP, NULL, end_of_function);
}

/* A function for bits and ints works with values. So when it is copied for qbits,
   a variable that changes needs a qbit of its own, which follows the other one. */
static Wire *as_value(const Var *var, Wire *wire, int is_parameter)
{
    if (wire->name && (var->changes || (wire->changes && !is_parameter)))
        wire = follow(wire);
    if (var->changes)
        wire->changes = 1;
    return wire;
}

/* 'owner' stands for the function call these statements belong to. Returns
   what 'return' gives, if there is one. */
static Wire *statements(Stmt *stmt, const void *owner)
{
    Wire *wire, *result = NULL;
    int start, end, wide;

    for (; stmt; stmt = stmt->next) {
        line = stmt->pos.line;
        here = stmt->pos;
        switch (stmt->kind) {
        case STMT_DECLARE:
            wide = is_simd_type(stmt->var->type);
            wire = evaluate(stmt->expr, wide);
            if (!is_quantum(stmt->var->type))
                ;               /* a bit can be shared */
            else if (!is_quantum(stmt->expr->type))
                wire = fresh_from(wire, wide || in_lanes);
            else if (is_copy)
                wire = as_value(stmt->var, wire, 0);
            else if (wire->name)
                error_at(stmt->expr->pos, "this is the %s '%s' itself, and it"
                         " cannot be copied", wire->wide == DIGITS
                         ? "qunsigned" : "qbit", wire->name);
            bind(stmt->var, wire, owner);
            break;
        case STMT_ASSIGN:
            wire = stmt->place->var->wire;
            if (is_quantum(stmt->place->var->type)) {
                if (decides(wire))
                    cannot_change(stmt->pos);
                change_all(stmt->expr, wire);
                break;
            }
            put_in(wire, evaluate(stmt->expr, wire->wide));
            break;
        case STMT_STEP:
            if (is_quantum(stmt->expr->type)) {
                wire = stmt->expr->left->var->wire;
                if (decides(wire))
                    cannot_change(stmt->pos);
                in_place(stmt->expr->up ? GATE_QADD : GATE_QSUB, wire,
                         new_constant(1, 1, ONE), NULL);
                break;
            }
            step(stmt->expr, 0);
            break;
        case STMT_PUTBIT:
        case STMT_PUTINT:
        case STMT_PRINTF:
            if (conditions)
                error_at(stmt->pos, "nothing can be shown inside an 'if' with"
                         " a qbit, use 'look' instead of 'if'");
            if (stmt->kind == STMT_PRINTF)
                put_print(stmt);
            else if (stmt->kind == STMT_PUTINT)
                add(GATE_PUTINT, evaluate(stmt->expr, 0));
            else
                add(GATE_PUTBIT, evaluate(stmt->expr, 0))->wide
                    = is_wide(stmt->expr, 0);
            break;
        case STMT_RETURN:
            if (end_of_function) {
                return_early(stmt);
                break;
            }
            result = stmt->expr ? evaluate(stmt->expr, returns_simd) : NULL;
            /* A function for ints gives a value, not the caller's own. */
            if (is_copy && result && is_quantum(stmt->expr->type)
                && result->name && result->owner != owner)
                result = follow(result);
            break;
        case STMT_EXPR:
            evaluate(stmt->expr, 0);
            break;
        case STMT_IF:
            choose(stmt, owner);
            break;
        case STMT_WHILE:
        case STMT_FOR:
            statements(stmt->start, owner);
            start = ++label_count;
            end = ++label_count;
            add_jump(GATE_LABEL, NULL, start);
            line = stmt->pos.line;
            add_jump(GATE_JUMP0, one_bit(stmt->expr), end);
            statements(stmt->body, owner);
            line = stmt->pos.line;
            statements(stmt->step, owner);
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
    int outer_returns_simd = returns_simd, outer_end = end_of_function;
    int outer_is_copy = is_copy;
    Wire *outer_result = early_result;
    Pos pos_of_call = here;
    Var *p = f->params;

    /* First all values, then the names: one function may be called twice in
       the same expression. */
    Wire **wires;
    int count = 0, *is_known;
    for (Expr *arg = expr->args; arg; arg = arg->next)
        count++;
    wires = pool_alloc((count + 1) * sizeof *wires);
    is_known = pool_alloc((count + 1) * sizeof *is_known);
    count = 0;
    for (Expr *arg = expr->args; arg; arg = arg->next, p = p->next) {
        is_known[count] = !is_quantum(arg->type);
        wires[count++] = evaluate(arg, expr->in_lanes
                                       || is_simd_type(p->type));
    }
    in_lanes = in_lanes || expr->in_lanes;
    is_copy = f->is_copy;
    count = 0;
    for (p = f->params; p; p = p->next, count++) {
        if (is_copy && is_quantum(p->type)) {
            if (is_known[count])
                wires[count] = fresh_from(wires[count], in_lanes);
            wires[count] = as_value(p, wires[count], 1);
        }
        bind(p, wires[count], wires);
    }

    returns_simd = is_simd_type(f->type);
    end_of_function = f->returns_early ? ++label_count : 0;
    early_result = NULL;
    result = statements(f->body, wires);
    if (end_of_function) {
        add_jump(GATE_LABEL, NULL, end_of_function);
        result = early_result;
        if (result)
            result->changes = 0;
    }
    end_of_function = outer_end;
    early_result = outer_result;
    in_lanes = outer_in_lanes;
    returns_simd = outer_returns_simd;
    is_copy = outer_is_copy;
    /* What goes back to the caller loses the name it had in here. */
    if (result && result->owner == wires) {
        result->name = NULL;
        result->owner = NULL;
        result->changes = 0;
    } else if (result && result->changes && !is_quantum(f->type)) {
        result = copy(result);  /* it belongs to the caller, who may change it */
    }
    line = line_of_call;
    here = pos_of_call;
    return result;
}

void build_gates(Function *program)
{
    Expr start = { .kind = EXPR_CALL }, **end = &start.args;

    gates = NULL;
    end_of_gates = &gates;
    conditions = NULL;
    label_count = in_lanes = returns_simd = is_copy = 0;
    end_of_function = 0;
    early_result = NULL;
    last_gate = NULL;
    start.function = find_function(program, "main");
    line = start.function->pos.line;
    for (Var *p = start.function->params; p; p = p->next) {
        /* Hand over a place of its own, which gets the name of the parameter. */
        Expr *arg = new_expr(EXPR_NAME, p->pos);
        arg->type = p->type;
        arg->var = pool_alloc(sizeof *arg->var);
        arg->var->wire = new_place(p->type == TYPE_INT, 0);
        *end = arg;
        end = &arg->next;
        add(GATE_ARG, arg->var->wire);
    }
    call(&start);
}
