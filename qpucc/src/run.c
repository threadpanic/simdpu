/* A small simulated quantum computer.

   A group of n qbits has 2 to the power n possible rows of zeros and ones. For
   each row we keep one number: its amplitude. The chance to see that row is
   the square of the number.

   Everything a machine can do comes down to three moves on that table:
       turn     rotates by an angle, mixing a row with its neighbour
       flip     swaps a row with its neighbour
       phase    rotates the number itself; only the real machines need it, and
                because of it a number has two parts, 're' and 'im'

   Every qbit starts in a group of its own. Two groups become one when a flip
   or turn uses qbits of both. A qbit that was looked at leaves its group, and so
   does one that is certainly 0 or 1 again. So there can be very many qbits, but
   only 20 that depend on each other. */
#include "run.h"

#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define MAX_TOGETHER 20
#define MAX_INPUTS 20
#define MAX_LANES 1024
#define MAX_SHOWN 4000          /* what one run may show, when counting */

typedef struct {
    int count;
    int member[MAX_TOGETHER];   /* bit k of a row is the qbit member[k] */
    double *re, *im;
} Group;

static struct { Group *group; int k; } *qbit;

static void *get_memory(size_t count, size_t size)
{
    void *memory = calloc(count, size);
    if (!memory) {
        fputs("out of memory\n", stderr);
        exit(1);
    }
    return memory;
}

static Group *new_group(int count)
{
    Group *group = get_memory(1, sizeof *group);
    group->count = count;
    group->re = get_memory((size_t)1 << count, sizeof *group->re);
    group->im = get_memory((size_t)1 << count, sizeof *group->im);
    return group;
}

static void free_group(Group *group)
{
    free(group->re);
    free(group->im);
    free(group);
}

/* Put qbit q in a new group of its own. */
static void start(int q, int value)
{
    Group *group = new_group(1);
    group->member[0] = q;
    group->re[value] = 1;
    qbit[q].group = group;
    qbit[q].k = 0;
}

/* Make one group of the groups of qbits p and q. Their numbers multiply. */
static void join(int p, int q)
{
    Group *a = qbit[p].group, *b = qbit[q].group, *both;

    if (a == b)
        return;
    if (a->count + b->count > MAX_TOGETHER) {
        fflush(stdout);
        fprintf(stderr, "\nmore than %d qbits depend on each other here, and"
                " that is too much for this machine\n", MAX_TOGETHER);
        exit(1);
    }
    both = new_group(a->count + b->count);
    for (long j = 0; j < 1L << b->count; j++)
        for (long i = 0; i < 1L << a->count; i++) {
            long row = i | j << a->count;
            both->re[row] = a->re[i] * b->re[j] - a->im[i] * b->im[j];
            both->im[row] = a->re[i] * b->im[j] + a->im[i] * b->re[j];
        }
    for (int k = 0; k < both->count; k++) {
        int member = k < a->count ? a->member[k] : b->member[k - a->count];
        both->member[k] = member;
        qbit[member].group = both;
        qbit[member].k = k;
    }
    free_group(a);
    free_group(b);
}

/* 0 or 1 when q is alone and certainly has that value, otherwise -1. */
static int certain(int q)
{
    const Group *g = qbit[q].group;

    if (g->count > 1)
        return -1;
    for (int value = 0; value < 2; value++)
        if (g->re[!value] * g->re[!value] + g->im[!value] * g->im[!value]
            < 1e-30)
            return value;
    return -1;
}

/* Join q with its inputs. An input that is certainly 1 does not matter, and one
   that is certainly 0 means that nothing happens: then this returns 0. The bits
   of the others go to 'mask'. */
static int gather(int q, const int *inputs, int count, long *mask)
{
    int matter[MAX_TOGETHER + 1], n = 0;

    for (int i = 0; i < count; i++) {
        int value = certain(inputs[i]);
        if (value == 0)
            return 0;
        if (value < 0 && n <= MAX_TOGETHER)     /* more is too much anyway */
            matter[n++] = inputs[i];
    }
    for (int i = 0; i < n; i++)
        join(q, matter[i]);
    *mask = 0;
    for (int i = 0; i < n; i++)
        *mask |= 1L << qbit[matter[i]].k;
    return 1;
}

/* A bad number, a division by zero: the program cannot go on. */
static void stop(const char *message)
{
    fflush(stdout);
    fprintf(stderr, "\n%s\n", message);
    exit(2);
}

/* The chance that q is 1, and that of all rows together, which is 1 but for
   rounding. */
static void measure(int q, double *one, double *all)
{
    const Group *g = qbit[q].group;

    *one = *all = 0;
    for (long i = 0; i < 1L << g->count; i++) {
        double p = g->re[i] * g->re[i] + g->im[i] * g->im[i];
        *all += p;
        if (i >> qbit[q].k & 1)
            *one += p;
    }
}

/* Keep only the rows where q is 'value', and give q a group of its own. */
static void take_out(int q, int value, double scale)
{
    Group *g = qbit[q].group;
    int k = qbit[q].k;
    long below = (1L << k) - 1;

    if (g->count == 1) {
        free_group(g);
    } else {
        g->count--;
        for (long i = 0; i < 1L << g->count; i++) {
            long row = (i & below) | (i & ~below) << 1 | (long)value << k;
            g->re[i] = g->re[row] * scale;
            g->im[i] = g->im[row] * scale;
        }
        for (int i = k; i < g->count; i++) {
            g->member[i] = g->member[i + 1];
            qbit[g->member[i]].k = i;
        }
    }
    start(q, value);
}

/* When q became certain, as a helper does that was cleaned up, it no longer
   depends on the others. What is left of the other rows is only rounding. */
static void settle(int q)
{
    double one, all;

    if (qbit[q].group->count == 1)
        return;
    measure(q, &one, &all);
    if (one < 1e-24 * all)
        take_out(q, 0, 1);
    else if (all - one < 1e-24 * all)
        take_out(q, 1, 1);
}

/* The three moves. Turn and flip only touch the rows where all inputs are 1. */

static void turn(int q, double degrees, const int *inputs, int count)
{
    double c = cos(degrees * acos(-1) / 180);
    double s = sin(degrees * acos(-1) / 180);
    long bit, mask;
    Group *g;

    if (!gather(q, inputs, count, &mask))
        return;
    g = qbit[q].group;
    bit = 1L << qbit[q].k;
    for (long i = 0; i < 1L << g->count; i++)
        if (!(i & bit) && (i & mask) == mask) {
            long j = i | bit;
            double x = g->re[i], y = g->re[j];
            g->re[i] = c * x - s * y;
            g->re[j] = s * x + c * y;
            x = g->im[i], y = g->im[j];
            g->im[i] = c * x - s * y;
            g->im[j] = s * x + c * y;
        }
    settle(q);
}

