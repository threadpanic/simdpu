/* Runs a listing of 'bpucc -S', to test that the listing is right.
   usage: bitrun listing [-simd lanes] [-int width] [parameters] */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_LINES 20000
#define MAX_PLACES 500
#define WIDTH 1000

static char lines[MAX_LINES][WIDTH];
static int line_count;

static void die(const char *what, const char *line)
{
    fflush(stdout);
    fprintf(stderr, "bitrun: %s: %s\n", what, line);
    exit(3);
}

/* Cut the next operand off *text. Commas inside "..." do not count. */
static char *next(char **text)
{
    char *start = *text, *s;
    int quoted = 0;
    while (*start == ' ' || *start == ',')
        start++;
    if (!*start)
        return NULL;
    for (s = start; *s && (quoted || *s != ','); s++) {
        if (*s == '\\')
            s++;
        else if (*s == '"')
            quoted = !quoted;
    }
    if (*s)
        *s++ = '\0';
    *text = s;
    return start;
}

static int find_label(const char *name)
{
    size_t length = strlen(name);
    for (int i = 0; i < line_count; i++)
        if (!strncmp(lines[i], name, length) && lines[i][length] == ':')
            return i;
    die("no such label", name);
    return 0;
}

/* A bit or an int, or with 'wide' one for each lane. A plain bit has the same
   bit everywhere and a plain int the same number, so that they can stand for a
   simd one. A constant is an int until somebody wants a bit.

   An int is kept without a sign, from 0 up to 2 to the power 'width'. This is
   not how the compiler does it, so that they can check each other. */
#define MAX_LANES 1024
typedef unsigned long long Number;
typedef struct {
    int wide;
    enum { BIT, INT, CONSTANT, ARRAY } kind;
    struct Array *array;        /* the only thing there is in an ARRAY */
    Number n[MAX_LANES];
} Value;
typedef struct Array {
    int kind;                   /* of what is in it */
    long long size;
    struct Array *next;         /* of the same function */
    Number n[];
} Array;
typedef struct {
    char names[MAX_PLACES][80];
    Value values[MAX_PLACES];
} Places;

static int lanes = 1, width = 0;

static Number cut(Number n)
{
    return width == 64 ? n : n % (1ull << width);
}

static int negative(Number n)
{
    return n >= 1ull << (width - 1);
}

static Value plain(int kind, Number n)
{
    Value v;
    v.wide = 0;
    v.array = NULL;
    v.kind = kind;
    for (int i = 0; i < lanes; i++)
        v.n[i] = n;
    return v;
}

static Value as(int kind, Value v, const char *line)
{
    if (v.kind == CONSTANT) {
        if (kind == BIT && v.n[0] > 1)
            die("this constant is not a bit", line);
        return plain(kind, kind == INT ? cut(v.n[0]) : v.n[0]);
    }
    if (v.kind != kind)
        die(kind == INT ? "this needs an int" : "this needs a bit", line);
    return v;
}

static void show_number(Number n)
{
    if (negative(n))
        printf("-%llu", cut(0 - n));
    else
        printf("%llu", n);
}

static void show(Value v, char letter)
{
    for (int i = 0; i < (v.wide ? lanes : 1); i++) {
        if (v.kind == BIT) {
            putchar('0' + (int)v.n[i]);
            continue;
        }
        if (i)
            putchar(' ');
        if (letter == 'd')
            show_number(v.n[i]);
        else
            for (int b = width - 1; b >= 0; b--)
                putchar('0' + (int)(v.n[i] >> b & 1));
    }
}

static Value *place(Places *places, const char *name, int make)
{
    int i;
    for (i = 0; i < MAX_PLACES && places->names[i][0]; i++)
        if (!strcmp(places->names[i], name))
            return &places->values[i];
    if (!make || i == MAX_PLACES)
        die("no such place", name);
    strcpy(places->names[i], name);
    return &places->values[i];
}

static Value value(Places *places, const char *name)
{
    if (!name)
        die("operand missing", "");
    return *name == '[' ? *place(places, name, 0)
                        : plain(CONSTANT, strtoull(name, NULL, 10));
}

/* The array called 'name'. */
static Array *array_of(Places *places, const char *name, int kind,
                       const char *line)
{
    Value *v = place(places, name, 0);
    if (v->kind != ARRAY || v->array->kind != kind)
        die("this needs another kind of array", line);
    return v->array;
}

