/* Writes a program as C.

   C does not say in which order it calls f and g in h(f(), g()). Here it is
   always left to right. So every call gets its own line, and its answer goes
   into a new constant (r1, r2, ...) that the rest of the expression uses. So
   does a division, which can stop the program. What is left has no side effects,
   so its order does not matter.

   Loops become for (;;) with a return or break, because C lets a compiler
   assume that other loops end.

   A simd bit is a row of 64-bit words, one bit for each lane. An int is one such
   word, and a simd int a row of them, one for each lane. A function that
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

/* Only for programs with simd or int. */
static const char switch_prologue[] =
    "\n"
    "/* Take '-simd 8' or '-int 16' out of the parameters and return the number,\n"
    "   or 'usual' when it is not there. */\n"
    "static int take_switch(int *argc, char **argv, const char *name, int most,\n"
    "                       int usual, const char *message)\n"
    "{\n"
    "    for (int i = 1; i < *argc && i <= 3; i += 2) {\n"
    "        char *end = \"\";\n"
    "        if (!strcmp(argv[i], name)) {\n"
    "            long n = i + 1 < *argc ? strtol(argv[i + 1], &end, 10) : 0;\n"
    "            if (n < 1 || n > most || *end)\n"
    "                stop(message);\n"
    "            for (*argc -= 2; i <= *argc; i++)\n"
    "                argv[i] = argv[i + 2];\n"
    "            return (int)n;\n"
    "        }\n"
    "        if (strcmp(argv[i], \"-simd\") && strcmp(argv[i], \"-int\"))\n"
    "            break;\n"
    "    }\n"
    "    return usual;\n"
    "}\n";

/* Only for programs with simd. The number of lanes comes from the command line,
   so a simd has room for the most there can be, and uses what it needs. */
static const char simd_prologue[] =
    "\n"
    "enum { MAX_LANES = 1024 };\n"
    "static int lanes = 1, words = 1;    /* there are 64 lanes in a word */\n"
    "typedef struct { unsigned long long w[MAX_LANES / 64]; } simd;\n"
    "typedef struct { char text[MAX_LANES + 1]; } simd_text;\n"
    "\n"
    "/* the same bit in every lane */\n"
    "static inline simd spread(bit b)\n"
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
    "    simd x = spread(0);\n"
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
    "/* is there a lane in which x has this bit? */\n"
    "static inline bit has(simd x, bit b)\n"
    "{\n"
    "    unsigned long long found = 0;\n"
    "    for (int i = 0; i < words; i++) {\n"
    "        unsigned long long w = b ? x.w[i] : ~x.w[i];\n"
    "        if (i == words - 1 && lanes % 64)\n"
    "            w &= (1ull << lanes % 64) - 1;\n"
    "        found |= w;\n"
    "    }\n"
    "    return found != 0;\n"
    "}\n"
    "\n"
    "static inline bit any(simd x) { return has(x, 1); }\n"
    "static inline bit all(simd x) { return !has(x, 0); }\n"
    "\n"
    "/* a function that does one word at a time */\n"
    "#define EACH_WORD(formula) \\\n"
    "    { for (int i = 0; i < words; i++) a.w[i] = formula; return a; }\n";

/* Only for programs with int. Its width comes from the command line too. It is
   kept in 64 bits, and the bits above the width are copies of the highest one,
   the sign. The logical operators keep it that way; the others need fit(). */
