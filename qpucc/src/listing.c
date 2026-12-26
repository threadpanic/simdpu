/* Writes the list of instructions for one machine.

   The ideal machine has exactly the instructions of gates.c:

       set0 [q]                  a fresh qbit that is 0
       turn [q], 45.0d           rotate it by an angle (d: degrees, r: radians)
       flip [c], [a], [b]        flip c if a and b are both 1
       look [x], [q]             measure q, the bit x gets the answer
       putbit [x]                show a bit
       jump .L1                  go on at the line .L1:
       jump0 [x], .L1            the same, but only if the bit x is 0

   'flip' takes any number of inputs, also none. 'turn' can have them too:
   turn [q], 45.0d, [a] only turns q where a is 1.

   .simd says that the program has lanes; how many is chosen when it runs. With
   a v in front (vset0, vturn, ...) an instruction happens in every lane.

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

static void put(const char *name)
{
    if (wide)
        fprintf(out, "    v%-5s ", name);
    else
        fprintf(out, "    %-6s ", name);
}

static void put_wire(const Wire *wire)
{
    int number;

    if (wire->constant >= 0) {
        fprintf(out, "%d", wire->constant);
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

static Wire *make_helpers(int for_wide)
{
    int most = 0;
    Wire *made;

    for (const Gate *gate = gates; gate; gate = gate->next)
        if (gate->wide == for_wide && gate->input_count > most)
            most = gate->input_count;
    if (most < 3)
        return NULL;
    made = pool_alloc((most - 2) * sizeof *made);
    fputs("\n; helpers, for more than two inputs\n", out);
    wide = for_wide;
    for (int i = 0; i < most - 2; i++) {
        made[i].constant = -1;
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

static void put_gate(const Gate *gate)
{
    int real = machine != MACHINE_IDEAL;

    wide = gate->wide && gate->kind != GATE_JUMP0;
    helpers = wide ? wide_helpers : narrow_helpers;
    if (real && gate->kind == GATE_TURN) {
        turn_with(gate->to, 2 * degrees(gate->angle), gate->inputs,
                  gate->input_count);
        return;
    }
    if (real && gate->kind == GATE_FLIP) {
        flip_with(gate->to, gate->inputs, gate->input_count);
        return;
    }
    switch (gate->kind) {
    case GATE_SET0:   put("set0"); break;
    case GATE_TURN:   put("turn"); break;
    case GATE_FLIP:   put("flip"); break;
    case GATE_LOOK:   put("look"); break;
    case GATE_PUTBIT: put("putbit"); break;
    case GATE_JUMP0:  put("jump0"); break;
    case GATE_JUMP:   put("jump"); break;
    case GATE_LABEL:  fprintf(out, ".L%d:\n", gate->label); return;
    }
    if (gate->to)
        put_wire(gate->to);
    if (gate->label)
        fprintf(out, "%s.L%d", gate->to ? ", " : "", gate->label);
    if (gate->angle)
        fprintf(out, ", %s", gate->angle);
    for (int i = 0; i < gate->input_count; i++) {
        fputs(", ", out);
        put_wire(gate->inputs[i]);
    }
    fputc('\n', out);
}

void list_gates(Machine which, FILE *file)
{
    static const char *const names[] = {
        [MACHINE_IDEAL] = "ideal", [MACHINE_IBM] = "ibm",
        [MACHINE_IONQ] = "ionq", [MACHINE_QUANTINUUM] = "quantinuum"
    };
    int line = 0;

    out = file;
    machine = which;
    fprintf(out, "; machine: %s\n", names[which]);
    if (uses_simd)
        fputs("\n    .simd\n", out);
    if (which != MACHINE_IDEAL) {
        fputs("; angles are counted as in physics books: twice ours\n", out);
        narrow_helpers = make_helpers(0);
        wide_helpers = make_helpers(1);
    }
    for (const Gate *gate = gates; gate; gate = gate->next) {
        if (gate->line != line) {
            line = gate->line;
            fprintf(out, "\n; line %d: ", line);
            put_source_line(line, out);
        }
        put_gate(gate);
    }
    free(seen);
    seen = NULL;
    seen_count = seen_room = added_count = 0;
}
