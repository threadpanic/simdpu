/* Writes the list of instructions for one machine.

   The ideal machine has exactly the instructions of gates.c:

       set0 [q]                  a fresh qbit that is 0
       qset [q], [x]             a fresh qbit that is what the bit x is
       turn [q], 45.0d           rotate it by an angle (d: degrees, r: radians)
       flip [c], [a], [b]        flip c if a and b are both 1
       look [x], [q]             measure q, the bit x gets the answer
       putbit [x]                show a bit
       jump .L1                  go on at the line .L1:
       jump0 [x], .L1            the same, but only if the bit x is 0

   'flip' takes any number of inputs, also none. 'turn' can have them too:
   turn [q], 45.0d, [a] only turns q where a is 1.

   The rest is ordinary work, with the instructions of the bit language:

       set [x], [y]              nand [x], [a], [b]   (nor, and, or; not has one)
       print "text", [a]         arg [x]              (from the command line)

   .int says that there are ints; how wide they are is chosen when it runs. With
   an i in front (iset, inand, iarg, ...) an instruction works on ints. Only for
   ints are iadd, isub, imul, idiv, irest, ishl, ishr, iequal, iless and putint.

   .qunsigned says that there are qunsigneds, and their width is chosen then too. An
   instruction with an i in front works on all digits of one (iset0, iturn, iflip,
   ilook). These let the digits meet, and always work in place:

       qiset [x], [n]            a fresh one that is what the int n is
       qiadd [x], [n]            x + n, and n can be a qunsigned too
       qisub [x], [n]            x - n
       qimul [x], [a], [n]       x * a % n, and qiunmul is the way back
       qft [x]                   see Grammar.md
       width [n], [x]            how many digits

   Behind all but qiset and width can come qbits that decide, as with flip.

   .simd says that the program has lanes; how many is chosen when it runs. With
   a v in front (vset0, vturn, ...) an instruction happens in every lane. Without
   it, but with a simd input, it asks all lanes together, and in the same way all
   digits of a qunsigned:

       flip [c], all [a]         flip c if a is 1 in all lanes
       any [x], [b]              the bit x is 1 if b is 1 in any lane
       all [x], [b]              the bit x is 1 if b is 1 in all lanes

   Real machines have no such 'turn' and 'flip'. They are built here from three
   things: a turn (ry), a phase (rz) and a pair gate (cz). Each machine has its
   own way to do those. */
#include "ast.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static FILE *out;
static Machine machine;

/* Two wires may have the same name in the program. The second one is written
   as [a.2]. Every wire gets its number the first time it is written. */
static struct { const Wire *wire; int number; } *seen;
static int seen_count, seen_room, added_count;

static int number_of(const Wire *wire)
{
    int same = 1;

    for (int i = 0; i < seen_count; i++) {
        if (seen[i].wire == wire)
            return seen[i].number;
        if (wire->name && seen[i].wire->name
            && strcmp(seen[i].wire->name, wire->name) == 0)
            same++;
    }
    if (seen_count == seen_room) {
        seen_room = seen_room ? 2 * seen_room : 64;
        seen = realloc(seen, seen_room * sizeof *seen);
        if (!seen) {
            fputs("qpucc: out of memory\n", stderr);
            exit(1);
        }
    }
    seen[seen_count].wire = wire;
    seen[seen_count].number = wire->name ? same : ++added_count;
    return seen[seen_count++].number;
}

static int wide;                /* the instruction works on all lanes */
static int on_int;              /* and this one on ints, or on all digits */

static void put(const char *name)
{
    int is_set = strcmp(name, "qset") == 0;     /* and its i comes behind the q */

    fprintf(out, "    %s%s%-*s ", wide ? "v" : "",
            is_set && on_int ? "qi" : on_int ? "i" : "",
            6 - wide - on_int - (is_set && on_int),
            is_set && on_int ? "set" : name);
}

