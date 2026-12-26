/* Runs a listing of 'bpucc -S', to test that the listing is right.
   usage: bitrun listing [-simd lanes] [0|1 ...] */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_LINES 20000
#define MAX_PLACES 500
#define WIDTH 1000

static char lines[MAX_LINES][WIDTH];
static int line_count;

/* A bit, or a simd bit: one bit for each lane. A plain bit has the same bit
   everywhere, so that it can stand for a simd bit. */
#define WORDS 8                 /* 512 lanes */
typedef struct { int wide; unsigned long long w[WORDS]; } Value;
typedef struct { char name[80]; Value value; } Place;

static int lanes = 1;

static Value plain(int bit)
{
    Value v = { 0 };
    for (int i = 0; i < WORDS; i++)
        v.w[i] = bit ? ~0ull : 0;
    return v;
}

static int lane(Value v, int i)
{
    return v.w[i / 64] >> i % 64 & 1;
}

static void show(Value v)
{
    for (int i = 0; i < (v.wide ? lanes : 1); i++)
        putchar('0' + lane(v, i));
}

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

static Value *place(Place *places, const char *name, int make)
{
    int i;
    for (i = 0; i < MAX_PLACES && places[i].name[0]; i++)
        if (!strcmp(places[i].name, name))
            return &places[i].value;
    if (!make || i == MAX_PLACES)
        die("no such place", name);
    strcpy(places[i].name, name);
    return &places[i].value;
}

static Value value(Place *places, const char *name)
{
    if (!name)
        die("operand missing", "");
    return *name == '[' ? *place(places, name, 0) : plain(atoi(name));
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

static void print(Place *places, char *text, char *rest)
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
            else
                show(value(places, next(&rest)));
        } else {
            putchar(*s);
        }
    }
}

/* Returns the bit, or 0 for a function that returns nothing. */
static Value run(const char *function, const Value *args, int arg_count, int *gave)
{
    Place *places = calloc(MAX_PLACES, sizeof *places);
    int at = find_label(function), i = 0;
    char line[WIDTH], *rest, *name;

    strcpy(line, strchr(lines[at], ':') + 1);
    for (rest = line; (name = next(&rest)); i++)
        *place(places, name, 1) = i < arg_count ? args[i] : plain(0);
    if (i != arg_count)
        stop("wrong number of parameters");
    for (at++; at < line_count; at++) {
        char words[20], *word = words, *to, *a, *b;
        int wide;
        if (lines[at][0] != ' ')
            continue;
        strcpy(line, lines[at]);
        sscanf(line, "%19s", words);
        rest = strstr(line, words) + strlen(words);
        wide = word[0] == 'v';
        word += wide;
        if (!strcmp(word, "ret")) {
            a = next(&rest);
            Value result = a ? value(places, a) : plain(0);
            *gave = a != NULL;
            free(places);
            return result;
        } else if (!strcmp(word, "jump")) {
            at = find_label(next(&rest));
        } else if (!strcmp(word, "jump0")) {
            a = next(&rest);
            b = next(&rest);
            if (value(places, a).wide)
                die("a jump needs one bit", lines[at]);
            if (!lane(value(places, a), 0))
                at = find_label(b);
        } else if (!strcmp(word, "print")) {
            a = next(&rest);
            print(places, a, rest);
        } else if (!strcmp(word, "putbit")) {
            Value v = value(places, next(&rest));
            v.wide = wide || v.wide;
            if (v.wide != wide)
                die("this has lanes, and needs vputbit", lines[at]);
            show(v);
            if (wide)
                putchar('\n');
        } else if (!strcmp(word, "getbit")) {
            Value v = plain(0);
            fflush(stdout);
            if (!wide)
                v = plain(getbit());
            for (int i = 0; wide && i < lanes; i++)
                v.w[i / 64] = (v.w[i / 64] & ~(1ull << i % 64))
                            | (unsigned long long)getbit() << i % 64;
            v.wide = wide;
            *place(places, next(&rest), 1) = v;
        } else if (!strcmp(word, "call")) {
            Value numbers[MAX_PLACES], result;
            int count = 0, given;
            to = next(&rest);
            char *f = *to == '[' ? next(&rest) : to;
            while ((a = next(&rest)))
                numbers[count++] = value(places, a);
            result = run(f, numbers, count, &given);
            if (given != (to != f))
                die("answer lost or missing", lines[at]);
            if (to != f)
                *place(places, to, 1) = result;
        } else {
            to = next(&rest);
            Value x = value(places, next(&rest)), y = plain(0);
            if (strcmp(word, "set") && strcmp(word, "not"))
                y = value(places, next(&rest));
            if (!wide && (x.wide || y.wide))
                die("this has lanes, and needs a v in front", lines[at]);
            for (int i = 0; i < WORDS; i++) {
                unsigned long long p = x.w[i], q = y.w[i];
                if (!strcmp(word, "set"))       x.w[i] = p;
                else if (!strcmp(word, "not"))  x.w[i] = ~p;
                else if (!strcmp(word, "nand")) x.w[i] = ~(p & q);
                else if (!strcmp(word, "nor"))  x.w[i] = ~(p | q);
                else if (!strcmp(word, "and"))  x.w[i] = p & q;
                else if (!strcmp(word, "or"))   x.w[i] = p | q;
                else die("unknown instruction", lines[at]);
            }
            x.wide = wide;
            *place(places, to, 1) = x;
        }
    }
    die("ran past the end", function);
    return plain(0);
}

int main(int argc, char **argv)
{
    Value args[MAX_PLACES], result;
    int gave, first = 2;
    FILE *file = argc > 1 ? fopen(argv[1], "r") : NULL;

    if (!file) {
        fputs("usage: bitrun listing [-simd lanes] [0|1 ...]\n", stderr);
        return 3;
    }
    while (line_count < MAX_LINES && fgets(lines[line_count], WIDTH, file)) {
        lines[line_count][strcspn(lines[line_count], "\n")] = '\0';
        if (line_count == 0 && lines[0][0] != ';') {
            fprintf(stderr, "bitrun: %s is not a list of instructions from"
                    " 'bpucc -S'. If it is a program, just run it.\n", argv[1]);
            return 3;
        }
        line_count++;
    }
    fclose(file);
    if (argc > 3 && !strcmp(argv[2], "-simd")) {
        lanes = atoi(argv[3]);
        if (lanes < 1 || lanes > 64 * WORDS)
            stop("-simd needs the number of lanes, 1 to 512");
        first = 4;
    }
    for (int i = first; i < argc; i++) {
        if (strcmp(argv[i], "0") && strcmp(argv[i], "1"))
            stop("parameters are 0 or 1");
        args[i - first] = plain(argv[i][0] == '1');
    }
    result = run("main", args, argc - first, &gave);
    return gave ? !lane(result, 0) : 0;
}
