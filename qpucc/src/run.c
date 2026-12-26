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
   or turn uses qbits of both. A qbit that was looked at leaves its group. So
   there can be very many qbits, but only 20 that depend on each other. */
#include "run.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define MAX_TOGETHER 20
#define MAX_INPUTS 20
#define MAX_LANES 512
#define MAX_SHOWN 4000          /* what one run may show, when counting */

typedef struct {
    int count;
    int member[MAX_TOGETHER];   /* bit k of a row is the qbit member[k] */
    double *re, *im;
} Group;

static struct { Group *group; int k; } *qbit;
static int qbit_count;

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
    int matter[MAX_INPUTS], n = 0;

    for (int i = 0; i < count; i++) {
        int value = certain(inputs[i]);
        if (value == 0)
            return 0;
        if (value < 0)
            matter[n++] = inputs[i];
    }
    for (int i = 0; i < n; i++)
        join(q, matter[i]);
    *mask = 0;
    for (int i = 0; i < n; i++)
        *mask |= 1L << qbit[matter[i]].k;
    return 1;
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
    Group *g = qbit[q].group;
    int k = qbit[q].k, answer;
    double one = 0, all = 0, scale;
    long below = (1L << k) - 1;

    for (long i = 0; i < 1L << g->count; i++) {
        double p = g->re[i] * g->re[i] + g->im[i] * g->im[i];
        all += p;
        if (i >> k & 1)
            one += p;
    }
    /* Rounding must not turn "never" into "almost never". */
    if (one < 1e-12 * all)
        answer = 0;
    else if (all - one < 1e-12 * all)
        answer = 1;
    else
        answer = rand() / (RAND_MAX + 1.0) * all < one;

    if (g->count == 1) {
        free_group(g);
    } else {
        scale = 1 / sqrt(answer ? one : all - one);
        g->count--;
        for (long i = 0; i < 1L << g->count; i++) {
            long row = (i & below) | (i & ~below) << 1 | (long)answer << k;
            g->re[i] = g->re[row] * scale;
            g->im[i] = g->im[row] * scale;
        }
        for (int i = k; i < g->count; i++) {
            g->member[i] = g->member[i + 1];
            qbit[g->member[i]].k = i;
        }
    }
    start(q, answer);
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

/* The instructions. 'operands': q a qbit, n a new qbit, b a bit, x a new bit,
   a an angle, l a label, * any number of qbits as inputs. With a v in front an
   instruction works on all lanes. */

typedef enum {
    SET0, TURN, FLIP, LOOK, PUTBIT, JUMP, JUMP0, RZ, SX, X, CZ, GPI, GPI2, U1Q,
    ZZ
} Code;

static const struct { const char *name, *operands; Code code; } table[] = {
    { "set0", "n", SET0 },      { "turn", "qa*", TURN },
    { "flip", "q*", FLIP },     { "look", "xq", LOOK },
    { "putbit", "b", PUTBIT },
    { "jump", "l", JUMP },      { "jump0", "bl", JUMP0 },
    { "rz", "qa", RZ },         { "sx", "q", SX },
    { "x", "q", X },            { "cz", "qq", CZ },
    { "gpi", "qa", GPI },       { "gpi2", "qa", GPI2 },
    { "u1q", "qaa", U1Q },      { "zz", "qq", ZZ },
};

typedef struct {
    Code code;
    int wide;                   /* it works on all lanes */
    int place[2];               /* the qbits, bits and labels */
    int places;
    int one_bit;                /* a bit that all lanes share */
    int inputs[MAX_INPUTS], input_count;
    double angle[2];
} Instruction;

static Instruction *code;
static int code_count, code_room;

/* The names between [ ], and the labels. Qbits and bits are numbered
   separately, and one with lanes takes a number for each. The number of a label
   is the instruction it stands before, or -1 when we have not seen that yet. */
enum { QBIT, BIT, LABEL };
static struct { char name[64]; int type, number, wide; } *names;
static int name_count, name_room, bit_count;

static const char *file_name;
static int line_number, wrong;
static int has_lanes, lane_count;       /* .simd was seen; how many lanes */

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