static const char int_prologue[] =
    "\n"
    "static int width;\n"
    "typedef long long integer;\n"
    "typedef struct { char text[65]; } int_text;\n"
    "\n"
    "/* Keep the lowest 'width' bits. The highest of those is the sign. */\n"
    "static inline integer fit(unsigned long long n)\n"
    "{\n"
    "    return (integer)(n << (64 - width)) >> (64 - width);\n"
    "}\n"
    "\n"
    "static inline integer add(integer a, integer b)\n"
    "{\n"
    "    return fit((unsigned long long)a + (unsigned long long)b);\n"
    "}\n"
    "\n"
    "static inline integer subtract(integer a, integer b)\n"
    "{\n"
    "    return fit((unsigned long long)a - (unsigned long long)b);\n"
    "}\n"
    "\n"
    "/* Shift by 'width' or more, and nothing is left. There are no negative\n"
    "   steps: those are very big numbers here. */\n"
    "static inline integer left(integer a, integer steps)\n"
    "{\n"
    "    return steps < 0 || steps >= width ? 0 : fit((unsigned long long)a << steps);\n"
    "}\n"
    "\n"
    "/* The sign moves in from the left. */\n"
    "static inline integer right(integer a, integer steps)\n"
    "{\n"
    "    return a >> (steps < 0 || steps >= width ? 63 : steps);\n"
    "}\n"
    "\n"
    "static inline integer multiply(integer a, integer b)\n"
    "{\n"
    "    return fit((unsigned long long)a * (unsigned long long)b);\n"
    "}\n"
    "\n"
    "/* Rounds towards 0, as C does. The lowest number has no opposite, so\n"
    "   dividing by -1 is a case of its own. */\n"
    "static inline integer divide(integer a, integer b)\n"
    "{\n"
    "    if (b == 0)\n"
    "        stop(\"this program divides by zero\");\n"
    "    return b == -1 ? subtract(0, a) : fit((unsigned long long)(a / b));\n"
    "}\n"
    "\n"
    "static inline integer rest(integer a, integer b)\n"
    "{\n"
    "    if (b == 0)\n"
    "        stop(\"this program divides by zero\");\n"
    "    return b == -1 ? 0 : a % b;\n"
    "}\n"
    "\n"
    "/* Which place of an array is meant? It must be there. */\n"
    "static inline integer at(integer i, integer size, const char *name)\n"
    "{\n"
    "    if (i >= 0 && i < size)\n"
    "        return i;\n"
    "    fflush(stdout);\n"
    "    fprintf(stderr, \"\\nthere is no %s[%lld], only %s[0] to %s[%lld]\\n\",\n"
    "            name, i, name, name, size - 1);\n"
    "    exit(2);\n"
    "}\n"
    "\n"
    "static inline bit equal(integer a, integer b) { return a == b; }\n"
    "static inline bit less(integer a, integer b) { return a < b; }\n"
    "static inline bit any_int(integer a) { return a != 0; }\n"
    "static inline bit all_int(integer a) { return a == -1; }\n"
    "\n"
    "/* the bits of a number */\n"
    "static inline int_text show_int(integer a)\n"
    "{\n"
    "    int_text t;\n"
    "    for (int i = 0; i < width; i++)\n"
    "        t.text[i] = a >> (width - 1 - i) & 1 ? '1' : '0';\n"
    "    t.text[width] = 0;\n"
    "    return t;\n"
    "}\n"
    "\n"
    "/* Add a digit to a number that may be as low as the lowest there is. */\n"
    "static inline integer next_digit(integer n, int negative, int digit)\n"
    "{\n"
    "    const integer lowest = fit(1ull << (width - 1));\n"
    "    if (lowest + digit > 0 || n < (lowest + digit) / 10\n"
    "        || (n * 10 - digit == lowest && !negative))\n"
    "        stop(\"this number does not fit in an int, see -int\");\n"
    "    return n * 10 - digit;\n"
    "}\n"
    "\n"
    "static inline integer getint(void)\n"
    "{\n"
    "    int c, negative;\n"
    "    integer n = 0;\n"
    "    fflush(stdout);\n"
    "    do {\n"
    "        c = getchar();\n"
    "    } while (isspace(c));\n"
    "    negative = c == '-';\n"
    "    if (negative)\n"
    "        c = getchar();\n"
    "    if (c == EOF)\n"
    "        stop(\"getint: there is no more input\");\n"
    "    if (!isdigit(c))\n"
    "        stop(\"getint: the input must be a number\");\n"
    "    for (; isdigit(c); c = getchar())\n"
    "        n = next_digit(n, negative, c - '0');\n"
    "    ungetc(c, stdin);\n"
    "    return negative ? n : -n;\n"
    "}\n"
    "\n"
    "static inline void putint(integer a)\n"
    "{\n"
    "    printf(\"%lld\", a);\n"
    "}\n";

