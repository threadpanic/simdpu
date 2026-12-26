/* Writes a program as a list of simple machine instructions, for reading.

   A name between [ ] is a place that holds one value. [.1], [.2], ... are places
   the compiler adds. The place on the left gets the answer:

       set [x], 0            nand [x], [a], [b]     (also nor, and, or)
       not [x], [a]          call [x], f, [a], [b]
       getbit [x]            putbit [a]
       jump .L1              jump0 [a], .L1         (jump when a is 0)
       ret [a]               print "text", [a]

   .simd says that there are lanes; how many is chosen when it runs. With a v in
   front (vnand, vset, ...) an instruction happens in every lane. A plain value it
   reads is the same for all lanes. A function that runs in every lane is written
   once more, as f.simd. The other way round, any [x], [a] and all [x], [a] make
   one bit of all lanes.

   .int says that there are ints; how wide they are is chosen when it runs. With
   an i in front (inand, iset, ...) an instruction works on ints. Every machine
   also has these:

       iadd [x], [a], [b]    isub [x], [a], [b]
       ishl [x], [a], [n]    ishr [x], [a], [n]     (<< and >>)
       imul [x], [a], [b]    idiv [x], [a], [b]     irest [x], [a], [b]
       iequal [x], [a], [b]  iless [x], [a], [b]    ([x] is a bit)
       iany [x], [a]         iall [x], [a]          ([x] is a bit)
       getint [x]            putint [a]

   An array is a row of places in memory. These carry one of its bits, or with an i
   in front one of its ints. [i] says which one, counting from 0:

       array [a], 100        100 places, all 0
       load [x], [a], [i]    store [a], [i], [x]

   A function gets the array itself, and says so: f: int array [a].

   Both letters can go together: viadd adds in every lane. iany asks about all
   bits of all lanes, and viany gives every lane its own answer.

   .int 8, 100 also says that an int needs at least 8 bits, because the program has
   a 100 in it. A line of the program stands above what was made of it.

   Which of nand, nor, not, and, or appear depends on the machine. */
#include "ast.h"

#include <string.h>

static FILE *out;
static Machine machine;
static Function *current;
static int place_count, label_count;
static int in_lanes;            /* writing the copy for all lanes */
static int wide;                /* the next instruction works on all lanes */
static int on_int;              /* and on int instead of bit */
static int line, shown_line;    /* of the program: this one, and the last shown */

static Operand constant(long long value)
{
    return (Operand){ .constant = value };
}

static Operand variable(const Var *var)
{
    return (Operand){ .var = var };
}

static Operand new_place(void)
{
    return (Operand){ .place = ++place_count };
}

/* Two variables in one function may have the same name. The second one is
   written as [a.2]. */
static int same_name_before(const Var *var)
{
    int count = 1;
    for (const Var *v = current->variables; v != var; v = v->listed)
        count += strcmp(v->name, var->name) == 0;
    return count;
}

static void put_operand(Operand x)
{
    if (x.var) {
        int number = same_name_before(x.var);
        fprintf(out, "[%s", x.var->name);
        if (number > 1)
            fprintf(out, ".%d", number);
        fputc(']', out);
    } else if (x.place) {
        fprintf(out, "[.%d]", x.place);
    } else {
        fprintf(out, "%lld", x.constant);
    }
}

static void show_line(void)
{
    if (line == shown_line)
        return;
    shown_line = line;
    fprintf(out, "\n; line %d: ", line);
    put_source_line(line, out);
}

static void put_name(const char *name)
{
    int before = wide + on_int;
    show_line();
    fprintf(out, "    %s%s%-*s ", wide ? "v" : "", on_int ? "i" : "",
            6 - before, name);
}

static void put_unary(const char *name, Operand to, Operand a)
{
    put_name(name);
    put_operand(to);
    fputs(", ", out);
    put_operand(a);
    fputc('\n', out);
}

static void put_unary_int(const char *name, Operand to, Operand a)
{
    on_int = 1;
    put_unary(name, to, a);
    on_int = 0;
}

static void put_binary(const char *name, Operand to, Operand a, Operand b)
{
    put_name(name);
    put_operand(to);
    fputs(", ", out);
    put_operand(a);
    fputs(", ", out);
    put_operand(b);
    fputc('\n', out);
}

static int new_label(void)
{
    return ++label_count;
}

static void put_label(int label)
{
    fprintf(out, ".L%d:\n", label);
}

static void put_jump(int label)
{
    put_name("jump");
    fprintf(out, ".L%d\n", label);
}