static void flip(int q, const int *inputs, int count)
{
    long bit, mask;
    Group *g;

    if (!gather(q, inputs, count, &mask))
        return;
    g = qbit[q].group;
    bit = 1L << qbit[q].k;
    for (long i = 0; i < 1L << g->count; i++)
        if (!(i & bit) && (i & mask) == mask) {
            long j = i | bit;
            double x = g->re[i], y = g->im[i];
            g->re[i] = g->re[j], g->im[i] = g->im[j];
            g->re[j] = x, g->im[j] = y;
        }
    settle(q);
}

/* Rotate the numbers of the rows where p and q are both 1 ('odd' is 0) or where
   they differ ('odd' is 1). With p == q: where q is 1. */
static void phase(int p, int q, int odd, double degrees)
{
    double c = cos(degrees * acos(-1) / 180);
    double s = sin(degrees * acos(-1) / 180);
    Group *g;

    join(p, q);
    g = qbit[q].group;
    for (long i = 0; i < 1L << g->count; i++) {
        int a = i >> qbit[p].k & 1, b = i >> qbit[q].k & 1;
        if (odd ? a != b : a && b) {
            double x = g->re[i], y = g->im[i];
            g->re[i] = c * x - s * y;
            g->im[i] = s * x + c * y;
        }
    }
}

/* Look at a qbit: choose by chance, and drop every row that disagrees. After
   that the qbit no longer depends on the others. */
static int look(int q)
{
    double one, all;
    int answer;

    measure(q, &one, &all);
    /* Rounding must not turn "never" into "almost never". */
    if (one < 1e-12 * all)
        answer = 0;
    else if (all - one < 1e-12 * all)
        answer = 1;
    else
        answer = rand() / (RAND_MAX + 1.0) * all < one;
    take_out(q, answer, 1 / sqrt(answer ? one : all - one));
    return answer;
}

/* Turn by an angle around an axis, in the way of physics books: 'angle' counts
   double, and 'axis' says which way the axis points. */
static void pulse(int q, double angle, double axis)
{
    phase(q, q, 0, 90 - axis);
    turn(q, angle / 2, NULL, 0);
    phase(q, q, 0, axis - 90);
}

/* Ordinary numbers. An int is kept in 64 bits, and the bits above its width are
   copies of the highest one, the sign. */

typedef long long integer;
static int int_bits;            /* the width of an int, from -int */

/* Keep the lowest bits. The highest of those is the sign. */
static integer fit(unsigned long long n)
{
    return (integer)(n << (64 - int_bits)) >> (64 - int_bits);
}

/* Shift by the width or more, and nothing is left but the sign. There are no
   negative steps: those are very big numbers here. */
static integer shift(integer a, integer steps, int left)
{
    int too_far = steps < 0 || steps >= int_bits;

    if (left)
        return too_far ? 0 : fit((unsigned long long)a << steps);
    return a >> (too_far ? 63 : steps);
}

/* Both round towards 0, as C does. The lowest number has no opposite, so dividing
   by -1 is a case of its own. */
static integer divide(integer a, integer b, int want_rest)
{
    if (b == 0)
        stop("this program divides by zero");
    if (want_rest)
        return b == -1 ? 0 : a % b;
    return b == -1 ? fit(0 - (unsigned long long)a) : fit((unsigned long long)(a / b));
}

/* Numbers in superposition. A qunsigned is a row of qbits, and the first one is
   its lowest digit. */

static int digit_count;         /* from -qunsigned */

/* Does it have one value in all rows? Then put that in *n. */
static int is_known(int first, integer *n)
{
    *n = 0;
    for (int k = 0; k < digit_count; k++) {
        int digit = certain(first + k);
        if (digit < 0)
            return 0;
        *n |= (integer)digit << k;
    }
    return 1;
}

static integer value_in_row(int first, long row)
{
    integer n = 0;

    for (int k = 0; k < digit_count; k++)
        n |= (integer)(row >> qbit[first + k].k & 1) << k;
    return n;
}

/* What an instruction does to a number: it becomes another one, and no two become
   the same. 'by' is what is added, or multiplied with, and that must leave a rest
   after dividing by n. */
typedef enum { PLUS, MINUS, TIMES } Change;

static integer changed(integer x, Change how, integer by, integer n)
{
    const integer highest = ((integer)1 << digit_count) - 1;

    if (how == TIMES) {
        if (x >= n)
            stop("in x * a % n, x can be n or more here. Then this would forget"
                 " something about it, and that has no way back");
        return x * by % n;
    }
    return (how == PLUS ? x + by : x - by) & highest;
}

/* Every row moves to the one that has the new number. 'other' is the first qbit
   of a qunsigned that is added, or -1, and then it is 'by'. */
static void change(int first, Change how, integer by, integer n, int other,
                   const int *inputs, int count)
{
    integer x;
    long mask, digits = 0;
    double *re, *im;
    Group *g;

    if (other >= 0 && is_known(other, &by))
        other = -1;
    if (!gather(first, inputs, count, &mask))
        return;
    if (!mask && other < 0 && is_known(first, &x)) {
        x = changed(x, how, by, n);
        for (int k = 0; k < digit_count; k++) {
            free_group(qbit[first + k].group);
            start(first + k, x >> k & 1);
        }
        return;
    }
    for (int k = 0; k < digit_count; k++) {
        join(first, first + k);
        if (other >= 0)
            join(first, other + k);
    }
    gather(first, inputs, count, &mask);        /* the places have moved */
    for (int k = 0; k < digit_count; k++)
        digits |= 1L << qbit[first + k].k;
    g = qbit[first].group;
    re = get_memory((size_t)1 << g->count, sizeof *re);
    im = get_memory((size_t)1 << g->count, sizeof *im);
    for (long row = 0; row < 1L << g->count; row++) {
        long to = row;
        /* What is left of an impossible row is only rounding. */
        if (g->re[row] * g->re[row] + g->im[row] * g->im[row] < 1e-24)
            continue;
        if ((row & mask) == mask) {
            x = changed(value_in_row(first, row), how,
                        other < 0 ? by : value_in_row(other, row), n);
            to = row & ~digits;
            for (int k = 0; k < digit_count; k++)
                to |= (long)(x >> k & 1) << qbit[first + k].k;
        }
        re[to] = g->re[row];
        im[to] = g->im[row];
    }
    free(g->re);
    free(g->im);
    g->re = re;
    g->im = im;
    for (int k = 0; k < digit_count; k++)
        settle(first + k);
}