static int find_place(Instruction *in, const char *name, char kind)
{
    int type = kind == 'b' || kind == 'x' ? BIT : QBIT;
    int is_new = kind == 'n' || kind == 'x', i = find_name(name);
    int *count = type == BIT ? &bit_count : &qbit_count;

    if (i < 0 && !is_new) {
        complain(type == BIT ? "there is no bit " : "there is no qbit ", name);
        return 0;
    }
    if (i >= 0) {
        if (is_new)
            complain("this name is in use already: ", name);
        else if (names[i].type != type)
            complain(type == BIT ? "a bit is needed here, not "
                                 : "a qbit is needed here, not ", name);
        else if (kind == 'b' && !names[i].wide)
            in->one_bit = 1;
        else if (names[i].wide != in->wide)
            complain(in->wide ? "this has no lanes: " : "this has lanes, and needs"
                     " a v in front of the instruction: ", name);
        return names[i].number;
    }
    i = add_name(name, type, *count, in->wide);
    *count += in->wide ? lane_count : 1;
    return names[i].number;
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

static void read_input(Instruction *in, const char *text, int number)
{
    int twice = number == in->place[0];

    for (int i = 0; i < in->input_count; i++)
        twice = twice || in->inputs[i] == number;
    if (twice)
        complain("the same qbit twice: ", text);
    else if (in->input_count == MAX_INPUTS)
        complain("this is one input too many: ", text);
    else
        in->inputs[in->input_count++] = number;
}

static void read_operand(Instruction *in, char kind, const char *text,
                         int *angles)
{
    int is_name = text[0] == '[' && text[strlen(text) - 1] == ']', number;

    if (strlen(text) > 60) {
        complain("this is too long: ", text);
    } else if (kind == 'a') {
        in->angle[(*angles)++] = read_angle(text);
    } else if (kind == 'l') {
        in->place[in->places++] = find_label(text);
    } else if (kind == 'b' && (!strcmp(text, "0") || !strcmp(text, "1"))) {
        in->place[in->places++] = text[0] == '1' ? -1 : -2;
        in->one_bit = 1;
    } else if (!is_name) {
        complain("a name between [ ] is needed here, not ", text);
    } else {
        number = find_place(in, text, kind == '*' ? 'q' : kind);
        if (kind == '*') {
            read_input(in, text, number);
        } else {
            if (in->code != LOOK && in->places && in->place[0] == number)
                complain("the same qbit twice: ", text);
            in->place[in->places++] = number;
        }
    }
}

static int find_instruction(const char *word)
{
    for (size_t i = 0; i < sizeof table / sizeof *table; i++)
        if (strcmp(table[i].name, word) == 0)
            return (int)i;
    return -1;
}

static void read_line(char *line)
{
    static const char blank[] = " \t\r\n,";
    int i, wide, angles = 0;
    Instruction *in;
    const char *kind;
    char *word;

    line[strcspn(line, ";")] = '\0';
    word = strtok(line, blank);
    if (word && word[strlen(word) - 1] == ':') {
        word[strlen(word) - 1] = '\0';
        if (strlen(word) > 60 || names[find_label(word)].number >= 0) {
            complain("this label is too long or not the first: ", word);
            return;
        }
        names[find_label(word)].number = code_count;
        word = strtok(NULL, blank);
    }
    if (!word)
        return;
    if (strcmp(word, ".simd") == 0) {
        has_lanes = 1;
        if (strtok(NULL, blank))
            complain("the number of lanes is not part of the list, but of the"
                     " command: -simd 8", "");
        return;
    }
    i = find_instruction(word);
    wide = i < 0 && word[0] == 'v';
    if (wide)
        i = find_instruction(word + 1);
    if (i < 0 || (wide && (table[i].code == JUMP || table[i].code == JUMP0))) {
        complain("unknown instruction: ", word);
        return;
    }
    if (wide && !has_lanes) {
        complain("a line .simd is needed before the first ", word);
        return;
    }
    code = grow(code, code_count, &code_room, sizeof *code);
    in = &code[code_count++];
    memset(in, 0, sizeof *in);
    in->code = table[i].code;
    in->wide = wide;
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
        read_operand(in, '*', word, &angles);
    }
}

/* What a program shows goes to the screen, or into 'shown' when counting. The
   lanes of one simd bit are a line of their own. */
static char *shown;
static int shown_count, line_is_open;

static void show(char c)
{
    if (c != '\n')
        line_is_open = 1;
    else if (!line_is_open)
        return;
    else
        line_is_open = 0;
    if (!shown)
        putchar(c);
    else if (shown_count < MAX_SHOWN)
        shown[shown_count++] = c == '\n' ? ' ' : c;
    else
        shown[MAX_SHOWN - 1] = '+';     /* there was more */
}

static int value(const char *bits, const Instruction *in, int lane)
{
    int place = in->place[0];
    if (place < 0)
        return place == -1;
    return bits[in->one_bit ? place : place + lane];
}

