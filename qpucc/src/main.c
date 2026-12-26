/* qpucc: reads a program, checks it, turns it into a list of instructions, and
   makes a program that runs those on a simulated quantum computer. */
#include "ast.h"
#include "parser.h"
#include "lexer.h"

#include <errno.h>
#include <signal.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

int error_count;
int uses_simd;
int uses_int;
int uses_qunsigned;
Need int_need, qunsigned_need;
int quiet;
static const char *source_name;
static const char *const machines[] = {
    [MACHINE_IDEAL] = "ideal", [MACHINE_IBM] = "ibm",
    [MACHINE_IONQ] = "ionq", [MACHINE_QUANTINUUM] = "quantinuum"
};

extern const char machine_text[];       /* run.h and run.c, see CMakeLists */

void error_at(Pos pos, const char *format, ...)
{
    va_list args;

    if (quiet)
        return;
    fprintf(stderr, "%s:%d:%d: error: ", source_name, pos.line, pos.column);
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
    fputc('\n', stderr);
    error_count++;
}

static void usage(FILE *file)
{
    fputs("usage: qpucc [-S] [-m machine] [-o output] program.qc\n"
          "  -o output      name of the result (default: a.out)\n"
          "  -S             write a list of machine instructions instead of a\n"
          "                 program (default: to the screen; qrun can run it)\n"
          "  -m ideal       the textbook: only set0, turn, flip and look (default)\n"
          "  -m ibm         an ice-cold chip: a qbit can only meet its neighbours (cz)\n"
          "  -m ionq        a row of floating atoms and lasers: any two can meet (zz)\n"
          "  -m quantinuum  atoms that travel to meet (zz), and turn in one pulse (u1q)\n"
          "  -h             show this help\n"
          "  -V             show the version\n"
          "The result runs once. With './a.out -n 1000' it runs 1000 times and\n"
          "counts the answers. './a.out -simd 8' gives 'simd' 8 lanes; without\n"
          "that there is one, './a.out -int 32' gives an int 32 bits, and\n"
          "'-qunsigned 4' a qunsigned 4 qbits. './a.out -h' shows what it needs.\n"
          "The C compiler is 'cc', or what the variable CC says.\n", file);
}

static int fail(const char *what)
{
    fprintf(stderr, "qpucc: %s: %s\n", what, strerror(errno));
    return 1;
}

/* Write line 'number' of the program, without the spaces in front. */
void put_source_line(int number, FILE *out)
{
    int line = 1, c, started = 0;

    rewind(yyin);
    while ((c = getc(yyin)) != EOF && line <= number) {
        if (line == number && c != '\n' && c != '\r'
            && (started || (c != ' ' && c != '\t'))) {
            putc(c, out);
            started = 1;
        }
        line += c == '\n';
    }
    putc('\n', out);
}

static int write_listing(Machine machine, const char *output)
{
    FILE *file = output ? fopen(output, "w") : stdout;
    int bad;

    if (!file)
        return fail(output);
    list_gates(machine, file);
    bad = ferror(file);
    return fclose(file) || bad ? fail(output ? output : "output") : 0;
}

/* The program in C: the simulated machine, and the listing as a string. */
static int write_c(Machine machine, FILE *out)
{
    FILE *listing = tmpfile();
    int c;

    if (!listing)
        return fail("temporary file");
    list_gates(machine, listing);
    rewind(listing);
    fputs(machine_text, out);
    fputs("\nstatic const char listing[] =\n    \"", out);
    while ((c = getc(listing)) != EOF) {
        if (c == '\n')
            fputs("\\n\"\n    \"", out);
        else if (c < 32 || c > 126 || strchr("\"\\?", c))
            fprintf(out, "\\%03o", c);
        else
            putc(c, out);
    }
    fputs("\";\n\n"
          "int main(int argc, char **argv)\n"
          "{\n"
          "    Switches switches;\n"
          "    if (!read_switches(&argc, argv, &switches))\n"
          "        return 1;\n"
          "    if (switches.version) {\n", out);
    fprintf(out, "        puts(\"made by qpucc %s, -m %s\");\n",
            QPUCC_VERSION, machines[machine]);
    fputs("        return 0;\n"
          "    }\n"
          "    return run_listing(listing, argv[0], &switches, argc - 1, argv + 1);\n"
          "}\n", out);
    fclose(listing);
    return 0;
}