/* Prepare x * a % n: a must have a way back, so a and n share no factor. Returns a,
   or for the way back the number that undoes it. */
static integer factor(integer a, integer n, int back)
{
    integer rest = n, other, was = 0, now = 1;

    if (n == 0)
        stop("this program divides by zero");
    if (n < 0 || n > (integer)1 << digit_count)
        stop("in x * a % n, n does not fit in a qunsigned, see -qunsigned");
    a = (a % n + n) % n;
    /* Euclid once more, but keep how often each a is in it. */
    for (other = a; other != 0;) {
        integer times = rest / other, next = rest % other;
        integer before = was - times * now;
        rest = other, other = next;
        was = now, now = before;
    }
    if (rest != 1) {
        fflush(stdout);
        fprintf(stderr, "\nx * %lld %% %lld has no way back, because %lld divides"
                " both numbers. A qunsigned would forget something\n", a, n, rest);
        exit(2);
    }
    return back ? (was % n + n) % n : a;
}

/* Rotate the numbers of the rows where all of these are 1. */
static void phase_where(const int *inputs, int count, double degrees)
{
    double c = cos(degrees * acos(-1) / 180);
    double s = sin(degrees * acos(-1) / 180);
    long mask;
    int q = -1;
    Group *g;

    for (int i = 0; i < count; i++)
        if (certain(inputs[i]) < 0)
            q = inputs[i];
    if (q < 0 || !gather(q, inputs, count, &mask))
        return;                 /* the same for all rows, so nobody can see it */
    g = qbit[q].group;
    for (long row = 0; row < 1L << g->count; row++)
        if ((row & mask) == mask) {
            double x = g->re[row], y = g->im[row];
            g->re[row] = c * x - s * y;
            g->im[row] = s * x + c * y;
        }
}

/* The quantum Fourier transform. Every number x becomes all numbers y at once, each
   with a hand that has gone round x * y / 2^digits times. These are the steps in Grammar.md. */
static void qft(int first, const int *inputs, int count)
{
    int all[MAX_TOGETHER + 2], n = 0;

    for (int i = 0; i < count; i++) {
        if (certain(inputs[i]) == 0)
            return;
        if (certain(inputs[i]) < 0 && n < MAX_TOGETHER)
            all[n++] = inputs[i];
    }
    for (int k = digit_count - 1; k >= 0; k--) {
        all[n] = first + k;
        phase_where(all, n + 1, 180);
        turn(first + k, 45, all, n);
        for (int i = k - 1; i >= 0; i--) {
            all[n + 1] = first + i;
            phase_where(all, n + 2, 180.0 / (1L << (k - i)));
        }
    }
    /* The digits are in the wrong order now, so swap them. */
    for (int low = 0, high = digit_count - 1; low < high; low++, high--)
        for (int i = 0; i < 3; i++) {
            all[n] = first + (i == 1 ? high : low);
            flip(first + (i == 1 ? low : high), all, n + 1);
        }
}

/* The instructions. 'operands' says what each one needs, in capitals when it is
   the place for the answer:
       q a qbit         n a new qbit     * any number of qbits as inputs
       b a bit          B its place      w a bit with lanes
       i an int         I its place      a an angle
       l a label        p a bit or int, any number of them
       u a qunsigned    U a new one      e an int or a qunsigned
   With a v in front an instruction works on all lanes, and with an i on ints or on
   all digits of a qunsigned. */

typedef enum {
    SET0, QSET, TURN, FLIP, LOOK, PUTBIT, JUMP, JUMP0, RZ, SX, X, CZ, GPI, GPI2,
    U1Q, ZZ, ANY, ALL, SET, NAND, NOR, NOT, AND, OR, ARG, PRINT,
    IANY, IALL, ISET, INAND, INOR, INOT, IAND, IOR, IADD, ISUB, IMUL, IDIV, IREST,
    ISHL, ISHR, IEQUAL, ILESS, IARG, PUTINT, WIDTH,
    ILOOK, QISET, QIADD, QISUB, QIMUL, QIUNMUL, QFT
} Code;

static const struct { const char *name, *operands; Code code; } table[] = {
    { "set0", "n", SET0 },      { "qset", "nb", QSET },
    { "turn", "qa*", TURN },    { "flip", "q*", FLIP },
    { "look", "Bq", LOOK },     { "putbit", "b", PUTBIT },
    { "any", "Bw", ANY },       { "all", "Bw", ALL },
    { "jump", "l", JUMP },      { "jump0", "bl", JUMP0 },
    { "rz", "qa", RZ },         { "sx", "q", SX },
    { "x", "q", X },            { "cz", "qq", CZ },
    { "gpi", "qa", GPI },       { "gpi2", "qa", GPI2 },
    { "u1q", "qaa", U1Q },      { "zz", "qq", ZZ },
    { "set", "Bb", SET },       { "not", "Bb", NOT },
    { "nand", "Bbb", NAND },    { "nor", "Bbb", NOR },
    { "and", "Bbb", AND },      { "or", "Bbb", OR },
    { "arg", "B", ARG },        { "print", "p", PRINT },
    { "iset", "Ii", ISET },     { "inot", "Ii", INOT },
    { "inand", "Iii", INAND },  { "inor", "Iii", INOR },
    { "iand", "Iii", IAND },    { "ior", "Iii", IOR },
    { "iadd", "Iii", IADD },    { "isub", "Iii", ISUB },
    { "imul", "Iii", IMUL },    { "idiv", "Iii", IDIV },
    { "irest", "Iii", IREST },  { "ishl", "Iii", ISHL },
    { "ishr", "Iii", ISHR },    { "iequal", "Bii", IEQUAL },
    { "iless", "Bii", ILESS },  { "iany", "Bi", IANY },
    { "iall", "Bi", IALL },     { "iarg", "I", IARG },
    { "putint", "i", PUTINT },  { "width", "Ie", WIDTH },
    { "ilook", "Iu", ILOOK },   { "qiset", "Ui", QISET },
    { "qiadd", "ue*", QIADD },  { "qisub", "ue*", QISUB },
    { "qimul", "uii*", QIMUL }, { "qiunmul", "uii*", QIUNMUL },
    { "qft", "u*", QFT },
};

