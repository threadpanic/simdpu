/* bpucc: reads a program, checks it, writes it as C and calls the C compiler,
   or writes it as a list of instructions. */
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
int uses_simd, uses_int;
Need int_need;
static Machine machine = MACHINE_BOOL;
static const char *source_name;

void error_at(Pos pos, const char *format, ...)
{
    va_list args;

    fprintf(stderr, "%s:%d:%d: error: ", source_name, pos.line, pos.column);
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
    fputc('\n', stderr);
    error_count++;
}

static void usage(FILE *file)
{
    fputs("usage: bpucc [-m nand|nor|bool|all] [-S | -C] [-o output]\n"
          "             program.bit\n"
          "  -m nand    write for a machine that only has nand\n"
          "  -m nor     write for a machine that only has nor\n"
          "  -m bool    write for a machine with not, and, or (default)\n"
          "  -m all     write for a machine with all five\n"
          "  -o output  name of the result (default: a.out)\n"
          "  -C         write C instead of a program (default: to the screen)\n"
          "  -S         write a list of simple machine instructions, to read\n"
          "  -h         show this help\n"
          "  -V         show the version\n"
          "The number of lanes of 'simd' is chosen when the program runs:\n"
          "./a.out -simd 8. Without that there is one lane. A program\n"
          "with 'int' has to be told how many bits that has: ./a.out -int 16.\n"
          "What a program needs, it tells you itself: ./a.out -h.\n"
          "The C compiler is 'cc', or what the variable CC says.\n", file);
}

static int fail(const char *what)
{
    fprintf(stderr, "bpucc: %s: %s\n", what, strerror(errno));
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

/* Returns 0 when everything was written. */
static int finish(FILE *file, const char *name)
{
    int bad = ferror(file);
    if (fclose(file) || bad)
        return fail(name);
    return 0;
}

typedef void Writer(Function *program, Machine machine, FILE *out);

static int write_text(Writer *writer, const char *output)
{
    FILE *file = output ? fopen(output, "w") : stdout;
    if (!file)
        return fail(output);
    writer(program, machine, file);
    return finish(file, output ? output : "output");
}

/* Send the C through a pipe to the C compiler. */
static int compile(const char *output)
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
        execlp(cc, cc, "-std=c11", "-O2", "-x", "c", "-", "-o", output,
               (char *)NULL);
        fail(cc);
        _exit(127);
    }
    close(ends[0]);
    signal(SIGPIPE, SIG_IGN);   /* the exit status tells enough */
    file = fdopen(ends[1], "w");
    if (!file)
        return fail("pipe");
    emit_program(program, machine, file);
    bad = ferror(file);
    bad = fclose(file) || bad;
    while (waitpid(child, &status, 0) < 0)
        if (errno != EINTR)
            return fail(cc);
    if (bad || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        fprintf(stderr, "bpucc: the C compiler '%s' did not succeed\n", cc);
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
    Writer *writer = NULL;      /* NULL: make a program */
    int option, result;

    for (int i = 1; i < argc; i++)
        if (strcmp(argv[i], "-simd") == 0) {
            fputs("bpucc: the number of lanes is for the finished program:"
                  " ./a.out -simd 8\n", stderr);
            return 1;
        } else if (strcmp(argv[i], "-int") == 0) {
            fputs("bpucc: the width of int is for the finished program:"
                  " ./a.out -int 16\n", stderr);
            return 1;
        }
    /* As with cc, switches may also come after the name of the program. */
    while (optind < argc) {
        option = getopt(argc, argv, "m:CSo:hV");
        if (option == -1 && optind < argc && !source_name) {
            source_name = argv[optind++];
            continue;
        }
        switch (option) {
        case 'm':
            if (strcmp(optarg, "nand") == 0) {
                machine = MACHINE_NAND;
            } else if (strcmp(optarg, "nor") == 0) {
                machine = MACHINE_NOR;
            } else if (strcmp(optarg, "bool") == 0) {
                machine = MACHINE_BOOL;
            } else if (strcmp(optarg, "all") == 0) {
                machine = MACHINE_ALL;
            } else {
                usage(stderr);
                return 1;
            }
            break;
        case 'C': writer = emit_program; break;
        case 'S': writer = list_program; break;
        case 'o': output = optarg; break;
        case 'h': usage(stdout); return 0;
        case 'V': puts("bpucc " BPUCC_VERSION); return 0;
        default:  usage(stderr); return 1;
        }
    }
    if (!source_name) {
        usage(stderr);
        return 1;
    }
    if (!output && !writer)
        output = "a.out";
    if (output && same_file(source_name, output)) {
        fputs("bpucc: the output would overwrite the program itself\n", stderr);
        return 1;
    }

    yyin = fopen(source_name, "r");
    if (!yyin)
        return fail(source_name);
    result = yyparse();
    if (result == 0 && error_count == 0)
        check_program(program);
    if (result || error_count)
        result = 1;
    else
        result = writer ? write_text(writer, output) : compile(output);
    fclose(yyin);
    yylex_destroy();
    pool_free();
    return result;
}