/* One of its places, which must be there. */
static Number *in_array(Array *array, Value index, const char *line)
{
    long long i;
    index = as(INT, index, line);
    if (index.wide)
        die("one place at a time", line);
    i = negative(index.n[0]) ? -1 : (long long)index.n[0];
    if (i < 0 || i >= array->size) {
        fflush(stdout);
        fputs("\nthere is no such place in the array\n", stderr);
        exit(2);
    }
    return &array->n[i];
}

static int stop(const char *message)
{
    fflush(stdout);
    fprintf(stderr, "\n%s\n", message);
    exit(2);
}

static int getbit(void)
{
    int c;
    while (isspace(c = getchar()))
        ;
    if (c != '0' && c != '1')
        stop("getbit");
    return c == '1';
}

/* The number that this text is. */
static Number number(const char *s)
{
    int minus = *s == '-';
    Number n = 0, most = (1ull << (width - 1)) - !minus;
    if (!isdigit((unsigned char)s[minus]))
        stop("a number is needed");
    for (s += minus; isdigit((unsigned char)*s); s++) {
        if (n > most / 10 || n * 10 > most - (Number)(*s - '0')
            || (Number)(*s - '0') > most)
            stop("this number is too big");
        n = n * 10 + (Number)(*s - '0');
    }
    if (*s)
        stop("a number is needed");
    return cut(minus ? 0 - n : n);
}

static Number getint(void)
{
    char text[200];
    int c, length = 0;
    while (isspace(c = getchar()))
        ;
    for (; isdigit(c) || (c == '-' && !length); c = getchar())
        if (length < 199)
            text[length++] = (char)c;
    ungetc(c, stdin);
    text[length] = '\0';
    return number(text);
}

static void print(Places *places, char *text, char *rest)
{
    for (char *s = text + 1; s[1]; s++) {
        if (*s == '\\' && s[1] == 'n') {
            putchar('\n');
            s++;
        } else if (*s == '\\') {
            putchar((s[1] - '0') * 64 + (s[2] - '0') * 8 + s[3] - '0');
            s += 3;
        } else if (*s == '%') {
            if (*++s == '%')
                putchar('%');
            else {
                Value v = value(places, next(&rest));
                if (v.kind == CONSTANT)
                    v = as(v.n[0] > 1 ? INT : BIT, v, text);
                show(v, *s);
            }
        } else {
            putchar(*s);
        }
    }
}

/* One step of arithmetic or logic, for one lane. A bit is a number below 2, so
   'most' says which bits there are. */
static Number work_out(const char *word, Number a, Number b, Number most,
                       const char *line)
{
    if (!strcmp(word, "set"))   return a;
    if (!strcmp(word, "not"))   return most - a;
    if (!strcmp(word, "nand"))  return most - (a & b);
    if (!strcmp(word, "nor"))   return most - (a | b);
    if (!strcmp(word, "and"))   return a & b;
    if (!strcmp(word, "or"))    return a | b;
    if (most == 1 && line[4] != 'i' && line[5] != 'i')
        die("this works on ints only", line);
    if (!strcmp(word, "add"))   return cut(a + b);
    if (!strcmp(word, "sub"))   return cut(a - b);
    if (!strcmp(word, "mul"))   return cut(a * b);
    if (!strcmp(word, "div") || !strcmp(word, "rest")) {
        /* Without signs, and the sign afterwards. */
        Number p = negative(a) ? cut(0 - a) : a, q = negative(b) ? cut(0 - b) : b;
        int minus = word[0] == 'd' ? negative(a) != negative(b) : negative(a);
        if (!b)
            stop("this program divides by zero");
        p = word[0] == 'd' ? p / q : p % q;
        return cut(minus ? 0 - p : p);
    }
    if (!strcmp(word, "equal")) return a == b;
    if (!strcmp(word, "less"))  return negative(a) != negative(b) ? negative(a)
                                                                  : a < b;
    if (!strcmp(word, "shl")) {
        for (; b && a; b--)
            a = cut(a * 2);
        return a;
    }
    if (!strcmp(word, "shr")) {
        Number sign = negative(a) ? 1ull << (width - 1) : 0;
        for (int i = 0; b && i < width; b--, i++)
            a = a / 2 + sign;
        return a;
    }
    die("unknown instruction", line);
    return 0;
}