/* Send the C through a pipe to the C compiler. */
static int compile(Machine machine, const char *output)
{
    const char *cc = getenv("CC");
    int ends[2], status, bad;
    pid_t child;
    FILE *file;

    if (!cc || !*cc)
        cc = "cc";
    fflush(NULL);
    if (pipe(ends))
        return fail("pipe");
    child = fork();
    if (child < 0)
        return fail("fork");
    if (child == 0) {
        dup2(ends[0], STDIN_FILENO);
        close(ends[0]);
        close(ends[1]);
        execlp(cc, cc, "-std=c11", "-O2", "-x", "c", "-", "-o", output, "-lm",
               (char *)NULL);
        fail(cc);
        _exit(127);
    }
    close(ends[0]);
    signal(SIGPIPE, SIG_IGN);   /* the exit status tells enough */
    file = fdopen(ends[1], "w");
    if (!file)
        return fail("pipe");
    bad = write_c(machine, file);
    bad = ferror(file) || bad;
    bad = fclose(file) || bad;
    while (waitpid(child, &status, 0) < 0)
        if (errno != EINTR)
            return fail(cc);
    if (bad || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        fprintf(stderr, "qpucc: the C compiler '%s' did not succeed\n", cc);
        return 1;
    }
    return 0;
}

static int same_file(const char *a, const char *b)
{
    struct stat x, y;
    return stat(a, &x) == 0 && stat(b, &y) == 0
        && x.st_dev == y.st_dev && x.st_ino == y.st_ino;
}

int main(int argc, char **argv)
{
    const char *output = NULL;
    int machine = MACHINE_IDEAL, only_list = 0, option, result;

    for (int i = 1; i < argc; i++)
        if (strcmp(argv[i], "-simd") == 0 || strcmp(argv[i], "-int") == 0
            || strcmp(argv[i], "-qunsigned") == 0) {
            fprintf(stderr, "qpucc: %s is for the finished program:"
                    " ./a.out %s 8\n", argv[i], argv[i]);
            return 1;
        }
    /* As with cc, switches may also come after the name of the program. */
    while (optind < argc) {
        option = getopt(argc, argv, "m:So:hV");
        if (option == -1 && optind < argc && !source_name) {
            source_name = argv[optind++];
            continue;
        }
        switch (option) {
        case 'm':
            for (machine = 3; machine >= 0; machine--)
                if (strcmp(optarg, machines[machine]) == 0)
                    break;
            break;
        case 'S': only_list = 1; break;
        case 'o': output = optarg; break;
        case 'h': usage(stdout); return 0;
        case 'V': puts("qpucc " QPUCC_VERSION); return 0;
        default:  machine = -1;
        }
        if (machine < 0)
            break;
    }
    if (machine < 0 || !source_name) {
        usage(stderr);
        return 1;
    }
    if (!output && !only_list)
        output = "a.out";
    if (output && same_file(source_name, output)) {
        fputs("qpucc: the output would overwrite the program itself\n", stderr);
        return 1;
    }

    yyin = fopen(source_name, "r");
    if (!yyin)
        return fail(source_name);
    result = yyparse();
    if (result == 0 && error_count == 0)
        check_program(program);
    if (result == 0 && error_count == 0)
        build_gates(program);

    if (result || error_count)
        result = 1;
    else
        result = only_list ? write_listing(machine, output)
                           : compile(machine, output);
    fclose(yyin);
    yylex_destroy();
    pool_free();
    return result;
}