/* What an instruction works on: a number that is written out, or a place. */
typedef struct {
    enum { NUMBER, QBIT, BIT, INT, LABEL } type;
    integer number;             /* which qbit, bit, int or name; or the number
                                   itself */
    int shared;                 /* one bit for all lanes or digits */
} Operand;

typedef struct {
    Code code;
    int wide;                   /* it works on all lanes, or all digits */
    Operand place[3];
    int places;
    int inputs[MAX_INPUTS], input_count;
    int all[MAX_INPUTS];        /* this input is a whole row: how long it is */
    int one[MAX_INPUTS];        /* this one is the same for all digits */
    double angle[2];
    const char *text;           /* PRINT */
    Operand *values;
    int value_count;
} Instruction;

static Instruction *code;
static int code_count, code_room;

/* The names between [ ], and the labels. Qbits, bits and ints are numbered
   separately, and one with lanes or digits takes a number for each. The number of a label
   is the instruction it stands before, or -1 when we have not seen that yet. */
static struct { char name[64]; int type, number, wide; } *names;
static int name_count, name_room;
static int count_of[LABEL];     /* how many there are of each type */

static const char *file_name;
static int line_number, wrong;
static int has_lanes, lane_count;       /* .simd was seen; how many lanes */
static int has_ints, has_digits;        /* .int was seen, and .qunsigned */

/* How many there are of something. */
enum { ONE, LANES, DIGITS };

static int length_of(int wide)
{
    return wide == LANES ? lane_count : wide == DIGITS ? digit_count : 1;
}

static void complain(const char *what, const char *which)
{
    if (!wrong)
        fprintf(stderr, "%s:%d: error: %s%s\n", file_name, line_number, what,
                which);
    wrong = 1;
}

static void *grow(void *array, int count, int *room, size_t size)
{
    if (count < *room)
        return array;
    *room = *room ? 2 * *room : 64;
    array = realloc(array, *room * size);
    if (!array) {
        fputs("out of memory\n", stderr);
        exit(1);
    }
    return array;
}

static int add_name(const char *name, int type, int number, int wide)
{
    names = grow(names, name_count, &name_room, sizeof *names);
    snprintf(names[name_count].name, sizeof names->name, "%s", name);
    names[name_count].type = type;
    names[name_count].number = number;
    names[name_count].wide = wide;
    return name_count++;
}

/* Returns the index in 'names', or -1. */
static int find_name(const char *name)
{
    for (int i = 0; i < name_count; i++)
        if (strcmp(names[i].name, name) == 0)
            return i;
    return -1;
}

/* The place [name] for an operand of this kind. It is made when it is new, and
   that is only possible where an answer goes. */
static Operand find_place(const Instruction *in, const char *name, char kind)
{
    static const char *const needed[] = {
        [QBIT] = "a qbit is needed here, not ",
        [BIT] = "a bit is needed here, not ",
        [INT] = "an int is needed here, not "
    };
    static const char *const missing[] = {
        [QBIT] = "there is no qbit ", [BIT] = "there is no bit ",
        [INT] = "there is no int "
    };
    int type = strchr("bBw", kind) ? BIT : strchr("iI", kind) ? INT : QBIT;
    int is_new = strchr("nBIU", kind) != NULL, i = find_name(name);
    int wide = strchr("uU", kind) ? DIGITS : in->wide;
    Operand place = { .type = type };

    if (i < 0 && !is_new) {
        complain(missing[type], name);
        return place;
    }
    if (i < 0) {
        i = add_name(name, type, count_of[type], wide);
        count_of[type] += length_of(wide);
    } else if (kind == 'n' || kind == 'U') {
        complain("this name is in use already: ", name);
    } else if (names[i].type != type) {
        complain(needed[type], name);
    } else if (kind == 'b' || kind == 'w') {
        place.shared = !names[i].wide;
        if (kind == 'b' && names[i].wide && !in->wide)
            complain("this has lanes, and needs a v in front of the"
                     " instruction: ", name);
    } else if (kind == 'A') {
        if (!names[i].wide || in->wide)
            complain("'all' is for a simd qbit or a qunsigned, in an instruction"
                     " for one qbit: ", name);
    } else if (kind == 'q' && wide == DIGITS && names[i].wide == ONE) {
        place.shared = 1;
    } else if (names[i].wide != wide) {
        complain(wide == DIGITS ? "a qunsigned is needed here, not "
                 : wide == LANES ? "this has no lanes: "
                 : names[i].wide == LANES ? "this has lanes, and needs a v in"
                   " front of the instruction: "
                 : "this has digits, and needs an i in front of the"
                   " instruction: ", name);
    }
    place.number = names[i].number;
    return place;
}

/* A bit or an int for print: whatever the name stands for. */
static Operand find_value(const Instruction *in, const char *name)
{
    int i = find_name(name);
    return find_place(in, name, i >= 0 && names[i].type == INT ? 'i' : 'w');
}

static int find_label(const char *name)
{
    int i = find_name(name);
    return i >= 0 ? i : add_name(name, LABEL, -1, 0);
}

static double read_angle(const char *text)
{
    char *unit;
    double value = strtod(text, &unit);

    if (unit == text || (strcmp(unit, "d") && strcmp(unit, "r")))
        complain("an angle ends in d or r, not ", text);
    return *unit == 'r' ? value * 180 / acos(-1) : value;
}

static void read_input(Instruction *in, const char *text, int all)
{
    Operand place = find_place(in, text, all ? 'A' : 'q');
    int number = (int)place.number, i = find_name(text);
    int twice = number == in->place[0].number;

    for (int i = 0; i < in->input_count; i++)
        twice = twice || in->inputs[i] == number;
    if (twice)
        complain("the same qbit twice: ", text);
    else if (in->input_count == MAX_INPUTS)
        complain("this is one input too many: ", text);
    else {
        in->all[in->input_count] = all && i >= 0 ? length_of(names[i].wide) : 0;
        in->one[in->input_count] = place.shared;
        in->inputs[in->input_count++] = number;
    }
}

/* A number that is written out, for a bit or an int. */
static int read_number(const char *text, char kind, Operand *operand)
{
    char *end;

    if (kind == 'b' && strcmp(text, "0") && strcmp(text, "1"))
        return 0;
    operand->type = NUMBER;
    operand->number = strtoll(text, &end, 10);
    if (kind == 'i')
        operand->number = fit((unsigned long long)operand->number);
    return end != text && !*end;
}