/* Returns the answer, or 0 for a function that returns nothing. */
static Value run(const char *function, const Value *args, int arg_count, int *gave)
{
    Places *places = calloc(1, sizeof *places);
    Array *arrays = NULL;
    int at = find_label(function), i = 0;
    char line[WIDTH], *rest, *name;

    strcpy(line, strchr(lines[at], ':') + 1);
    for (rest = line; (name = next(&rest)); i++) {
        int is_int = !strncmp(name, "int ", 4);
        char *is_array = strstr(name, "array ");
        if (i < arg_count && is_array) {
            if (args[i].kind != ARRAY || args[i].array->kind != (is_int ? INT : BIT))
                die("this needs an array", lines[at]);
            *place(places, is_array + 6, 1) = args[i];
        } else if (i < arg_count)
            *place(places, name + 4 * is_int, 1) =
                as(is_int ? INT : BIT, args[i], lines[at]);
    }
    if (i != arg_count)
        stop("wrong number of parameters");
    for (at++; at < line_count; at++) {
        char words[20], *word = words, *to, *a, *b;
        int wide, kind;
        if (lines[at][0] != ' ')
            continue;
        strcpy(line, lines[at]);
        sscanf(line, "%19s", words);
        rest = strstr(line, words) + strlen(words);
        wide = word[0] == 'v';
        word += wide;
        kind = word[0] == 'i' ? INT : BIT;
        word += kind == INT;
        if (!strcmp(word, "ret")) {
            a = next(&rest);
            Value result = a ? value(places, a) : plain(BIT, 0);
            *gave = a != NULL;
            while (arrays) {
                Array *after = arrays->next;
                free(arrays);
                arrays = after;
            }
            free(places);
            return result;
        } else if (!strcmp(word, "jump")) {
            at = find_label(next(&rest));
        } else if (!strcmp(word, "jump0")) {
            a = next(&rest);
            b = next(&rest);
            Value v = as(BIT, value(places, a), lines[at]);
            if (v.wide)
                die("a jump needs one bit", lines[at]);
            if (!v.n[0])
                at = find_label(b);
        } else if (!strcmp(word, "print")) {
            a = next(&rest);
            print(places, a, rest);
        } else if (!strcmp(word, "putbit") || !strcmp(word, "putint")) {
            Value v = as(word[3] == 'i' ? INT : BIT,
                         value(places, next(&rest)), lines[at]);
            v.wide = wide || v.wide;
            if (v.wide != wide)
                die("this has lanes, and needs a v in front", lines[at]);
            show(v, 'd');
            if (wide)
                putchar('\n');
        } else if (!strcmp(word, "getbit") || !strcmp(word, "getint")) {
            int is_int = word[3] == 'i';
            Value v = plain(is_int ? INT : BIT, 0);
            fflush(stdout);
            for (int i = 0; i < (wide ? lanes : 1); i++)
                v.n[i] = is_int ? getint() : (Number)getbit();
            if (!wide)
                v = plain(v.kind, v.n[0]);
            v.wide = wide;
            *place(places, next(&rest), 1) = v;
        } else if (!strcmp(word, "any") || !strcmp(word, "all")) {
            int is_any = !strcmp(word, "any"), found = 0;
            Number most = kind == INT ? cut(~0ull) : 1;
            to = next(&rest);
            Value v = as(kind, value(places, next(&rest)), lines[at]);
            /* any: something is not 0. all: nothing is not full. */
            for (int i = 0; i < lanes; i++) {
                int here = is_any ? v.n[i] != 0 : v.n[i] != most;
                found = found || here;
                v.n[i] = (Number)(here == is_any);
            }
            v.kind = BIT;
            v.wide = 1;
            *place(places, to, 1) = wide ? v : plain(BIT, found == is_any);
        } else if (!strcmp(word, "array")) {
            Value v = plain(ARRAY, 0);
            to = next(&rest);
            long long size = atoll(next(&rest));
            v.array = calloc(1, sizeof *v.array + (size_t)size * sizeof(Number));
            v.array->kind = kind;
            v.array->size = size;
            v.array->next = arrays;
            arrays = v.array;
            *place(places, to, 1) = v;
        } else if (!strcmp(word, "load")) {
            to = next(&rest);
            Array *array = array_of(places, next(&rest), kind, lines[at]);
            *place(places, to, 1) =
                plain(kind, *in_array(array, value(places, next(&rest)), lines[at]));
        } else if (!strcmp(word, "store")) {
            Array *array = array_of(places, next(&rest), kind, lines[at]);
            Number *n = in_array(array, value(places, next(&rest)), lines[at]);
            Value v = as(kind, value(places, next(&rest)), lines[at]);
            if (v.wide)
                die("one value at a time", lines[at]);
            *n = v.n[0];
        } else if (!strcmp(word, "call")) {
            Value numbers[20], result;
            int count = 0, given;
            to = next(&rest);
            char *f = *to == '[' ? next(&rest) : to;
            while ((a = next(&rest)))
                numbers[count++] = value(places, a);
            result = run(f, numbers, count, &given);
            if (given != (to != f))
                die("answer lost or missing", lines[at]);
            if (to != f)
                *place(places, to, 1) = as(result.kind == CONSTANT ? BIT
                                           : (int)result.kind, result, lines[at]);
        } else {
            to = next(&rest);
            Value x = as(kind, value(places, next(&rest)), lines[at]);
            Value y = plain(kind, 0);
            if (strcmp(word, "set") && strcmp(word, "not"))
                y = as(kind, value(places, next(&rest)), lines[at]);
            if (!wide && (x.wide || y.wide))
                die("this has lanes, and needs a v in front", lines[at]);
            for (int i = 0; i < lanes; i++)
                x.n[i] = work_out(word, x.n[i], y.n[i],
                                  kind == INT ? cut(~0ull) : 1, lines[at]);
            if (!strcmp(word, "equal") || !strcmp(word, "less"))
                x.kind = BIT;
            x.wide = wide;
            *place(places, to, 1) = x;
        }
    }
    die("ran past the end", function);
    return plain(BIT, 0);
}