static void put_jump0(Operand condition, int label)
{
    put_name("jump0");
    put_operand(condition);
    fprintf(out, ", .L%d\n", label);
}

/* One operator, built from what the machine has. The same steps as in
   examples/machines.bit. */
static void put_operator(ExprKind kind, Operand to, Operand a, Operand b)
{
    static const char *const names[] = {
        [EXPR_NAND] = "nand", [EXPR_NOR] = "nor",
        [EXPR_NOT] = "not", [EXPR_AND] = "and", [EXPR_OR] = "or",
        [EXPR_ADD] = "add", [EXPR_SUB] = "sub",
        [EXPR_LEFT] = "shl", [EXPR_RIGHT] = "shr",
        [EXPR_MUL] = "mul", [EXPR_DIV] = "div", [EXPR_REST] = "rest",
        [EXPR_EQUAL] = "equal", [EXPR_LESS] = "less"
    };
    /* On the nor-machine everything is mirrored: 'own' is its instruction,
       'near' is own with a not behind it, 'far' has a not before each input. */
    ExprKind own = machine == MACHINE_NOR ? EXPR_NOR : EXPR_NAND;
    ExprKind near = machine == MACHINE_NOR ? EXPR_OR : EXPR_AND;
    ExprKind far = machine == MACHINE_NOR ? EXPR_AND : EXPR_OR;
    int has_it = machine == MACHINE_ALL
        || (machine == MACHINE_BOOL ? kind != EXPR_NAND && kind != EXPR_NOR
                                    : kind == own);

    if (kind == EXPR_GREATER) {         /* a > b is b < a */
        put_binary("less", to, b, a);
    } else if (kind > EXPR_OR) {        /* every machine has these */
        put_binary(names[kind], to, a, b);
    } else if (machine == MACHINE_BOOL && !has_it) {
        Operand t = new_place();
        put_binary(kind == EXPR_NAND ? "and" : "or", t, a, b);
        put_unary("not", to, t);
    } else if (has_it && kind == EXPR_NOT) {
        put_unary("not", to, a);
    } else if (has_it) {
        put_binary(names[kind], to, a, b);
    } else if (kind == EXPR_NOT) {
        put_binary(names[own], to, a, a);
    } else if (kind == near) {
        Operand t = new_place();
        put_binary(names[own], t, a, b);
        put_binary(names[own], to, t, t);
    } else if (kind == far) {
        Operand s = new_place(), t = new_place();
        put_binary(names[own], s, a, a);
        put_binary(names[own], t, b, b);
        put_binary(names[own], to, s, t);
    } else {                    /* the other of nand and nor */
        Operand t = new_place();
        put_operator(far, t, a, b);
        put_binary(names[own], to, t, t);
    }
}

static Operand put_expr(Expr *expr, const Operand *wanted, int simd);

static void put_call(Expr *call, const Operand *to)
{
    const Function *f = call->function;
    int copy = call_in_lanes(call, in_lanes);
    const char *before = "";
    const Var *param = f->params;

    for (Expr *arg = call->args; arg; arg = arg->next, param = param->next) {
        int simd = wants_simd(call, param, in_lanes);
        if (param->size) {
            arg->operand = variable(arg->var);
            continue;
        }
        /* A function that wants simd gets it, also for a plain value. */
        if (f->kind == USER_FUNCTION && simd && !is_simd(arg, in_lanes)) {
            arg->operand = new_place();
            put_expr(arg, &arg->operand, simd);
        } else {
            arg->operand = put_expr(arg, NULL, simd);
        }
    }
    wide = f->kind != USER_FUNCTION && (copy || call->reads_lanes);
    on_int = (f->kind == ANY || f->kind == ALL)
        && call->args->kind_of_value == IS_INT;
    put_name(f->kind == USER_FUNCTION ? "call" : f->name);
    if (to) {
        put_operand(*to);
        before = ", ";
    }
    if (f->kind == USER_FUNCTION) {
        fprintf(out, "%s%s%s", before, f->name, copy ? ".simd" : "");
        before = ", ";
    }
    for (Expr *arg = call->args; arg; arg = arg->next) {
        fputs(before, out);
        put_operand(arg->operand);
        before = ", ";
    }
    fputc('\n', out);
    wide = on_int = 0;
}

/* An instruction for one place of an array: a load or a store. */
static void put_place(const char *name, const Var *array, Operand a, Operand b,
                      Operand c)
{
    on_int = is_int_type(array->type);
    put_binary(name, a, b, c);
    on_int = 0;
}