static void read_operand(Instruction *in, char kind, char *text, int *angles)
{
    size_t length = strlen(text);
    int is_name = length > 2 && text[0] == '[' && text[length - 1] == ']';
    Operand *place = &in->place[in->places];

    if (kind == 'e') {          /* find out which of the two it is */
        int i = find_name(text);
        kind = i >= 0 && names[i].type == QBIT ? 'u' : 'i';
    }
    if (length > 60) {
        complain("this is too long: ", text);
    } else if (kind == 'p') {
        in->values = realloc(in->values,
                             (in->value_count + 1) * sizeof *in->values);
        if (!in->values) {
            fputs("out of memory\n", stderr);
            exit(1);
        }
        place = &in->values[in->value_count++];
        if (is_name)
            *place = find_value(in, text);
        else if (!read_number(text, 'b', place))
            complain("a name between [ ] is needed here, not ", text);
    } else if (kind == 'a') {
        in->angle[(*angles)++] = read_angle(text);
    } else if (kind == 'l') {
        place->type = LABEL;
        place->number = find_label(text);
        in->places++;
    } else if (!is_name) {
        if ((kind != 'b' && kind != 'i') || !read_number(text, kind, place))
            complain("a name between [ ] is needed here, not ", text);
        in->places++;
    } else if (kind == '*' || kind == 'A') {
        read_input(in, text, kind == 'A');
    } else {
        *place = find_place(in, text, kind);
        if (place->type == QBIT && in->places && in->place[0].type == QBIT
            && in->place[0].number == place->number)
            complain("the same qbit twice: ", text);
        in->places++;
    }
}

static int find_instruction(const char *word)
{
    for (size_t i = 0; i < sizeof table / sizeof *table; i++)
        if (strcmp(table[i].name, word) == 0)
            return (int)i;
    return -1;
}

static int can_be_wide(Code code)
{
    return code != JUMP && code != JUMP0 && code != ANY && code != ALL
        && code < ARG;
}

/* These also work on all digits of a qunsigned, with an i in front. */
static int can_have_digits(Code code)
{
    return code == SET0 || code == TURN || code == FLIP
        || (code >= RZ && code <= ZZ);
}

/* The text of a print, between quotes. Returns where the rest of the line
   starts, or NULL. */
static char *read_text(Instruction *in, char *line)
{
    char *from = strchr(line, '"'), *to = from;
    int wanted = 0;

    if (!from)
        return NULL;
    in->text = to;
    for (from++; *from && *from != '"'; to++) {
        char c = *from++;
        if (c == '\\' && *from == 'n') {
            c = '\n';
            from++;
        } else if (c == '\\') {
            unsigned value = 0;
            for (int i = 0; i < 3 && *from >= '0' && *from <= '7'; i++)
                value = value * 8 + (unsigned)(*from++ - '0');
            c = (char)value;
        }
        *to = c;
    }
    if (*from != '"')
        return NULL;
    from++;
    *to = '\0';
    for (const char *t = in->text; *t; t++)
        if (*t == '%' && *++t != '%')
            wanted++;
    in->value_count = -wanted;  /* read_line checks this */
    return from;
}

/* How wide an int or a qunsigned has to be, and the number in the program that
   needs it. */
typedef struct { int bits; const char *why; } Need;
static Need int_need, digits_need;

static int read_directive(const char *word)
{
    static const char blank[] = " \t\r\n,";
    int is_int = !strcmp(word, ".int"), is_qunsigned = !strcmp(word, ".qunsigned");
    char *bits, *why;

    if (strcmp(word, ".simd") && !is_int && !is_qunsigned)
        return 0;
    bits = strtok(NULL, blank);
    why = bits ? strtok(NULL, blank) : NULL;
    if (bits && !why)
        complain("this number is not part of the list, but of the command, like"
                 " -simd 8 or -int 32", "");
    if (is_int)
        has_ints = 1, int_need = (Need){ why ? atoi(bits) : 0, why };
    else if (is_qunsigned)
        has_digits = 1, digits_need = (Need){ why ? atoi(bits) : 0, why };
    else
        has_lanes = 1;
    return 1;
}

/* A line stays in memory, because a print points into it. */
static void read_line(char *line)
{
    static const char blank[] = " \t\r\n,";
    int i, wide = ONE, angles = 0, wanted = 0;
    char *quote = strchr(line, '"'), *rest = NULL;
    size_t before = strcspn(line, ";");
    Instruction *in;
    const char *kind;
    char *word;

    if (quote && quote < line + before)
        *quote = '\0', rest = quote;
    else
        line[before] = '\0';
    word = strtok(line, blank);
    if (word && word[strlen(word) - 1] == ':') {
        int label;              /* first find it: 'names' may move */
        word[strlen(word) - 1] = '\0';
        label = find_label(word);
        if (strlen(word) > 60 || names[label].number >= 0) {
            complain("this label is too long or not the first: ", word);
            return;
        }
        names[label].number = code_count;
        word = strtok(NULL, blank);
    }
    if (!word || read_directive(word))
        return;
    i = find_instruction(word);
    if (i < 0 && (word[0] == 'v' || word[0] == 'i')) {
        wide = word[0] == 'v' ? LANES : DIGITS;
        i = find_instruction(word + 1);
    }
    if (i < 0 || (wide == LANES && !can_be_wide(table[i].code))
        || (wide == DIGITS && !can_have_digits(table[i].code))) {
        complain("unknown instruction: ", word);
        return;
    }
    if (wide == LANES && !has_lanes) {
        complain("a line .simd is needed before the first ", word);
        return;
    }
    if ((wide == DIGITS || table[i].code >= ILOOK) && !has_digits) {
        complain("a line .qunsigned is needed before the first ", word);
        return;
    }
    if (table[i].code >= IANY && !has_ints) {
        complain("a line .int is needed before the first ", word);
        return;
    }
    code = grow(code, code_count, &code_room, sizeof *code);
    in = &code[code_count++];
    memset(in, 0, sizeof *in);
    in->code = table[i].code;
    in->wide = wide;
    if (in->code == PRINT) {
        if (rest) {
            *rest = '"';
            rest = read_text(in, rest);
        }
        if (!rest) {
            complain("a text between quotes is needed here", "");
            return;
        }
        wanted = -in->value_count;
        in->value_count = 0;
        rest[strcspn(rest, ";")] = '\0';
        for (word = strtok(rest, blank); word; word = strtok(NULL, blank))
            read_operand(in, 'p', word, &angles);
        if (in->value_count != wanted)
            complain("this does not fit the text: too many or too few values",
                     "");
        return;
    }
    for (kind = table[i].operands; *kind && *kind != '*'; kind++) {
        word = strtok(NULL, blank);
        if (!word) {
            complain("something is missing after ", table[i].name);
            return;
        }
        read_operand(in, *kind, word, &angles);
    }
    while ((word = strtok(NULL, blank))) {
        if (*kind != '*') {
            complain("this is too much: ", word);
            return;
        }
        if (strcmp(word, "all") == 0) {
            char nothing[] = "";
            word = strtok(NULL, blank);
            read_operand(in, 'A', word ? word : nothing, &angles);
        } else {
            read_operand(in, '*', word, &angles);
        }
    }
}