/* Only for programs with an int parameter for main. */
static const char parameter_prologue[] =
    "\n"
    "/* Is this a number? Then put it in *n. */\n"
    "static int read_int(const char *text, integer *n)\n"
    "{\n"
    "    int negative = *text == '-';\n"
    "    text += negative;\n"
    "    if (!*text)\n"
    "        return 0;\n"
    "    for (*n = 0; isdigit((unsigned char)*text); text++)\n"
    "        *n = next_digit(*n, negative, *text - '0');\n"
    "    if (!negative)\n"
    "        *n = -*n;\n"
    "    return !*text;\n"
    "}\n";

/* Only for programs with both. */
static const char simd_int_prologue[] =
    "\n"
    "/* one number for every lane */\n"
    "typedef struct { integer w[MAX_LANES]; } simd_int;\n"
    "typedef struct { char text[MAX_LANES * 65 + 1]; } simd_int_text;\n"
    "\n"
    "/* a function that does one lane at a time */\n"
    "#define EACH_LANE(formula) \\\n"
    "    { for (int i = 0; i < lanes; i++) a.w[i] = formula; return a; }\n"
    "\n"
    "static inline simd_int simd_add(simd_int a, simd_int b) EACH_LANE(add(a.w[i], b.w[i]))\n"
    "static inline simd_int simd_subtract(simd_int a, simd_int b) EACH_LANE(subtract(a.w[i], b.w[i]))\n"
    "static inline simd_int simd_left(simd_int a, simd_int b) EACH_LANE(left(a.w[i], b.w[i]))\n"
    "static inline simd_int simd_right(simd_int a, simd_int b) EACH_LANE(right(a.w[i], b.w[i]))\n"
    "static inline simd_int simd_multiply(simd_int a, simd_int b) EACH_LANE(multiply(a.w[i], b.w[i]))\n"
    "static inline simd_int simd_divide(simd_int a, simd_int b) EACH_LANE(divide(a.w[i], b.w[i]))\n"
    "static inline simd_int simd_rest(simd_int a, simd_int b) EACH_LANE(rest(a.w[i], b.w[i]))\n"
    "\n"
    "/* a question for each lane, and the answers as a simd bit */\n"
    "#define ASK_EACH_LANE(question) \\\n"
    "    { simd x = spread(0); \\\n"
    "      for (int i = 0; i < lanes; i++) \\\n"
    "          x.w[i / 64] |= (unsigned long long)(question) << i % 64; \\\n"
    "      return x; }\n"
    "\n"
    "static inline simd simd_equal(simd_int a, simd_int b) ASK_EACH_LANE(a.w[i] == b.w[i])\n"
    "static inline simd simd_less(simd_int a, simd_int b) ASK_EACH_LANE(a.w[i] < b.w[i])\n"
    "static inline simd any_int_simd(simd_int a) ASK_EACH_LANE(any_int(a.w[i]))\n"
    "static inline simd all_int_simd(simd_int a) ASK_EACH_LANE(all_int(a.w[i]))\n"
    "\n"
    "/* the same questions about all lanes together */\n"
    "static inline bit any_simd_int(simd_int a) { return any(any_int_simd(a)); }\n"
    "static inline bit all_simd_int(simd_int a) { return all(all_int_simd(a)); }\n"
    "\n"
    "/* the same number in every lane */\n"
    "static inline simd_int spread_int(integer n)\n"
    "{\n"
    "    simd_int x;\n"
    "    for (int i = 0; i < lanes; i++)\n"
    "        x.w[i] = n;\n"
    "    return x;\n"
    "}\n"
    "\n"
    "static inline simd_int getint_simd(void)\n"
    "{\n"
    "    simd_int x;\n"
    "    for (int i = 0; i < lanes; i++)\n"
    "        x.w[i] = getint();\n"
    "    return x;\n"
    "}\n"
    "\n"
    "/* the numbers, or their bits, with a space in between */\n"
    "static inline simd_int_text show_simd_int(simd_int a, int as_bits)\n"
    "{\n"
    "    simd_int_text t;\n"
    "    char *s = t.text;\n"
    "    for (int i = 0; i < lanes; i++) {\n"
    "        s += i ? sprintf(s, \" \") : 0;\n"
    "        s += as_bits ? sprintf(s, \"%s\", show_int(a.w[i]).text)\n"
    "                     : sprintf(s, \"%lld\", a.w[i]);\n"
    "    }\n"
    "    return t;\n"
    "}\n"
    "\n"
    "static inline void putint_simd(simd_int a)\n"
    "{\n"
    "    puts(show_simd_int(a, 0).text);\n"
    "}\n";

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