static void put_wire(const Wire *wire)
{
    int number;

    if (wire->is_constant) {
        fprintf(out, "%lld", wire->constant);
        return;
    }
    number = number_of(wire);
    if (!wire->name)
        fprintf(out, "[.%d]", number);
    else if (number > 1)
        fprintf(out, "[%s.%d]", wire->name, number);
    else
        fprintf(out, "[%s]", wire->name);
}

/* One instruction on one qbit, with up to two angles in degrees. */
static void put_pulse(const char *name, const Wire *q, int angles,
                      double first, double second)
{
    put(name);
    put_wire(q);
    if (angles > 0)
        fprintf(out, ", %.10gd", first);
    if (angles > 1)
        fprintf(out, ", %.10gd", second);
    fputc('\n', out);
}

/* The parts of a real machine. Physicists count angles double: our 45 is
   their 90. In this half of the file angles are theirs. */

static void rz(const Wire *q, double angle)
{
    put_pulse("rz", q, 1, angle, 0);
}

static void ry(const Wire *q, double angle)
{
    switch (machine) {
    case MACHINE_QUANTINUUM:            /* can turn by any angle */
        put_pulse("u1q", q, 2, angle, 90);
        break;
    case MACHINE_IONQ:                  /* only quarter and half turns */
        put_pulse("gpi2", q, 1, 0, 0);
        rz(q, angle);
        put_pulse("gpi2", q, 1, 180, 0);
        break;
    default:                            /* IBM: only quarter and half turns */
        put_pulse("sx", q, 0, 0, 0);
        rz(q, angle - 180);
        put_pulse("sx", q, 0, 0, 0);
        rz(q, 180);
    }
}

static void not_gate(const Wire *q)
{
    switch (machine) {
    case MACHINE_QUANTINUUM: put_pulse("u1q", q, 2, 180, 0); break;
    case MACHINE_IONQ:       put_pulse("gpi", q, 1, 0, 0); break;
    default:                 put_pulse("x", q, 0, 0, 0);
    }
}

static void cz(const Wire *a, const Wire *b)
{
    put(machine == MACHINE_IBM ? "cz" : "zz");
    put_wire(a);
    fputs(", ", out);
    put_wire(b);
    fputc('\n', out);
    if (machine != MACHINE_IBM) {
        rz(a, -90);
        rz(b, -90);
    }
}

/* Flip 'to' if 'a' is 1. */
static void flip_if(const Wire *to, const Wire *a)
{
    ry(to, -90);
    cz(a, to);
    ry(to, 90);
}

/* Flip 'to' if 'a' and 'b' are both 1: the well-known way with six pair
   gates. */
static void flip_if_both(const Wire *to, const Wire *a, const Wire *b)
{
    ry(to, -90);
    flip_if(to, b);  rz(to, -45);
    flip_if(to, a);  rz(to, 45);
    flip_if(to, b);  rz(to, -45);
    flip_if(to, a);  rz(to, 45);
    rz(b, 45);
    flip_if(b, a);   rz(b, -45);
    rz(a, 45);
    flip_if(b, a);
    ry(to, 90);
}

/* Real machines flip with at most two inputs. For more, helpers first collect
   "all of them so far are 1", and are cleaned up afterwards. */
static Wire *helpers, *narrow_helpers, *wide_helpers;

static void flip_with(const Wire *to, Wire *const *inputs, int count)
{
    if (count == 0) {
        not_gate(to);
    } else if (count == 1) {
        flip_if(to, inputs[0]);
    } else if (count == 2) {
        flip_if_both(to, inputs[0], inputs[1]);
    } else {
        flip_if_both(&helpers[0], inputs[0], inputs[1]);
        for (int i = 2; i < count - 1; i++)
            flip_if_both(&helpers[i - 1], &helpers[i - 2], inputs[i]);
        flip_if_both(to, &helpers[count - 3], inputs[count - 1]);
        for (int i = count - 2; i >= 2; i--)
            flip_if_both(&helpers[i - 1], &helpers[i - 2], inputs[i]);
        flip_if_both(&helpers[0], inputs[0], inputs[1]);
    }
}

