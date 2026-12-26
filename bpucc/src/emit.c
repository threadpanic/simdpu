/* Writes a program as C.

   C does not say in which order it calls f and g in h(f(), g()). Here it is
   always left to right. So every call gets its own line, and its answer goes
   into a new constant (r1, r2, ...) that the rest of the expression uses.
   What is left has no side effects, so its order does not matter.

   Loops become for (;;) with a return or break, because C lets a compiler
   assume that other loops end.

   A simd bit is a row of 64-bit words, one bit for each lane. A function that
   runs in every lane is written a second time, with simd for every bit. */
#include "ast.h"

#include <string.h>

static FILE *out;
static int depth;
static int result_count;
static int in_lanes;            /* writing the copy for all lanes */

static const char prologue[] =
    "#include <ctype.h>\n"
    "#include <stdio.h>\n"
    "#include <stdlib.h>\n"
    "#include <string.h>\n"
    "\n"
    "typedef _Bool bit;\n"
    "\n"
    "static inline void stop(const char *message)\n"
    "{\n"
    "    fflush(stdout);\n"
    "    fprintf(stderr, \"\\n%s\\n\", message);\n"
    "    exit(2);\n"
    "}\n"
    "\n"
    "static inline bit getbit(void)\n"
    "{\n"
    "    int c;\n"
    "    fflush(stdout);\n"
    "    do {\n"
    "        c = getchar();\n"
    "    } while (isspace(c));\n"
    "    if (c == EOF)\n"
    "        stop(\"getbit: there is no more input\");\n"
    "    if (c != '0' && c != '1')\n"
    "        stop(\"getbit: the input must be 0 or 1\");\n"
    "    return c == '1';\n"
    "}\n"
    "\n"
    "static inline void putbit(bit b)\n"
    "{\n"
    "    putchar(b ? '1' : '0');\n"
    "}\n";

/* Only for programs with simd. The number of lanes comes from the command line,
   so a simd has room for the most there can be, and uses what it needs. */
static const char simd_prologue[] =
    "\n"
    "enum { MAX_LANES = 512 };\n"
    "static int lanes = 1, words = 1;    /* there are 64 lanes in a word */\n"
    "typedef struct { unsigned long long w[MAX_LANES / 64]; } simd;\n"
    "typedef struct { char text[MAX_LANES + 1]; } simd_text;\n"
    "\n"
    "/* Take '-simd 8' out of the parameters. */\n"
    "static void read_lanes(int *argc, char **argv)\n"
    "{\n"
    "    char *end;\n"
    "    if (*argc < 2 || strcmp(argv[1], \"-simd\"))\n"
    "        return;\n"
    "    lanes = *argc > 2 ? (int)strtol(argv[2], &end, 10) : 0;\n"
    "    if (lanes < 1 || lanes > MAX_LANES || *end)\n"
    "        stop(\"-simd needs the number of lanes, 1 to 512\");\n"
    "    words = (lanes + 63) / 64;\n"
    "    for (int i = 3; i <= *argc; i++)\n"
    "        argv[i - 2] = argv[i];\n"
    "    *argc -= 2;\n"
    "}\n"
    "\n"
    "/* the same bit in every lane */\n"
    "static inline simd all(bit b)\n"
    "{\n"
    "    simd x;\n"
    "    for (int i = 0; i < words; i++)\n"
    "        x.w[i] = b ? ~0ull : 0;\n"
    "    return x;\n"
    "}\n"
    "\n"
    "static inline simd_text show(simd x)\n"
    "{\n"
    "    simd_text t;\n"
    "    for (int i = 0; i < lanes; i++)\n"
    "        t.text[i] = x.w[i / 64] >> i % 64 & 1 ? '1' : '0';\n"
    "    t.text[lanes] = 0;\n"
    "    return t;\n"
    "}\n"
    "\n"
    "/* one bit for every lane */\n"
    "static inline simd getbit_simd(void)\n"
    "{\n"
    "    simd x = all(0);\n"
    "    for (int i = 0; i < lanes; i++)\n"
    "        x.w[i / 64] |= (unsigned long long)getbit() << i % 64;\n"
    "    return x;\n"
    "}\n"
    "\n"
    "static inline void putbit_simd(simd x)\n"
    "{\n"
    "    puts(show(x).text);\n"
    "}\n"
    "\n"
    "/* a function that does one word at a time */\n"
    "#define EACH_WORD(formula) \\\n"
    "    { for (int i = 0; i < words; i++) a.w[i] = formula; return a; }\n";