int main(int argc, char **argv)
{
    static Value args[20];
    Value result;
    char line[WIDTH], *rest = line;
    int gave, first = 2, given = 0, uses_int = 0, needed = 0;
    char why[80] = "";
    const char *usage =
        "usage: bitrun listing [-simd lanes] [-int width] [parameters]\n";
    FILE *file;

    if (argc > 1 && !strcmp(argv[1], "-h")) {
        fputs(usage, stdout);
        return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "-V")) {
        puts("bitrun " BPUCC_VERSION);
        return 0;
    }
    file = argc > 1 ? fopen(argv[1], "r") : NULL;
    if (!file) {
        fputs(usage, stderr);
        return 3;
    }
    while (line_count < MAX_LINES && fgets(lines[line_count], WIDTH, file)) {
        /* A comment may be longer than we have room for. */
        if (lines[line_count][0] == ';' && !strchr(lines[line_count], '\n'))
            for (int c; (c = getc(file)) != EOF && c != '\n';)
                ;
        lines[line_count][strcspn(lines[line_count], "\n")] = '\0';
        if (line_count == 0 && lines[0][0] != ';') {
            fprintf(stderr, "bitrun: %s is not a list of instructions from"
                    " 'bpucc -S'. If it is a program, just run it.\n", argv[1]);
            return 3;
        }
        line_count++;
    }
    fclose(file);
    for (; first + 1 < argc && first < 6; first += 2) {
        if (!strcmp(argv[first], "-simd"))
            lanes = atoi(argv[first + 1]);
        else if (!strcmp(argv[first], "-int"))
            width = atoi(argv[first + 1]), given = 1;
        else
            break;
    }
    if (lanes < 1 || lanes > MAX_LANES)
        stop("-simd needs the number of lanes, 1 to 1024");
    for (int i = 0; i < line_count && !uses_int; i++)
        if (!strncmp(lines[i], "    .int", 8)) {
            uses_int = 1;
            sscanf(lines[i] + 8, "%d, %79s", &needed, why);
        }
    if (uses_int && !given)
        stop("this list uses int, so choose how many bits an int has: -int 32");
    if (given && (width < 1 || width > 64))
        stop("-int needs the number of bits in an int, 1 to 64");
    if (given && width < needed) {
        fprintf(stderr, "\n%s does not fit in an int of %d bit%s, use -int %d or"
                " more\n", why, width, width == 1 ? "" : "s", needed);
        return 2;
    }
    if (argc - first > 20)
        stop("too many parameters");
    /* The function's own line says which ones are ints. */
    strcpy(line, strchr(lines[find_label("main")], ':') + 1);
    for (int i = first; i < argc; i++) {
        char *name = next(&rest);
        if (name && !strncmp(name, "int ", 4))
            args[i - first] = plain(INT, number(argv[i]));
        else if (strcmp(argv[i], "0") && strcmp(argv[i], "1"))
            stop("parameters are 0 or 1");
        else
            args[i - first] = plain(BIT, argv[i][0] == '1');
    }
    result = run("main", args, argc - first, &gave);
    return gave ? !result.n[0] : 0;
}