static const char *type_name(Type type, int simd)
{
    if (is_int_type(type))
        return simd || is_simd_type(type) ? "simd_int" : "integer";
    return type == TYPE_VOID ? "void"
         : simd || is_simd_type(type) ? "simd" : "bit";
}

/* The functions built into the generated C end in what they work on. */
static void emit_call_start(const Expr *call)
{
    const Function *f = call->function;
    int copy = call_in_lanes(call, in_lanes) || call->reads_lanes;

    if (f->kind == USER_FUNCTION)
        fprintf(out, "%s_%s(", copy ? "simd_f" : "f", f->name);
    else if (asks_bits(call))
        fprintf(out, "%s_int%s(", f->name, copy ? "_simd" : "");
    else if ((f->kind == ANY || f->kind == ALL)
             && call->args->kind_of_value == IS_INT)
        fprintf(out, "%s_simd_int(", f->name);
    else
        fprintf(out, "%s%s(", f->name, copy ? "_simd" : "");
}

static void emit_value(const Expr *expr, int simd);
static void emit_calls(Expr *expr, int simd);

static void emit_args(const Expr *call)
{
    const Var *param = call->function->params;
    for (Expr *arg = call->args; arg; arg = arg->next, param = param->next) {
        emit_value(arg, wants_simd(call, param, in_lanes));
        if (arg->next)
            fputs(", ", out);
    }
}

static void emit_calls_in_args(Expr *call)
{
    const Var *param = call->function->params;
    for (Expr *arg = call->args; arg; arg = arg->next, param = param->next)
        emit_calls(arg, wants_simd(call, param, in_lanes));
}

static int is_division(const Expr *expr)
{
    return expr->kind == EXPR_DIV || expr->kind == EXPR_REST;
}

/* One place of an array: v1_a[at(v2_i, 100, "a")]. */
static void emit_place(const Var *array, const Expr *index)
{
    emit_variable(array);
    fputs("[at(", out);
    emit_value(index, 0);
    fprintf(out, ", %lld, \"%s\")]", array->size, array->name);
}

/* Write 'const integer r1 = ' and return the 1. */
static int emit_result(Type type, int simd)
{
    indent();
    fprintf(out, "const %s r%d = ", type_name(type, simd), ++result_count);
    return result_count;
}

/* Write 'to = add(to, fit(1));' for a ++. */
static void emit_change(const Expr *step, const char *star, int pointer)
{
    const Expr *target = step->left;
    int simd = is_simd(target, in_lanes);

    indent();
    for (int i = 0; i < 2; i++) {
        if (pointer)
            fprintf(out, "%sp%d", star, pointer);
        else
            emit_variable(target->var);
        if (i == 0)
            fprintf(out, " = %s%s(", simd ? "simd_" : "",
                    step->up ? "add" : "subtract");
    }
    fputs(simd ? ", spread_int(fit(1)));\n" : ", fit(1));\n", out);
}