/* What a program shows goes to the screen, or into 'shown' when counting. */
static char *shown;
static int shown_count, line_is_open;

static void show(char c)
{
    int was_open = line_is_open;

    line_is_open = c != '\n';
    if (!shown)
        putchar(c);
    else if (c == '\n' && !was_open)
        ;                       /* an empty line adds nothing to a count */
    else if (shown_count < MAX_SHOWN)
        shown[shown_count++] = c == '\n' ? ' ' : c;
    else
        shown[MAX_SHOWN - 1] = '+';     /* there was more */
}

static void show_number(integer n)
{
    char text[32];

    snprintf(text, sizeof text, "%lld", n);
    for (const char *t = text; *t; t++)
        show(*t);
}

/* The lanes of one simd bit are a line of their own. */
static void end_line(void)
{
    if (line_is_open)
        show('\n');
}

/* What the bits and ints are now. */
static char *bits;
static integer *ints;

static int bit(const Instruction *in, int which, int lane)
{
    const Operand *place = &in->place[which];

    if (place->type == NUMBER)
        return place->number != 0;
    return bits[place->number + (place->shared ? 0 : lane)];
}

static integer number(const Instruction *in, int which)
{
    const Operand *place = &in->place[which];
    return place->type == NUMBER ? place->number : ints[place->number];
}

/* For any and all: is there a lane with this bit? */
static int has(const Instruction *in, int wanted)
{
    for (int lane = 0; lane < (in->place[1].shared ? 1 : lane_count); lane++)
        if (bit(in, 1, lane) == wanted)
            return 1;
    return 0;
}

static void print(const Instruction *in)
{
    const Operand *value = in->values;

    for (const char *t = in->text; *t; t++) {
        if (*t != '%' || *++t == '%') {
            show(*t);
        } else if (value->type == INT) {
            integer n = ints[value->number];
            if (*t == 'd')
                show_number(n);
            for (int i = int_bits - 1; i >= 0 && *t == 'b'; i--)
                show(n >> i & 1 ? '1' : '0');
            value++;
        } else if (value->type == NUMBER) {
            show(value++->number ? '1' : '0');
        } else {
            int is_wide = !value->shared;
            for (int lane = 0; lane < (is_wide ? lane_count : 1); lane++)
                show(bits[value->number + lane] ? '1' : '0');
            value++;
        }
    }
}

/* The qbits that must be 1 for this instruction, in one lane or for one digit. */
static int inputs[MAX_INPUTS * MAX_LANES];

static int find_inputs(const Instruction *in, int lane)
{
    int count = 0;

    for (int i = 0; i < in->input_count; i++)
        for (int k = 0; k < (in->all[i] ? in->all[i] : 1); k++)
            inputs[count++] = in->inputs[i] + (in->one[i] ? 0 : lane) + k;
    return count;
}

/* An instruction for qbits and bits, in one lane or for one digit. */
static void do_lane(const Instruction *in, int lane)
{
    int q = (int)in->place[0].number + (in->place[0].shared ? 0 : lane);
    int other = (int)in->place[1].number + (in->place[1].shared ? 0 : lane);
    int count = find_inputs(in, lane);

    switch (in->code) {
    case SET0:
    case QSET:                  /* in a loop it may be left over */
        look(q);
        free_group(qbit[q].group);
        start(q, in->code == QSET && bit(in, 1, lane));
        break;
    case TURN:   turn(q, in->angle[0], inputs, count); break;
    case FLIP:   flip(q, inputs, count); break;
    case LOOK:   bits[q] = (char)look(other); break;
    case PUTBIT: show(bit(in, 0, lane) ? '1' : '0'); break;
    case ANY:    bits[q] = has(in, 1); break;
    case ALL:    bits[q] = !has(in, 0); break;
    case SET:    bits[q] = (char)bit(in, 1, lane); break;
    case NOT:    bits[q] = !bit(in, 1, lane); break;
    case NAND:   bits[q] = !(bit(in, 1, lane) && bit(in, 2, lane)); break;
    case NOR:    bits[q] = !(bit(in, 1, lane) || bit(in, 2, lane)); break;
    case AND:    bits[q] = bit(in, 1, lane) && bit(in, 2, lane); break;
    case OR:     bits[q] = bit(in, 1, lane) || bit(in, 2, lane); break;
    case RZ:     phase(q, q, 0, in->angle[0]); break;
    case SX:     pulse(q, 90, 0); break;
    case X:      pulse(q, 180, 0); break;
    case GPI:    pulse(q, 180, in->angle[0]); break;
    case GPI2:   pulse(q, 90, in->angle[0]); break;
    case U1Q:    pulse(q, in->angle[0], in->angle[1]); break;
    case CZ:     phase(q, other, 0, 180); break;
    case ZZ:     phase(q, other, 1, 90); break;
    default:     break;         /* see do_instruction and do_numbers */
    }
}

/* An instruction for ints. */
static void do_numbers(const Instruction *in)
{
    integer a = in->places > 1 ? number(in, 1) : 0;
    integer b = in->places > 2 ? number(in, 2) : 0, answer = 0;
    unsigned long long x = (unsigned long long)a, y = (unsigned long long)b;

    switch (in->code) {
    case IANY:   answer = a != 0; break;
    case IALL:   answer = a == -1; break;
    case IEQUAL: answer = a == b; break;
    case ILESS:  answer = a < b; break;
    case ISET:   answer = a; break;
    case INOT:   answer = ~a; break;
    case INAND:  answer = ~(a & b); break;
    case INOR:   answer = ~(a | b); break;
    case IAND:   answer = a & b; break;
    case IOR:    answer = a | b; break;
    case IADD:   answer = fit(x + y); break;
    case ISUB:   answer = fit(x - y); break;
    case IMUL:   answer = fit(x * y); break;
    case IDIV:   answer = divide(a, b, 0); break;
    case IREST:  answer = divide(a, b, 1); break;
    case ISHL:   answer = shift(a, b, 1); break;
    case ISHR:   answer = shift(a, b, 0); break;
    case PUTINT: show_number(number(in, 0)); return;
    default:     return;
    }
    if (in->place[0].type == BIT)
        bits[in->place[0].number] = (char)answer;
    else
        ints[in->place[0].number] = answer;
}