/* Each machine as C. A function that uses C's own operators is an instruction
   of the machine; all others are built from those. */
typedef struct {
    const char *name;
    const char *functions;
    const char *simd_functions;
} MachineText;

static const MachineText machines[] = {
    [MACHINE_NAND] = { "nand",
        "\n"
        "/* the only instruction */\n"
        "static inline bit from_nand_nand(bit a, bit b) { return !(a && b); }\n"
        "\n"
        "/* built from it */\n"
        "static inline bit from_nand_not(bit a) { return from_nand_nand(a, a); }\n"
        "static inline bit from_nand_and(bit a, bit b) { return from_nand_not(from_nand_nand(a, b)); }\n"
        "static inline bit from_nand_or(bit a, bit b) { return from_nand_nand(from_nand_not(a), from_nand_not(b)); }\n"
        "static inline bit from_nand_nor(bit a, bit b) { return from_nand_not(from_nand_or(a, b)); }\n",
        "\n"
        "static inline simd simd_from_nand_nand(simd a, simd b) EACH_WORD(~(a.w[i] & b.w[i]))\n"
        "static inline simd simd_from_nand_not(simd a) { return simd_from_nand_nand(a, a); }\n"
        "static inline simd simd_from_nand_and(simd a, simd b) { return simd_from_nand_not(simd_from_nand_nand(a, b)); }\n"
        "static inline simd simd_from_nand_or(simd a, simd b) { return simd_from_nand_nand(simd_from_nand_not(a), simd_from_nand_not(b)); }\n"
        "static inline simd simd_from_nand_nor(simd a, simd b) { return simd_from_nand_not(simd_from_nand_or(a, b)); }\n"
    },
    [MACHINE_NOR] = { "nor",
        "\n"
        "/* the only instruction */\n"
        "static inline bit from_nor_nor(bit a, bit b) { return !(a || b); }\n"
        "\n"
        "/* built from it */\n"
        "static inline bit from_nor_not(bit a) { return from_nor_nor(a, a); }\n"
        "static inline bit from_nor_or(bit a, bit b) { return from_nor_not(from_nor_nor(a, b)); }\n"
        "static inline bit from_nor_and(bit a, bit b) { return from_nor_nor(from_nor_not(a), from_nor_not(b)); }\n"
        "static inline bit from_nor_nand(bit a, bit b) { return from_nor_not(from_nor_and(a, b)); }\n",
        "\n"
        "static inline simd simd_from_nor_nor(simd a, simd b) EACH_WORD(~(a.w[i] | b.w[i]))\n"
        "static inline simd simd_from_nor_not(simd a) { return simd_from_nor_nor(a, a); }\n"
        "static inline simd simd_from_nor_or(simd a, simd b) { return simd_from_nor_not(simd_from_nor_nor(a, b)); }\n"
        "static inline simd simd_from_nor_and(simd a, simd b) { return simd_from_nor_nor(simd_from_nor_not(a), simd_from_nor_not(b)); }\n"
        "static inline simd simd_from_nor_nand(simd a, simd b) { return simd_from_nor_not(simd_from_nor_and(a, b)); }\n"
    },
    [MACHINE_BOOL] = { "bool",
        "\n"
        "/* the three instructions */\n"
        "static inline bit from_bool_not(bit a) { return !a; }\n"
        "static inline bit from_bool_and(bit a, bit b) { return a && b; }\n"
        "static inline bit from_bool_or(bit a, bit b) { return a || b; }\n"
        "\n"
        "/* built from them */\n"
        "static inline bit from_bool_nand(bit a, bit b) { return from_bool_not(from_bool_and(a, b)); }\n"
        "static inline bit from_bool_nor(bit a, bit b) { return from_bool_not(from_bool_or(a, b)); }\n",
        "\n"
        "static inline simd simd_from_bool_not(simd a) EACH_WORD(~a.w[i])\n"
        "static inline simd simd_from_bool_and(simd a, simd b) EACH_WORD(a.w[i] & b.w[i])\n"
        "static inline simd simd_from_bool_or(simd a, simd b) EACH_WORD(a.w[i] | b.w[i])\n"
        "static inline simd simd_from_bool_nand(simd a, simd b) { return simd_from_bool_not(simd_from_bool_and(a, b)); }\n"
        "static inline simd simd_from_bool_nor(simd a, simd b) { return simd_from_bool_not(simd_from_bool_or(a, b)); }\n"
    },
    [MACHINE_ALL] = { "all",
        "\n"
        "/* all five are instructions */\n"
        "static inline bit from_all_not(bit a) { return !a; }\n"
        "static inline bit from_all_and(bit a, bit b) { return a && b; }\n"
        "static inline bit from_all_or(bit a, bit b) { return a || b; }\n"
        "static inline bit from_all_nand(bit a, bit b) { return !(a && b); }\n"
        "static inline bit from_all_nor(bit a, bit b) { return !(a || b); }\n",
        "\n"
        "static inline simd simd_from_all_not(simd a) EACH_WORD(~a.w[i])\n"
        "static inline simd simd_from_all_and(simd a, simd b) EACH_WORD(a.w[i] & b.w[i])\n"
        "static inline simd simd_from_all_or(simd a, simd b) EACH_WORD(a.w[i] | b.w[i])\n"
        "static inline simd simd_from_all_nand(simd a, simd b) EACH_WORD(~(a.w[i] & b.w[i]))\n"
        "static inline simd simd_from_all_nor(simd a, simd b) EACH_WORD(~(a.w[i] | b.w[i]))\n"
    }
};