/* ++ or --. With 'wanted' its value is kept in a constant. */
static void emit_step(Expr *step, int wanted)
{
    Expr *target = step->left;
    int pointer = 0;

    if (target->kind == EXPR_INDEX) {
        emit_calls(target->left, 0);
        pointer = ++result_count;
        indent();
        fprintf(out, "integer *const p%d = &", pointer);
        emit_place(target->var, target->left);
        fputs(";\n", out);
    }
    if (!step->old)
        emit_change(step, "*", pointer);
    if (wanted) {
        step->value = emit_result(TYPE_INT, is_simd(target, in_lanes));
        if (pointer)
            fprintf(out, "*p%d", pointer);
        else
            emit_variable(target->var);
        fputs(";\n", out);
    }
    if (step->old)
        emit_change(step, "*", pointer);
}

/* Write a line for everything inside 'expr' that has to happen in its turn, from
   left to right: a call, a division, a place of an array, a ++ or --, and a
   variable that one of those changes. There 'value' becomes the number of the
   constant that holds its answer. 'simd' says that simd is wanted; then a
   getbit() or getint() reads one for every lane. */
static void emit_calls(Expr *expr, int simd)
{
    simd = simd || is_simd(expr, in_lanes);
    if (expr->kind == EXPR_STEP) {
        emit_step(expr, 1);
        return;
    }
    if (expr->kind == EXPR_INDEX) {
        emit_calls(expr->left, 0);
        expr->value = emit_result(expr->var->type, 0);
        emit_place(expr->var, expr->left);
        fputs(";\n", out);
        return;
    }
    if (expr->kind == EXPR_NAME && expr->copied) {
        expr->value = emit_result(expr->var->type, in_lanes);
        emit_variable(expr->var);
        fputs(";\n", out);
        return;
    }
    if (expr->left)
        emit_calls(expr->left, simd);
    if (expr->right)
        emit_calls(expr->right, simd);
    if (expr->kind == EXPR_CALL) {
        emit_calls_in_args(expr);
        expr->reads_lanes = simd && reads(expr->function);
        expr->value = emit_result(expr->function->type,
                                  is_simd(expr, in_lanes));
        emit_call_start(expr);
        emit_args(expr);
        fputs(");\n", out);
    } else if (is_division(expr)) {
        int result = emit_result(TYPE_INT, simd);
        expr->value = 0;        /* this is not written yet */
        emit_value(expr, simd);
        fputs(";\n", out);
        expr->value = result;
    }
}

static void emit_literal(const Expr *expr)
{
    if (expr->kind_of_value == IS_BIT)
        fputc(expr->value ? '1' : '0', out);
    else
        fprintf(out, expr->value < 0 ? "fit(%lluu)" : "fit(%llu)",
                (unsigned long long)expr->value);
}

/* The name of the C function for an operator. */
static void emit_operator_name(const Expr *expr, int simd)
{
    static const char *const names[] = {
        [EXPR_NAND] = "nand", [EXPR_NOR] = "nor",
        [EXPR_NOT] = "not", [EXPR_AND] = "and", [EXPR_OR] = "or",
        [EXPR_ADD] = "add", [EXPR_SUB] = "subtract",
        [EXPR_LEFT] = "left", [EXPR_RIGHT] = "right",
        [EXPR_MUL] = "multiply", [EXPR_DIV] = "divide", [EXPR_REST] = "rest",
        [EXPR_EQUAL] = "equal", [EXPR_LESS] = "less", [EXPR_GREATER] = "less"
    };

    if (simd)
        fputs("simd_", out);
    if (expr->kind <= EXPR_OR)
        fprintf(out, "%sfrom_%s_", expr->kind_of_value == IS_INT ? "int_" : "",
                machine->name);
    fputs(names[expr->kind], out);
}