/* ++ or --. With 'wanted' the answer says where its value is. */
static Operand put_step(Expr *step, int wanted)
{
    const Var *var = step->left->var;
    Operand from = variable(var), to = from, place = from, value = from;
    int array = step->left->kind == EXPR_INDEX;
    int simd = is_simd(step->left, in_lanes);

    if (array) {
        place = put_expr(step->left->left, NULL, 0);
        from = new_place();
        to = new_place();
        put_place("load", var, from, variable(var), place);
        value = step->old ? from : to;
    } else if (wanted && step->old) {
        value = new_place();
        wide = simd;
        put_unary_int("set", value, from);
    }
    wide = simd;
    on_int = 1;
    put_binary(step->up ? "add" : "sub", to, from, constant(1));
    wide = on_int = 0;
    if (array) {
        put_place("store", var, variable(var), place, to);
    } else if (wanted && !step->old) {
        value = new_place();
        wide = simd;
        put_unary_int("set", value, to);
    }
    wide = 0;
    return value;
}

/* Write what is needed to work out 'expr', and say where the answer is. With
   'wanted', it is always there. 'simd' says that simd is wanted. */
static Operand put_expr(Expr *expr, const Operand *wanted, int simd)
{
    Operand a, b = constant(0), to;

    switch (expr->kind) {
    case EXPR_LITERAL:
    case EXPR_NAME:
        a = expr->kind == EXPR_NAME ? variable(expr->var)
                                    : constant(expr->value);
        if (!wanted && !expr->copied)
            return a;
        if (!wanted) {          /* a ++ is going to change the variable */
            to = new_place();
            wide = is_simd(expr, in_lanes);
            on_int = expr->kind_of_value == IS_INT;
            put_unary("set", to, a);
            wide = on_int = 0;
            return to;
        }
        wide = simd;
        on_int = expr->kind_of_value == IS_INT;
        put_unary("set", *wanted, a);
        break;
    case EXPR_INDEX:
    case EXPR_STEP:
        if (expr->kind == EXPR_STEP) {
            a = put_step(expr, 1);
        } else {
            b = put_expr(expr->left, NULL, 0);
            a = wanted && !simd ? *wanted : new_place();
            put_place("load", expr->var, a, variable(expr->var), b);
            if (wanted && !simd)
                return a;
        }
        if (!wanted)
            return a;
        wide = simd;
        on_int = expr->kind_of_value == IS_INT;
        put_unary("set", *wanted, a);
        break;
    case EXPR_CALL:
        expr->reads_lanes = simd && reads(expr->function);
        to = wanted ? *wanted : new_place();
        /* A plain answer goes to every lane. */
        if (wanted && simd && !is_simd(expr, in_lanes)) {
            to = new_place();
            put_call(expr, &to);
            wide = 1;
            on_int = expr->kind_of_value == IS_INT;
            put_unary("set", *wanted, to);
            to = *wanted;
        } else {
            put_call(expr, &to);
        }
        wide = on_int = 0;
        return to;
    default:
        simd = simd || is_simd(expr, in_lanes);
        a = put_expr(expr->left, NULL, simd);
        if (expr->right)
            b = put_expr(expr->right, NULL, simd);
        to = wanted ? *wanted : new_place();
        wide = simd;
        /* A comparison works on int too, though its answer is a bit. */
        on_int = expr->left->kind_of_value == IS_INT;
        put_operator(expr->kind, to, a, b);
        wide = on_int = 0;
        return to;
    }
    wide = on_int = 0;
    return *wanted;
}

static void put_print(Stmt *stmt)
{
    for (Expr *arg = stmt->args; arg; arg = arg->next) {
        arg->operand = put_expr(arg, NULL, 0);
    }
    put_name("print");
    fputc('"', out);
    for (const char *s = stmt->format; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '\n')
            fputs("\\n", out);
        else if (c < 32 || c > 126 || c == '"' || c == '\\')
            fprintf(out, "\\%03o", c);
        else
            fputc(c, out);
    }
    fputc('"', out);
    for (Expr *arg = stmt->args; arg; arg = arg->next) {
        fputs(", ", out);
        put_operand(arg->operand);
    }
    fputc('\n', out);
}

static int returns_simd;        /* the function being written */

static void put_new_array(Assign *assign)
{
    const Var *var = assign->var;
    int i = 0;

    on_int = is_int_type(var->type);
    put_unary("array", variable(var), constant(var->size));
    on_int = 0;
    for (Expr *value = assign->value; value; value = value->next, i++)
        if (value->kind != EXPR_LITERAL || value->value != 0)
            put_place("store", var, variable(var), constant(i),
                      put_expr(value, NULL, 0));
}