static const MachineText *machine;

static void indent(void)
{
    fprintf(out, "%*s", depth * 4, "");
}

static void emit_variable(const Var *var)
{
    fprintf(out, "v%d_%s", var->number, var->name);
}

static void emit_call_start(const Expr *call)
{
    const Function *f = call->function;
    int copy = call_in_lanes(call, in_lanes) || call->reads_lanes;

    if (f->kind == USER_FUNCTION)
        fprintf(out, "%s_%s(", copy ? "simd_f" : "f", f->name);
    else
        fprintf(out, "%s%s(", f->name, copy ? "_simd" : "");
}

/* Is this argument wanted as simd? */
static int wants_simd(const Expr *call, const Var *param)
{
    return param->type == TYPE_SIMD || call_in_lanes(call, in_lanes);
}

static void emit_value(const Expr *expr, int simd);

static void emit_args(const Expr *call)
{
    const Var *param = call->function->params;
    for (Expr *arg = call->args; arg; arg = arg->next, param = param->next) {
        emit_value(arg, wants_simd(call, param));
        if (arg->next)
            fputs(", ", out);
    }
}

static void emit_calls(Expr *expr, int simd);

static void emit_calls_in_args(Expr *call)
{
    const Var *param = call->function->params;
    for (Expr *arg = call->args; arg; arg = arg->next, param = param->next)
        emit_calls(arg, wants_simd(call, param));
}

/* Write a line for every call inside 'expr', from left to right. In a call,
   'value' becomes the number of the constant that holds its answer. 'simd' says
   that a simd bit is wanted; then a getbit() reads one bit for every lane. */
static void emit_calls(Expr *expr, int simd)
{
    simd = simd || is_simd(expr, in_lanes);
    if (expr->left)
        emit_calls(expr->left, simd);
    if (expr->right)
        emit_calls(expr->right, simd);
    if (expr->kind == EXPR_CALL) {
        emit_calls_in_args(expr);
        expr->reads_lanes = simd && expr->function->kind == GETBIT;
        expr->value = ++result_count;
        indent();
        fprintf(out, "const %s r%d = ", is_simd(expr, in_lanes) ? "simd" : "bit",
                expr->value);
        emit_call_start(expr);
        emit_args(expr);
        fputs(");\n", out);
    }
}