/* Write 'expr' itself. Its calls have been written already. */
static void emit_value(const Expr *expr, int simd)
{
    int spread = simd && expr->kind < EXPR_NAND && !is_simd(expr, in_lanes);

    if (is_division(expr) && expr->value) {
        fprintf(out, "r%lld", expr->value);
        return;
    }
    if (spread)
        fputs(expr->kind_of_value == IS_INT ? "spread_int(" : "spread(", out);
    switch (expr->kind) {
    case EXPR_LITERAL:
        emit_literal(expr);
        break;
    case EXPR_NAME:
        if (expr->copied)
            fprintf(out, "r%lld", expr->value);
        else
            emit_variable(expr->var);
        break;
    case EXPR_CALL:
    case EXPR_INDEX:
    case EXPR_STEP:
        fprintf(out, "r%lld", expr->value);
        break;
    default: {
        /* a > b is b < a. The values are known by now, so their order in the
           C does not matter. */
        const Expr *a = expr->left, *b = expr->right;
        if (expr->kind == EXPR_GREATER) {
            a = expr->right;
            b = expr->left;
        }
        simd = simd || is_simd(expr, in_lanes);
        emit_operator_name(expr, simd);
        fputc('(', out);
        emit_value(a, simd);
        if (b) {
            fputs(", ", out);
            emit_value(b, simd);
        }
        fputc(')', out);
    }
    }
    if (spread)
        fputc(')', out);
}

/* A function never calls itself, so an array needs only one place in memory. */
static void emit_new_array(Assign *assign)
{
    const Var *var = assign->var;
    int i = 0;

    indent();
    fprintf(out, "static %s ", type_name(var->type, 0));
    emit_variable(var);
    fprintf(out, "[%lld];\n", var->size);
    indent();
    fputs("memset(", out);
    emit_variable(var);
    fputs(", 0, sizeof ", out);
    emit_variable(var);
    fputs(");\n", out);
    for (Expr *value = assign->value; value; value = value->next, i++) {
        if (value->kind == EXPR_LITERAL && value->value == 0)
            continue;
        emit_calls(value, 0);
        indent();
        emit_variable(var);
        fprintf(out, "[%d] = ", i);
        emit_value(value, 0);
        fputs(";\n", out);
    }
}

static void emit_assign(Assign *assign, int declare)
{
    int simd = in_lanes || is_simd_type(assign->var->type);

    if (assign->index)
        emit_calls(assign->index, 0);
    emit_calls(assign->value, simd);
    indent();
    if (declare)
        fprintf(out, "%s ", type_name(assign->var->type, in_lanes));
    if (assign->index)
        emit_place(assign->var, assign->index);
    else
        emit_variable(assign->var);
    fputs(" = ", out);
    emit_value(assign->value, simd);
    fputs(";\n", out);
}

/* A value for the text of a printf, in which it is a %s, %lld or %d. */
static const char *format_of(const Expr *arg, char letter)
{
    return is_simd(arg, in_lanes) ? "%s"
         : arg->kind_of_value != IS_INT ? "%d" : letter == 'b' ? "%s" : "%lld";
}

static void emit_shown(const Expr *arg, char letter)
{
    const char *before = "", *after = "";

    if (is_simd(arg, in_lanes)) {
        before = arg->kind_of_value == IS_INT ? "show_simd_int(" : "show(";
        after = arg->kind_of_value != IS_INT ? ").text"
              : letter == 'b' ? ", 1).text" : ", 0).text";
    } else if (arg->kind_of_value == IS_INT && letter == 'b') {
        before = "show_int(";
        after = ").text";
    }
    fputs(before, out);
    emit_value(arg, 0);
    fputs(after, out);
}

/* The text was checked: every %b and %d has its value. */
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
                fputs(format_of(arg, *s), out);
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
    arg = stmt->args;
    for (const char *s = stmt->format; *s; s++) {
        if (*s != '%' || *++s == '%')
            continue;
        fputs(", ", out);
        emit_shown(arg, *s);
        arg = arg->next;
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
            if (stmt->assign->size)
                emit_new_array(stmt->assign);
            else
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
        case STMT_FOR:
            emit_statements(stmt->start);
            open_block("for (;;) {\n");
            emit_break_unless(stmt->expr);
            emit_statements(stmt->body);
            emit_statements(stmt->step);
            close_block();
            break;
        case STMT_STEP:
            emit_step(stmt->expr, 0);
            break;
        case STMT_PRINTF:
            emit_printf(stmt);
            break;
        }
    }
}