/* A turn that needs inputs: half of it, and then the other half in the
   direction the inputs choose. */
static void turn_with(const Wire *q, double angle, Wire *const *inputs,
                      int count)
{
    if (count == 0) {
        ry(q, angle);
        return;
    }
    ry(q, angle / 2);
    flip_with(q, inputs, count);
    ry(q, -angle / 2);
    flip_with(q, inputs, count);
}

/* One qbit that depends on a whole row, or the other way round. */
static int asks_all(const Gate *gate)
{
    for (int i = 0; i < gate->input_count; i++)
        if (gate->inputs[i]->wide != gate->wide)
            return 1;
    return 0;
}

static Wire *make_helpers(int for_wide)
{
    int most = 0;
    Wire *made;

    for (const Gate *gate = gates; gate; gate = gate->next)
        if (gate->wide == for_wide && gate->input_count > most
            && !asks_all(gate))
            most = gate->input_count;
    if (most < 3)
        return NULL;
    made = pool_alloc((most - 2) * sizeof *made);
    fputs("\n; helpers, for more than two inputs\n", out);
    wide = for_wide == LANES;
    for (int i = 0; i < most - 2; i++) {
        put("set0");
        put_wire(&made[i]);
        fputc('\n', out);
    }
    return made;
}

static double degrees(const char *angle)
{
    char *unit;
    double value = strtod(angle, &unit);
    return *unit == 'r' ? value * 180 / acos(-1) : value;
}

static void put_text(const char *text)
{
    fputc('"', out);
    for (; *text; text++) {
        unsigned char c = (unsigned char)*text;
        if (c == '\n')
            fputs("\\n", out);
        else if (c < 32 || c > 126 || c == '"' || c == '\\')
            fprintf(out, "\\%03o", c);
        else
            fputc(c, out);
    }
    fputc('"', out);
}

static const char *operator_name(ExprKind kind)
{
    static const char *const names[] = {
        [EXPR_NAND] = "nand", [EXPR_NOR] = "nor", [EXPR_NOT] = "not",
        [EXPR_AND] = "and", [EXPR_OR] = "or",
        [EXPR_ADD] = "add", [EXPR_SUB] = "sub",
        [EXPR_LEFT] = "shl", [EXPR_RIGHT] = "shr",
        [EXPR_MUL] = "mul", [EXPR_DIV] = "div", [EXPR_REST] = "rest",
        [EXPR_EQUAL] = "equal", [EXPR_LESS] = "less"
    };
    return names[kind];
}

/* Does it get an i in front? */
static int is_about_numbers(const Gate *gate)
{
    switch (gate->kind) {
    case GATE_ARG:
        return gate->to->is_int;
    case GATE_SET0:
    case GATE_SET:
    case GATE_TURN:
    case GATE_FLIP:
        return gate->to->wide == DIGITS;
    case GATE_LOOK:
    case GATE_ANY:
    case GATE_ALL:
    case GATE_COPY:
    case GATE_OPERATOR:         /* a comparison too, though it gives a bit */
        return gate->inputs[0]->is_int || gate->inputs[0]->wide == DIGITS;
    default:
        return 0;
    }
}