/* Write 'expr' itself. Its calls have been written already. */
static void emit_value(const Expr *expr, int simd)
{
    static const char *const operators[] = {
        [EXPR_NAND] = "nand", [EXPR_NOR] = "nor",
        [EXPR_NOT] = "not", [EXPR_AND] = "and", [EXPR_OR] = "or"
    };
    int spread = simd && !expr->left && !is_simd(expr, in_lanes);

    if (spread)
        fputs("all(", out);
    switch (expr->kind) {
    case EXPR_LITERAL:
        fputc(expr->value ? '1' : '0', out);
        break;
    case EXPR_NAME:
        emit_variable(expr->var);
        break;
    case EXPR_CALL:
        fprintf(out, "r%d", expr->value);
        break;
    case EXPR_NAND:
    case EXPR_NOR:
    case EXPR_NOT:
    case EXPR_AND:
    case EXPR_OR:
        simd = simd || is_simd(expr, in_lanes);
        fprintf(out, "%sfrom_%s_%s(", simd ? "simd_" : "", machine->name,
                operators[expr->kind]);
        emit_value(expr->left, simd);
        if (expr->right) {
            fputs(", ", out);
            emit_value(expr->right, simd);
        }
        fputc(')', out);
        break;
    }
    if (spread)
        fputc(')', out);
}

static const char *type_name(Type type)
{
    return type == TYPE_VOID ? "void"
         : type == TYPE_SIMD || in_lanes ? "simd" : "bit";
}

static void emit_assign(Assign *assign, int declare)
{
    int simd = in_lanes || assign->var->type == TYPE_SIMD;

    emit_calls(assign->value, simd);
    indent();
    if (declare)
        fprintf(out, "%s ", type_name(assign->var->type));
    emit_variable(assign->var);
    fputs(" = ", out);
    emit_value(assign->value, simd);
    fputs(";\n", out);
}

/* The text was checked: every %b and %d has its bit. */
static void emit_printf(Stmt *stmt)
{
    const Expr *arg = stmt->args;

    for (Expr *a = stmt->args; a; a = a->next)
        emit_calls(a, 0);
    indent();
    fputs("printf(\"", out);
    for (const char *s = stmt->format; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '%') {
            s++;
            if (*s == '%') {
                fputs("%%", out);
            } else {
                fputs(is_simd(arg, in_lanes) ? "%s" : "%d", out);
                arg = arg->next;
            }
        } else if (c == '\n') {
            fputs("\\n", out);
        } else if (c < 32 || c > 126 || strchr("\"\\?", c)) {
            fprintf(out, "\\%03o", c);
        } else {
            fputc(c, out);
        }
    }
    fputc('"', out);
    for (arg = stmt->args; arg; arg = arg->next) {
        int simd = is_simd(arg, in_lanes);
        fputs(simd ? ", show(" : ", ", out);
        emit_value(arg, 0);
        fputs(simd ? ").text" : "", out);
    }
    fputs(");\n", out);
}

static void emit_break_unless(Expr *condition)
{
    emit_calls(condition, 0);
    indent();
    fputs("if (", out);
    emit_value(condition, 0);
    fputs(") { } else break;\n", out);
}

static void open_block(const char *text)
{
    indent();
    fputs(text, out);
    depth++;
}

static void close_block(void)
{
    depth--;
    indent();
    fputs("}\n", out);
}

static int returns_simd;        /* the function being written */

static void emit_statements(Stmt *stmt)
{
    for (; stmt; stmt = stmt->next) {
        switch (stmt->kind) {
        case STMT_DECLARE:
            emit_assign(stmt->assign, 1);
            break;
        case STMT_ASSIGN:
            emit_assign(stmt->assign, 0);
            break;
        case STMT_CALL:
            emit_calls_in_args(stmt->expr);
            indent();
            emit_call_start(stmt->expr);
            emit_args(stmt->expr);
            fputs(");\n", out);
            break;
        case STMT_RETURN:
            if (stmt->expr)
                emit_calls(stmt->expr, returns_simd);
            indent();
            fputs("return", out);
            if (stmt->expr) {
                fputc(' ', out);
                emit_value(stmt->expr, returns_simd);
            }
            fputs(";\n", out);
            break;
        case STMT_IF:
            emit_calls(stmt->expr, 0);
            indent();
            fputs("if (", out);
            emit_value(stmt->expr, 0);
            fputs(") {\n", out);
            depth++;
            emit_statements(stmt->body);
            if (stmt->has_else) {
                depth--;
                open_block("} else {\n");
                emit_statements(stmt->otherwise);
            }
            close_block();
            break;
        case STMT_WHILE:
            open_block("for (;;) {\n");
            emit_break_unless(stmt->expr);
            emit_statements(stmt->body);
            close_block();
            break;
        case STMT_DO:
            open_block("for (;;) {\n");
            emit_statements(stmt->body);
            emit_break_unless(stmt->expr);
            close_block();
            break;
        case STMT_PRINTF:
            emit_printf(stmt);
            break;
        }
    }
}