static void emit_head(const Function *f)
{
    fprintf(out, "static %s %s_%s(", type_name(f->type, in_lanes),
            in_lanes ? "simd_f" : "f", f->name);
    if (!f->params)
        fputs("void", out);
    for (const Var *p = f->params; p; p = p->next) {
        fprintf(out, p->size ? "%s *" : "%s ", type_name(p->type, in_lanes));
        emit_variable(p);
        if (p->next)
            fputs(", ", out);
    }
    fputc(')', out);
}

/* The answers to -h and -V. They come before everything else, so they also work
   without the switches and values that the program needs. */
static void emit_help(const Function *f)
{
    fputs("    for (int i = 1; i < argc; i++) {\n"
          "        if (!strcmp(argv[i], \"-V\")) {\n", out);
    fprintf(out, "            puts(\"made by bpucc %s, -m %s\");\n",
            BPUCC_VERSION, machine->name);
    fputs("            return 0;\n"
          "        }\n"
          "        if (!strcmp(argv[i], \"-h\")) {\n"
          "            printf(\"usage: %s", out);
    if (uses_simd)
        fputs(" [-simd 8]", out);
    if (uses_int)
        fprintf(out, " -int %d", int_need.bits > 32 ? 64 : 32);
    for (const Var *p = f->params; p; p = p->next)
        fprintf(out, " %s", p->name);
    fputs("\\n\", argv[0]);\n"
          "            puts(\"", out);
    if (uses_simd)
        fputs("  -simd 8       how many lanes a simd has, 1 to 1024"
              " (default: 1)\\n\"\n                 \"", out);
    if (uses_int)
        fprintf(out, "  -int %d       how many bits an int has, %d to 64\\n\"\n"
                "                 \"", int_need.bits > 32 ? 64 : 32,
                int_need.bits ? int_need.bits : 1);
    for (const Var *p = f->params; p; p = p->next)
        fprintf(out, "  %-12s  %s\\n\"\n                 \"", p->name,
                p->type == TYPE_BIT ? "0 or 1" : "a number");
    fputs("  -h            show this help\\n\"\n"
          "                 \"  -V            show which compiler made this\");\n"
          "            return 0;\n"
          "        }\n"
          "    }\n", out);
}

/* C's own main: reads the parameters from the command line, and turns the
   bit that comes back into an exit status. For a shell 0 means "it worked",
   so true becomes 0 and false becomes 1. */
