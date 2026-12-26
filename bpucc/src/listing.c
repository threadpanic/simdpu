/* Writes a program as a list of simple machine instructions, for reading.

   A name between [ ] is a place that holds one bit. [.1], [.2], ... are places
   the compiler adds. The place on the left gets the answer:

       set [x], 0            nand [x], [a], [b]     (also nor, and, or)
       not [x], [a]          call [x], f, [a], [b]
       getbit [x]            putbit [a]
       jump .L1              jump0 [a], .L1         (jump when a is 0)
       ret [a]               print "text", [a]

   .simd says that there are lanes; how many is chosen when it runs. With a v in
   front (vnand, vset, ...) an instruction happens in every lane. A plain bit it
   reads is the same for all lanes. A function that runs in every lane is written once more,
   as f.simd.

   Which of nand, nor, not, and, or appear depends on the machine. */
#include "ast.h"

#include <string.h>

static FILE *out;
static Machine machine;
static Function *current;
static int place_count, label_count;
static int in_lanes;            /* writing the copy for all lanes */
static int wide;                /* the next instruction works on all lanes */

static Operand constant(int value)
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
        fprintf(out, "%d", x.constant);
    }
}

static void put_name(const char *name)
{
    fprintf(out, wide ? "    v%-5s " : "    %-6s ", name);
}

static void put_unary(const char *name, Operand to, Operand a)
{
    put_name(name);
    put_operand(to);
    fputs(", ", out);
    put_operand(a);
    fputc('\n', out);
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
        [EXPR_NOT] = "not", [EXPR_AND] = "and", [EXPR_OR] = "or"
    };
    /* On the nor-machine everything is mirrored: 'own' is its instruction,
       'near' is own with a not behind it, 'far' has a not before each input. */
    ExprKind own = machine == MACHINE_NOR ? EXPR_NOR : EXPR_NAND;
    ExprKind near = machine == MACHINE_NOR ? EXPR_OR : EXPR_AND;
    ExprKind far = machine == MACHINE_NOR ? EXPR_AND : EXPR_OR;
    int has_it = machine == MACHINE_ALL
        || (machine == MACHINE_BOOL ? kind != EXPR_NAND && kind != EXPR_NOR
                                    : kind == own);

    if (machine == MACHINE_BOOL && !has_it) {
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

    for (Expr *arg = call->args; arg; arg = arg->next, param = param->next)
        arg->operand = put_expr(arg, NULL, copy || param->type == TYPE_SIMD);
    wide = f->kind != USER_FUNCTION && (copy || call->reads_lanes);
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
    wide = 0;
}

/* Write what is needed to work out 'expr', and say where the answer is. With
   'wanted', it is always there. 'simd' says that a simd bit is wanted. */
static Operand put_expr(Expr *expr, const Operand *wanted, int simd)
{
    Operand a, b = constant(0), to;

    switch (expr->kind) {
    case EXPR_LITERAL:
    case EXPR_NAME:
        a = expr->kind == EXPR_NAME ? variable(expr->var)
                                    : constant(expr->value);
        if (!wanted)
            return a;
        wide = simd;
        put_unary("set", *wanted, a);
        break;
    case EXPR_CALL:
        expr->reads_lanes = simd && expr->function->kind == GETBIT;
        to = wanted ? *wanted : new_place();
        /* A plain answer for a simd bit goes to every lane. */
        if (wanted && simd && !is_simd(expr, in_lanes)) {
            to = new_place();
            put_call(expr, &to);
            wide = 1;
            put_unary("set", *wanted, to);
            to = *wanted;
        } else {
            put_call(expr, &to);
        }
        wide = 0;
        return to;
    default:
        simd = simd || is_simd(expr, in_lanes);
        a = put_expr(expr->left, NULL, simd);
        if (expr->right)
            b = put_expr(expr->right, NULL, simd);
        to = wanted ? *wanted : new_place();
        wide = simd;
        put_operator(expr->kind, to, a, b);
        wide = 0;
        return to;
    }
    wide = 0;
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

static void put_statements(Stmt *stmt)
{
    for (; stmt; stmt = stmt->next) {
        int start, end;
        Operand x;

        switch (stmt->kind) {
        case STMT_DECLARE:
        case STMT_ASSIGN:
            x = variable(stmt->assign->var);
            put_expr(stmt->assign->value, &x,
                     in_lanes || stmt->assign->var->type == TYPE_SIMD);
            break;
        case STMT_CALL:
            if (stmt->expr->function->type != TYPE_VOID)
                put_expr(stmt->expr, NULL, 0);
            else
                put_call(stmt->expr, NULL);
            break;
        case STMT_RETURN:
            if (stmt->expr) {
                x = put_expr(stmt->expr, NULL, returns_simd);
                put_name("ret");
                put_operand(x);
                fputc('\n', out);
            } else {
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
            start = new_label();
            end = new_label();
            put_label(start);
            x = put_expr(stmt->expr, NULL, 0);
            put_jump0(x, end);
            put_statements(stmt->body);
            put_jump(start);
            put_label(end);
            break;
        case STMT_DO:
            start = new_label();
            end = new_label();
            put_label(start);
            put_statements(stmt->body);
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
    returns_simd = in_lanes || f->type == TYPE_SIMD;
    fprintf(out, "\n%s%s:", f->name, in_lanes ? ".simd" : "");
    for (const Var *p = f->params; p; p = p->next) {
        fputs(p == f->params ? " " : ", ", out);
        put_operand(variable(p));
    }
    fputc('\n', out);
    put_statements(f->body);
    if (f->type == TYPE_VOID)
        fputs("    ret\n", out);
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
    for (Function *f = program; f; f = f->next) {
        put_function(f);
        in_lanes = f->lanes_too;
        if (in_lanes)
            put_function(f);
        in_lanes = 0;
    }
}