static void emit_head(const Function *f)
{
    fprintf(out, "static %s %s_%s(", type_name(f->type),
            in_lanes ? "simd_f" : "f", f->name);
    if (!f->params)
        fputs("void", out);
    for (const Var *p = f->params; p; p = p->next) {
        fprintf(out, "%s ", type_name(p->type));
        emit_variable(p);
        if (p->next)
            fputs(", ", out);
    }
    fputc(')', out);
}

/* C's own main: reads the parameters from the command line, and turns the
   bit that comes back into an exit status. For a shell 0 means "it worked",
   so true becomes 0 and false becomes 1. */
static void emit_c_main(const Function *f)
{
    int count = 0;

    fputs("\nint main(int argc, char **argv)\n{\n", out);
    for (const Var *p = f->params; p; p = p->next)
        count++;
    if (uses_simd)
        fputs("    read_lanes(&argc, argv);\n", out);
    else
        fputs("    if (argc > 1 && !strcmp(argv[1], \"-simd\"))\n"
              "        stop(\"this program has no simd, so no lanes\");\n", out);
    fprintf(out, "    int ok = argc == %d;\n", count + 1);
    fputs("    for (int i = 1; i < argc; i++)\n"
          "        ok = ok && (!strcmp(argv[i], \"0\")"
          " || !strcmp(argv[i], \"1\"));\n"
          "    if (!ok)\n        stop(\"usage: this program takes ", out);
    if (count == 0)
        fputs("no parameters", out);
    for (const Var *p = f->params; p; p = p->next)
        fprintf(out, "%s%s", p->name, p->next ? " " : "");
    if (count > 0)
        fputs(", each 0 or 1", out);
    fputs("\");\n    ", out);
    if (f->type == TYPE_BIT)
        fputs("const bit result = ", out);
    fputs("f_main(", out);
    for (int i = 1; i <= count; i++)
        fprintf(out, "%sargv[%d][0] == '1'", i > 1 ? ", " : "", i);
    fputs(");\n"
          "    if (fflush(stdout) || ferror(stdout))\n"
          "        stop(\"the output could not be written\");\n", out);
    fputs(f->type == TYPE_BIT ? "    return result ? 0 : 1;\n}\n"
                              : "    return 0;\n}\n", out);
}

static void emit_function(const Function *f)
{
    fputc('\n', out);
    emit_head(f);
    fputs("\n{\n", out);
    returns_simd = in_lanes || f->type == TYPE_SIMD;
    depth = 1;
    emit_statements(f->body);
    depth = 0;
    fputs("}\n", out);
}

/* Do this for every function, and again for those that need a copy. */
static void for_all_functions(Function *program,
                              void (*write)(const Function *f))
{
    for (Function *f = program; f; f = f->next) {
        write(f);
        in_lanes = f->lanes_too;
        if (in_lanes)
            write(f);
        in_lanes = 0;
    }
}

static void emit_head_line(const Function *f)
{
    emit_head(f);
    fputs(";\n", out);
}

void emit_program(Function *program, Machine which, FILE *file)
{
    out = file;
    machine = &machines[which];
    fputs(prologue, out);
    if (uses_simd)
        fputs(simd_prologue, out);
    fputs(machine->functions, out);
    if (uses_simd)
        fputs(machine->simd_functions, out);
    fputc('\n', out);
    for_all_functions(program, emit_head_line);
    for_all_functions(program, emit_function);
    emit_c_main(find_function(program, "main"));
}