static void put_gate(const Gate *gate)
{
    int real = machine != MACHINE_IDEAL;

    wide = gate->wide == LANES && gate->kind != GATE_JUMP0;
    on_int = is_about_numbers(gate);
    helpers = wide ? wide_helpers : narrow_helpers;
    if (real && (gate->kind == GATE_TURN || gate->kind == GATE_FLIP)) {
        if (asks_all(gate)) {
            fputs(gate->wide == DIGITS
                  ? "    ; a real machine does this one digit at a time\n"
                  : "    ; a real machine needs a chain of pair gates here, one"
                    " link for each input\n", out);
        } else {
            if (gate->kind == GATE_FLIP)
                flip_with(gate->to, gate->inputs, gate->input_count);
            else
                turn_with(gate->to, 2 * degrees(gate->angle), gate->inputs,
                          gate->input_count);
            on_int = 0;
            return;
        }
    }
    switch (gate->kind) {
    case GATE_SET0:   put("set0"); break;
    case GATE_SET:    put("qset"); break;
    case GATE_TURN:   put("turn"); break;
    case GATE_FLIP:   put("flip"); break;
    case GATE_LOOK:   put("look"); break;
    case GATE_PUTBIT: put("putbit"); break;
    case GATE_ANY:    put("any"); break;
    case GATE_ALL:    put("all"); break;
    case GATE_JUMP0:  put("jump0"); break;
    case GATE_JUMP:   put("jump"); break;
    case GATE_LABEL:  fprintf(out, ".L%d:\n", gate->label); return;
    case GATE_QFT: put("qft"); break;
    case GATE_QADD:   put("qiadd"); break;
    case GATE_QSUB:   put("qisub"); break;
    case GATE_QMUL:   put("qimul"); break;
    case GATE_QUNMUL: put("qiunmul"); break;
    case GATE_WIDTH:  put("width"); break;
    case GATE_ARG:    put("arg"); break;
    case GATE_COPY:   put("set"); break;
    case GATE_OPERATOR: put(operator_name(gate->operator)); break;
    case GATE_PUTINT: put("putint"); break;
    case GATE_PRINT:  put("print"); put_text(gate->format); break;
    }
    if (gate->to)
        put_wire(gate->to);
    if (gate->label)
        fprintf(out, "%s.L%d", gate->to ? ", " : "", gate->label);
    if (gate->angle)
        fprintf(out, ", %s", gate->angle);
    for (int i = 0; i < gate->input_count; i++) {
        fputs(gate->kind == GATE_FLIP && !gate->wide && gate->inputs[i]->wide
              ? ", all " : ", ", out);
        put_wire(gate->inputs[i]);
    }
    fputc('\n', out);
    on_int = 0;
}

/* '.int 8, 100' says that an int needs at least 8 bits, because of the 100. */
static void put_need(const char *directive, Need need)
{
    fputs(directive, out);
    if (need.bits)
        fprintf(out, " %d, %s", need.bits, need.typed);
    fputc('\n', out);
}

void list_gates(Machine which, FILE *file)
{
    static const char *const names[] = {
        [MACHINE_IDEAL] = "ideal", [MACHINE_IBM] = "ibm",
        [MACHINE_IONQ] = "ionq", [MACHINE_QUANTINUUM] = "quantinuum"
    };
    int line = 0, undoes = 0;

    out = file;
    machine = which;
    fprintf(out, "; machine: %s\n", names[which]);
    if (uses_simd)
        fputs("\n    .simd\n", out);
    if (uses_int)
        put_need(uses_simd ? "    .int" : "\n    .int", int_need);
    if (uses_qunsigned)
        put_need("    .qunsigned", qunsigned_need);
    if (which != MACHINE_IDEAL) {
        fputs("; angles are counted as in physics books: twice ours\n", out);
        narrow_helpers = make_helpers(ONE);
        wide_helpers = make_helpers(LANES);
    }
    for (const Gate *gate = gates; gate; gate = gate->next) {
        if (gate->line != line || gate->undoes != undoes) {
            line = gate->line;
            undoes = gate->undoes;
            fprintf(out, "\n; line %d%s: ", line,
                    undoes ? ", clean up" : "");
            put_source_line(line, out);
        }
        put_gate(gate);
    }
    free(seen);
    seen = NULL;
    seen_count = seen_room = added_count = 0;
}