static void put_new_value(Assign *assign)
{
    Operand x = variable(assign->var);

    if (assign->size) {
        put_new_array(assign);
    } else if (assign->index) {
        Operand place = put_expr(assign->index, NULL, 0);
        put_place("store", assign->var, x, place, put_expr(assign->value, NULL, 0));
    } else {
        put_expr(assign->value, &x,
                 in_lanes || is_simd_type(assign->var->type));
    }
}

static void put_statements(Stmt *stmt)
{
    for (; stmt; stmt = stmt->next) {
        int start, end;
        Operand x;

        line = stmt->pos.line;
        switch (stmt->kind) {
        case STMT_DECLARE:
        case STMT_ASSIGN:
            put_new_value(stmt->assign);
            break;
        case STMT_CALL:
            if (stmt->expr->function->type != TYPE_VOID)
                put_expr(stmt->expr, NULL, 0);
            else
                put_call(stmt->expr, NULL);
            break;
        case STMT_RETURN:
            if (stmt->expr) {
                /* A constant does not say that it is an int, and a plain value
                   not that it is for every lane. A place does. */
                int plain = returns_simd && !is_simd(stmt->expr, in_lanes);
                if (plain || (stmt->expr->kind == EXPR_LITERAL
                              && stmt->expr->kind_of_value == IS_INT)) {
                    x = new_place();
                    put_expr(stmt->expr, &x, returns_simd);
                } else {
                    x = put_expr(stmt->expr, NULL, returns_simd);
                }
                put_name("ret");
                put_operand(x);
                fputc('\n', out);
            } else {
                show_line();
                fputs("    ret\n", out);
            }
            break;
        case STMT_IF:
            start = new_label();
            x = put_expr(stmt->expr, NULL, 0);
            put_jump0(x, start);
            put_statements(stmt->body);
            if (stmt->has_else) {
                end = new_label();
                put_jump(end);
                put_label(start);
                put_statements(stmt->otherwise);
                put_label(end);
            } else {
                put_label(start);
            }
            break;
        case STMT_WHILE:
        case STMT_FOR:
            put_statements(stmt->start);
            start = new_label();
            end = new_label();
            show_line();
            put_label(start);
            x = put_expr(stmt->expr, NULL, 0);
            put_jump0(x, end);
            put_statements(stmt->body);
            line = stmt->pos.line;
            put_statements(stmt->step);
            put_jump(start);
            put_label(end);
            break;
        case STMT_STEP:
            put_step(stmt->expr, 0);
            break;
        case STMT_DO:
            start = new_label();
            end = new_label();
            show_line();
            put_label(start);
            put_statements(stmt->body);
            line = stmt->expr->pos.line;
            x = put_expr(stmt->expr, NULL, 0);
            put_jump0(x, end);
            put_jump(start);
            put_label(end);
            break;
        case STMT_PRINTF:
            put_print(stmt);
            break;
        }
    }
}

static void put_function(Function *f)
{
    current = f;
    place_count = 0;
    returns_simd = in_lanes || is_simd_type(f->type);
    line = f->pos.line;
    shown_line = 0;
    show_line();
    fprintf(out, "%s%s:", f->name, in_lanes ? ".simd" : "");
    for (const Var *p = f->params; p; p = p->next) {
        fputs(p == f->params ? " " : ", ", out);
        fputs(is_int_type(p->type) ? "int " : "", out);
        fputs(p->size ? "array " : "", out);
        put_operand(variable(p));
    }
    fputc('\n', out);
    put_statements(f->body);
    if (f->type == TYPE_VOID) {
        line = f->end.line;
        show_line();
        fputs("    ret\n", out);
    }
}

void list_program(Function *program, Machine which, FILE *file)
{
    static const char *const names[] = {
        [MACHINE_NAND] = "nand", [MACHINE_NOR] = "nor",
        [MACHINE_BOOL] = "bool", [MACHINE_ALL] = "all"
    };

    out = file;
    machine = which;
    label_count = 0;
    fprintf(out, "; machine: %s\n", names[which]);
    if (uses_simd)
        fputs("\n    .simd\n", out);
    if (uses_int)
        fputs(uses_simd ? "    .int" : "\n    .int", out);
    if (int_need.bits)
        fprintf(out, " %d, %s", int_need.bits, int_need.typed);
    if (uses_int)
        fputc('\n', out);
    for (Function *f = program; f; f = f->next) {
        put_function(f);
        in_lanes = f->lanes_too;
        if (in_lanes)
            put_function(f);
        in_lanes = 0;
    }
}
