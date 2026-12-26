/* qrun: runs a list of instructions, from qpucc -S or written by hand. */
#include "run.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void usage(FILE *file)
{
    fputs("usage: qrun [-n times] [-simd lanes] [-int bits] [-qunsigned"
          " qbits]\n"
          "            program.s [parameters]\n"
          "  -n times     run it that often (1 to 1000000) and count\n"
          "  -simd lanes  how many lanes it has (1 to 1024, or else 1)\n"
          "  -int bits    how many bits an int has (1 to 64)\n"
          "  -qunsigned qbits  how many qbits a qunsigned has (1 to 20)\n"
          "  -h           show this help\n"
          "  -V           show the version\n", file);
}

/* Read the whole file. Returns NULL when it is not a text. */
static char *read_text(FILE *file)
{
    size_t size = 0, room = 4096;
    char *text = malloc(room);

    while (text) {
        size += fread(text + size, 1, room - size - 1, file);
        if (size < room - 1)
            break;
        room *= 2;
        text = realloc(text, room);
    }
    if (!text) {
        fputs("out of memory\n", stderr);
        exit(1);
    }
    text[size] = '\0';
    if (strlen(text) == size)
        return text;
    free(text);
    return NULL;
}

int main(int argc, char **argv)
{
    Switches switches;
    int result;
    FILE *file;
    char *text;

    if (!read_switches(&argc, argv, &switches))
        return 1;
    if (switches.version) {
        puts("qrun " QPUCC_VERSION);
        return 0;
    }
    if (switches.help || argc < 2) {
        usage(switches.help ? stdout : stderr);
        return !switches.help;
    }
    file = strcmp(argv[1], "-") ? fopen(argv[1], "r") : stdin;
    if (!file) {
        perror(argv[1]);
        return 1;
    }
    text = read_text(file);
    fclose(file);
    if (!text) {
        fprintf(stderr, "%s: this is not a list of instructions from 'qpucc -S'."
                " If it is a program, just run it.\n", argv[1]);
        return 1;
    }
    result = run_listing(text, argv[1], &switches, argc - 2, argv + 2);
    free(text);
    return result;
}