/* An instruction for a qunsigned as a whole. */
static void do_qunsigned(const Instruction *in)
{
    int first = (int)in->place[0].number, count = find_inputs(in, 0);
    int is_quantum = in->places > 1 && in->place[1].type == QBIT;
    int other = is_quantum ? (int)in->place[1].number : -1;
    integer by = in->places > 1 && !is_quantum ? number(in, 1) : 0, n = 0;

    switch (in->code) {
    case ILOOK:
        for (int k = 0; k < digit_count; k++)
            n |= (integer)look(other + k) << k;
        ints[first] = n;
        break;
    case QISET:                 /* in a loop it may be left over */
        for (int k = 0; k < digit_count; k++) {
            look(first + k);
            free_group(qbit[first + k].group);
            start(first + k, by >> k & 1);
        }
        break;
    case QIADD:
        change(first, PLUS, by, 0, other, inputs, count);
        break;
    case QISUB:
        change(first, MINUS, by, 0, other, inputs, count);
        break;
    case QIMUL:
    case QIUNMUL:
        n = number(in, 2);
        change(first, TIMES, factor(by, n, in->code == QIUNMUL), n, -1, inputs,
               count);
        break;
    default:
        qft(first, inputs, count);
    }
}

/* The values from the command line, in the order of the arg instructions. */
static integer *arg_values;

/* Do instruction 'at', and say which one is next. */
static int do_instruction(int at, int *args)
{
    const Instruction *in = &code[at];
    int lanes = length_of(in->wide);

    switch (in->code) {
    case JUMP:
        return names[in->place[0].number].number;
    case JUMP0:
        return bit(in, 0, 0) ? at + 1 : names[in->place[1].number].number;
    case ARG:
        bits[in->place[0].number] = (char)arg_values[(*args)++];
        break;
    case IARG:
        ints[in->place[0].number] = arg_values[(*args)++];
        break;
    case PRINT:
        print(in);
        break;
    case WIDTH:
        ints[in->place[0].number]
            = in->place[1].type == QBIT ? digit_count : int_bits;
        break;
    default:
        if (in->code >= ILOOK) {
            do_qunsigned(in);
            break;
        }
        if (in->code >= IANY) {
            do_numbers(in);
            break;
        }
        if (in->code == PUTBIT && in->wide)
            end_line();
        for (int lane = 0; lane < lanes; lane++)
            do_lane(in, lane);
        if (in->code == PUTBIT && in->wide)
            end_line();
    }
    if (!shown && (in->code == PUTBIT || in->code == PRINT
                   || in->code == PUTINT))
        fflush(stdout);
    return at + 1;
}

static void run_once(void)
{
    int args = 0;

    for (int q = 0; q < count_of[QBIT]; q++)
        start(q, 0);
    for (int at = 0; at < code_count;)
        at = do_instruction(at, &args);
    end_line();
    for (int q = 0; q < count_of[QBIT]; q++)
        if (qbit[q].k == 0)     /* each group has one first member */
            free_group(qbit[q].group);
}

static int compare(const void *a, const void *b)
{
    return strcmp(*(char *const *)a, *(char *const *)b);
}

static void run_many(long times)
{
    char **all = get_memory(times, sizeof *all);

    shown = get_memory(MAX_SHOWN + 1, 1);
    for (long i = 0; i < times; i++) {
        shown_count = line_is_open = 0;
        run_once();
        while (shown_count && shown[shown_count - 1] == ' ')
            shown_count--;
        all[i] = get_memory(shown_count + 1, 1);
        memcpy(all[i], shown, shown_count);
    }
    qsort(all, times, sizeof *all, compare);
    for (long i = 0, j; i < times; i = j) {
        for (j = i; j < times && !strcmp(all[i], all[j]);)
            j++;
        printf("%s  %ld times\n", all[i], j - i);
    }
    for (long i = 0; i < times; i++)
        free(all[i]);
    free(all);
    free(shown);
    shown = NULL;
}

int read_switches(int *argc, char **argv, Switches *switches)
{
    static const struct { const char *name; long most; const char *message; }
    known[] = {
        { "-n", 1000000, "-n needs how often to run it, 1 to 1000000" },
        { "-simd", MAX_LANES, "-simd needs the number of lanes, 1 to 1024" },
        { "-int", 64, "-int needs the number of bits in an int, 1 to 64" },
        { "-qunsigned", MAX_TOGETHER,
          "-qunsigned needs the number of qbits in a qunsigned, 1 to 20" },
    };
    enum { KNOWN = sizeof known / sizeof *known };
    long value[KNOWN] = { 0 };

    memset(switches, 0, sizeof *switches);
    for (int i = 1; i < *argc; i++) {
        switches->help = !strcmp(argv[i], "-h");
        switches->version = !strcmp(argv[i], "-V");
        if (switches->help || switches->version)
            return 1;
    }
    while (*argc > 1) {
        char *end = "";
        long given;
        int i = 0;

        while (i < KNOWN && strcmp(argv[1], known[i].name))
            i++;
        if (i == KNOWN)
            break;
        given = *argc > 2 ? strtol(argv[2], &end, 10) : 0;
        if (*end || given < 1 || given > known[i].most) {
            fprintf(stderr, "%s\n", known[i].message);
            return 0;
        }
        value[i] = given;
        for (int k = 3; k <= *argc; k++)
            argv[k - 2] = argv[k];
        *argc -= 2;
    }
    switches->times = value[0];
    switches->lanes = (int)value[1];
    switches->int_bits = (int)value[2];
    switches->digits = (int)value[3];
    return 1;
}

/* Show the whole command, with the names of the parameters. */
static void show_usage(const char *name, FILE *file)
{
    fprintf(file, "usage: %s [-n times]", name);
    if (has_lanes)
        fputs(" [-simd 8]", file);
    if (has_ints)
        fprintf(file, " -int %d", int_need.bits > 32 ? 64 : 32);
    if (has_digits)
        fprintf(file, " -qunsigned %d", digits_need.bits > 4 ? digits_need.bits : 4);
    for (int i = 0; i < code_count; i++)
        if (code[i].code == ARG || code[i].code == IARG)
            for (int k = 0; k < name_count; k++)
                if (names[k].type == (code[i].code == ARG ? BIT : INT)
                    && names[k].number == code[i].place[0].number)
                    fprintf(file, " %.*s", (int)strlen(names[k].name) - 2,
                            names[k].name + 1);
    fputc('\n', file);
}