static void do_lane(const Instruction *in, int lane, char *bits)
{
    int q = in->place[0] + lane, a = in->place[1] + lane;
    int inputs[MAX_INPUTS];

    for (int i = 0; i < in->input_count; i++)
        inputs[i] = in->inputs[i] + lane;

    switch (in->code) {
    case SET0:                  /* in a loop it may be left over */
        look(q);
        free_group(qbit[q].group);
        start(q, 0);
        break;
    case TURN:   turn(q, in->angle[0], inputs, in->input_count); break;
    case FLIP:   flip(q, inputs, in->input_count); break;
    case LOOK:   bits[q] = (char)look(a); break;
    case PUTBIT: show(value(bits, in, lane) ? '1' : '0'); break;
    case RZ:     phase(q, q, 0, in->angle[0]); break;
    case SX:     pulse(q, 90, 0); break;
    case X:      pulse(q, 180, 0); break;
    case GPI:    pulse(q, 180, in->angle[0]); break;
    case GPI2:   pulse(q, 90, in->angle[0]); break;
    case U1Q:    pulse(q, in->angle[0], in->angle[1]); break;
    case CZ:     phase(q, a, 0, 180); break;
    case ZZ:     phase(q, a, 1, 90); break;
    case JUMP:
    case JUMP0:  break;         /* see run_once */
    }
}

static void run_once(char *bits)
{
    for (int q = 0; q < qbit_count; q++)
        start(q, 0);
    for (int at = 0; at < code_count; at++) {
        const Instruction *in = &code[at];

        if (in->code == JUMP) {
            at = names[in->place[0]].number - 1;
        } else if (in->code == JUMP0) {
            if (!value(bits, in, 0))
                at = names[in->place[1]].number - 1;
        } else {
            int lanes = in->wide ? lane_count : 1;

            if (in->code == PUTBIT && in->wide)
                show('\n');
            for (int lane = 0; lane < lanes; lane++)
                do_lane(in, lane, bits);
            if (in->code == PUTBIT && in->wide)
                show('\n');
            if (in->code == PUTBIT && !shown)
                fflush(stdout);
        }
    }
    show('\n');
    for (int q = 0; q < qbit_count; q++)
        if (qbit[q].k == 0)     /* each group has one first member */
            free_group(qbit[q].group);
}

static int compare(const void *a, const void *b)
{
    return strcmp(*(char *const *)a, *(char *const *)b);
}

static void run_many(char *bits, long times)
{
    char **all = get_memory(times, sizeof *all);

    shown = get_memory(MAX_SHOWN + 1, 1);
    for (long i = 0; i < times; i++) {
        shown_count = line_is_open = 0;
        run_once(bits);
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

int read_switches(int *argc, char **argv, long *times, int *lanes)
{
    *times = *lanes = 0;
    while (*argc > 1) {
        int counts = strcmp(argv[1], "-n") == 0;
        long number;
        char *end;

        if (!counts && strcmp(argv[1], "-simd") != 0)
            break;
        if (*argc < 3)
            return 0;
        number = strtol(argv[2], &end, 10);
        if (*end || number < 1 || number > (counts ? 1000000 : MAX_LANES))
            return 0;
        if (counts)
            *times = number;
        else
            *lanes = (int)number;
        for (int i = 3; i <= *argc; i++)
            argv[i - 2] = argv[i];
        *argc -= 2;
    }
    return 1;
}

int run_listing(const char *text, const char *name, long times, int lanes)
{
    char line[1000];
    struct timespec now;

    file_name = name;
    line_number = has_lanes = wrong = 0;
    lane_count = lanes ? lanes : 1;
    qbit_count = bit_count = name_count = code_count = 0;
    while (!wrong && *text) {
        size_t length = strcspn(text, "\n");
        line_number++;
        if (length >= sizeof line) {
            complain("this line is too long", "");
            break;
        }
        memcpy(line, text, length);
        line[length] = '\0';
        read_line(line);
        text += length + (text[length] == '\n');
    }
    for (int i = 0; i < name_count && !wrong; i++)
        if (names[i].type == LABEL && names[i].number < 0)
            complain("there is no label ", names[i].name);
    if (!wrong && lanes && !has_lanes) {
        fprintf(stderr, "%s: this program has no simd, so no lanes\n", name);
        wrong = 1;
    }
    if (!wrong) {
        char *bits = get_memory(bit_count + 1, 1);
        qbit = get_memory(qbit_count + 1, sizeof *qbit);
        timespec_get(&now, TIME_UTC);
        srand((unsigned)(now.tv_sec ^ now.tv_nsec));
        if (times == 0)
            run_once(bits);
        else
            run_many(bits, times);
        free(bits);
        free(qbit);
    }
    free(code);
    free(names);
    code = NULL;
    names = NULL;
    code_room = name_room = 0;
    return wrong;
}