static void emit_c_main(const Function *f)
{
    int count = 0, bits = 0, i = 0;

    fputs("\nint main(int argc, char **argv)\n{\n", out);
    for (const Var *p = f->params; p; p = p->next) {
        count++;
        bits += p->type == TYPE_BIT;
    }
    emit_help(f);
    if (uses_simd)
        fputs("    lanes = take_switch(&argc, argv, \"-simd\", MAX_LANES, 1,\n"
              "        \"-simd needs the number of lanes, 1 to 1024\");\n"
              "    words = (lanes + 63) / 64;\n", out);
    if (uses_int)
        fputs("    width = take_switch(&argc, argv, \"-int\", 64, 0,\n"
              "        \"-int needs the number of bits in an int, 1 to 64\");\n",
              out);
    if (uses_int) {
        /* The whole command, with the names of its parameters. */
        fputs("    if (!width) {\n"
              "        fprintf(stderr, \"\\nthis program uses int, so choose how"
              " many bits an int has:\\n\"\n"
              "                \"%s", out);
        fprintf(out, " -int %d", int_need.bits > 32 ? 64 : 32);
        for (const Var *p = f->params; p; p = p->next)
            fprintf(out, " %s", p->name);
        fputs("\\n\", argv[0]);\n"
              "        return 2;\n"
              "    }\n", out);
        /* A number that gets cut off would give wrong answers in silence. */
        if (int_need.bits > 1)
            fprintf(out, "    if (width < %d) {\n"
                    "        fprintf(stderr, \"\\n%s does not fit in an int of"
                    " %%d bit%%s, use -int %d or more\\n\",\n"
                    "                width, width == 1 ? \"\" : \"s\");\n"
                    "        return 2;\n"
                    "    }\n", int_need.bits, int_need.typed, int_need.bits);
    }
    if (!uses_simd)
        fputs("    if (argc > 1 && !strcmp(argv[1], \"-simd\"))\n"
              "        stop(\"this program has no simd, so no lanes\");\n", out);
    if (!uses_int)
        fputs("    if (argc > 1 && !strcmp(argv[1], \"-int\"))\n"
              "        stop(\"this program has no int, so no width\");\n", out);
    if (bits < count)
        fprintf(out, "    integer number[%d] = { 0 };\n", count + 1);
    fprintf(out, "    int ok = argc == %d;\n", count + 1);
    for (const Var *p = f->params; p; p = p->next) {
        i++;
        if (p->type == TYPE_BIT)
            fprintf(out, "    ok = ok && (!strcmp(argv[%d], \"0\")"
                    " || !strcmp(argv[%d], \"1\"));\n", i, i);
        else
            fprintf(out, "    ok = ok && read_int(argv[%d], &number[%d]);\n",
                    i, i);
    }
    fputs("    if (!ok)\n        stop(\"usage: this program takes ", out);
    if (count == 0)
        fputs("no parameters", out);
    for (const Var *p = f->params; p; p = p->next) {
        fputs(p->name, out);
        if (bits < count)
            fputs(p->type == TYPE_BIT ? " (0 or 1)" : " (a number)", out);
        fputs(p->next ? " " : "", out);
    }
    if (count > 0 && bits == count)
        fputs(", each 0 or 1", out);
    fputs("\");\n    ", out);
    if (f->type == TYPE_BIT)
        fputs("const bit result = ", out);
    fputs("f_main(", out);
    i = 0;
    for (const Var *p = f->params; p; p = p->next) {
        i++;
        fprintf(out, p->type == TYPE_BIT ? "argv[%d][0] == '1'" : "number[%d]", i);
        fputs(p->next ? ", " : "", out);
    }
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
    returns_simd = in_lanes || is_simd_type(f->type);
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

/* The operators for int are the same formulas as for bit, only with other names
   and with C's operators for all bits at once. 'changes' has pairs: a text, and
   what to write instead. */
static void emit_changed(const char *text, const char *const *changes)
{
    while (*text) {
        const char *const *change = changes;
        while (*change && strncmp(text, change[0], strlen(change[0])))
            change += 2;
        if (*change) {
            fputs(change[1], out);
            text += strlen(change[0]);
        } else {
            fputc(*text++, out);
        }
    }
}

static const char *const bit_to_int[] = {
    "bit ", "integer ", "from_", "int_from_",
    "!", "~", "&&", "&", "||", "|", NULL
};

static const char *const simd_to_simd_int[] = {
    "simd ", "simd_int ", "simd_from_", "simd_int_from_",
    "EACH_WORD", "EACH_LANE", NULL
};

void emit_program(Function *program, Machine which, FILE *file)
{
    out = file;
    machine = &machines[which];
    fputs(prologue, out);
    if (uses_simd)
        fputs(simd_prologue, out);
    if (uses_int)
        fputs(int_prologue, out);
    if (uses_simd && uses_int)
        fputs(simd_int_prologue, out);
    fputs(machine->functions, out);
    if (uses_simd)
        fputs(machine->simd_functions, out);
    if (uses_int)
        emit_changed(machine->functions, bit_to_int);
    if (uses_simd && uses_int)
        emit_changed(machine->simd_functions, simd_to_simd_int);
    if (uses_simd || uses_int)
        fputs(switch_prologue, out);
    for (const Var *p = find_function(program, "main")->params; p; p = p->next)
        if (p->type == TYPE_INT) {
            fputs(parameter_prologue, out);
            break;
        }
    fputc('\n', out);
    for_all_functions(program, emit_head_line);
    for_all_functions(program, emit_function);
    emit_c_main(find_function(program, "main"));
}