/* The answer to -h. */
static void show_help(const char *name)
{
    show_usage(name, stdout);
    puts("  -n times      run it that often, 1 to 1000000, and count the answers");
    if (has_lanes)
        puts("  -simd 8       how many lanes a simd has, 1 to 1024 (default: 1)");
    if (has_ints)
        printf("  -int %d       how many bits an int has, %d to 64\n",
               int_need.bits > 32 ? 64 : 32, int_need.bits ? int_need.bits : 1);
    if (has_digits)
        printf("  -qunsigned %-2d how many qbits a qunsigned has, %d to 20 and fewer\n"
               "                than an int has bits\n",
               digits_need.bits > 4 ? digits_need.bits : 4,
               digits_need.bits ? digits_need.bits : 1);
    for (int i = 0; i < code_count; i++)
        if (code[i].code == ARG || code[i].code == IARG)
            for (int k = 0; k < name_count; k++)
                if (names[k].type == (code[i].code == ARG ? BIT : INT)
                    && names[k].number == code[i].place[0].number)
                    printf("  %-12.*s  %s\n", (int)strlen(names[k].name) - 2,
                           names[k].name + 1,
                           code[i].code == ARG ? "0 or 1" : "a number");
    puts("  -h            show this help\n"
         "  -V            show which compiler made this");
}

/* One value from the command line. */
static int read_arg(const char *text, Code kind, integer *value)
{
    char *end;

    if (kind == ARG) {
        *value = text[0] == '1';
        return !strcmp(text, "0") || !strcmp(text, "1");
    }
    if (strspn(text, "-0123456789") != strlen(text) || !*text)
        return 0;
    errno = 0;
    *value = strtoll(text, &end, 10);
    if (*end)
        return 0;
    if (errno || fit((unsigned long long)*value) != *value)
        stop("this number does not fit in an int, see -int");
    return 1;
}

/* A number that gets cut off would give wrong answers in silence. */
static int has_room(Need need, int given, const char *type, const char *unit,
                    const char *option)
{
    if (given >= need.bits)
        return 1;
    fprintf(stderr, "%s does not fit in %s of %d %s%s, use %s %d or more\n",
            need.why, type, given, unit, given == 1 ? "" : "s", option, need.bits);
    return 0;
}

/* Do the switches and values fit the program? */
static int check_command(const char *name, const Switches *switches,
                         int arg_count, char **args)
{
    int wanted = 0, fine = 1;

    if (switches->lanes && !has_lanes) {
        fprintf(stderr, "%s: this program has no simd, so no lanes\n", name);
        return 0;
    }
    if (switches->int_bits && !has_ints) {
        fprintf(stderr, "%s: this program has no int, so no width\n", name);
        return 0;
    }
    if (switches->digits && !has_digits) {
        fprintf(stderr, "%s: this program has no qunsigned, so no width\n", name);
        return 0;
    }
    if ((has_ints && !switches->int_bits) || (has_digits && !switches->digits)) {
        fputs(has_digits ? "this program uses int and qunsigned, so choose how"
                           " many bits they have:\n"
                         : "this program uses int, so choose how many bits an int"
                           " has:\n", stderr);
        show_usage(name, stderr);
        return 0;
    }
    if ((has_ints && !has_room(int_need, switches->int_bits, "an int", "bit",
                               "-int"))
        || (has_digits && !has_room(digits_need, switches->digits, "a qunsigned",
                                    "qbit", "-qunsigned")))
        return 0;
    if (has_digits && switches->int_bits <= switches->digits) {
        fprintf(stderr, "looking at a qunsigned gives an int, and that needs one"
                " bit more, for the sign: -int %d or more\n",
                switches->digits + 1);
        return 0;
    }
    arg_values = get_memory(arg_count + 1, sizeof *arg_values);
    for (int i = 0; i < code_count; i++)
        if (code[i].code == ARG || code[i].code == IARG) {
            fine = fine && wanted < arg_count
                && read_arg(args[wanted], code[i].code, &arg_values[wanted]);
            wanted++;
        }
    if (fine && wanted == arg_count)
        return 1;
    show_usage(name, stderr);
    return 0;
}

static void run_program(long times)
{
    struct timespec now;

    bits = get_memory(count_of[BIT] + 1, 1);
    ints = get_memory(count_of[INT] + 1, sizeof *ints);
    qbit = get_memory(count_of[QBIT] + 1, sizeof *qbit);
    timespec_get(&now, TIME_UTC);
    srand((unsigned)(now.tv_sec ^ now.tv_nsec));
    if (times == 0)
        run_once();
    else
        run_many(times);
    free(bits);
    free(ints);
    free(qbit);
}

int run_listing(const char *text, const char *name, const Switches *switches,
                int arg_count, char **args)
{
    char *copy = get_memory(strlen(text) + 1, 1), *line = strcpy(copy, text);

    file_name = name;
    line_number = has_lanes = has_ints = has_digits = wrong = 0;
    int_need = digits_need = (Need){ 0, NULL };
    digit_count = switches->digits ? switches->digits : 1;
    lane_count = switches->lanes ? switches->lanes : 1;
    int_bits = switches->int_bits ? switches->int_bits : 64;
    memset(count_of, 0, sizeof count_of);
    name_count = code_count = 0;
    while (!wrong && *line) {
        size_t length = strcspn(line, "\n");
        int is_last = !line[length];
        line_number++;
        line[length] = '\0';
        read_line(line);
        line += length + !is_last;
    }
    for (int i = 0; i < name_count && !wrong; i++)
        if (names[i].type == LABEL && names[i].number < 0)
            complain("there is no label ", names[i].name);
    if (!wrong && switches->help)
        show_help(name);
    else if (!wrong && !check_command(name, switches, arg_count, args))
        wrong = 1;
    else if (!wrong)
        run_program(switches->times);
    for (int i = 0; i < code_count; i++)
        free(code[i].values);
    free(copy);
    free(arg_values);
    free(code);
    free(names);
    arg_values = NULL;
    code = NULL;
    names = NULL;
    code_room = name_room = 0;
    return wrong;
}
