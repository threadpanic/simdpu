# bpucc

The compiler for the bit language. The README, the introduction and the grammar
in the folder above this one tell how to use it. This page is about the source.

## Build and test

    cmake -B build
    cmake --build build
    ctest --test-dir build

This also makes `bitrun`, which runs a list of instructions from `bpucc -S`.

`bpucc` writes the program as C and gives that to `cc`. To see the C, use
`bpucc -C examples/talk.bit`.

## Where things are

- `src/parser.y`: the grammar, in the order of the BNF
- `src/lexer.l`: names, literals, strings, comments
- `src/check.c`: the rules a grammar does not express
- `src/emit.c`: writes the C, and holds `getbit`, `getint` and the start of `main`
- `src/listing.c`: writes the list of instructions for `-S`
- `src/main.c`: the command `bpucc`
- `tests/bitrun.c`: the command `bitrun`
- `tests/`: small programs that must work (`good`) or be refused (`bad`)

A function can never call itself, also not through other functions. So the
memory a program needs is fixed before it runs.

## Choices that are easy to change

- `getbit()` skips spaces and newlines. When the input ends, or is not 0 or 1,
  the program stops with a message and exit status 2. (`emit.c`, `prologue`)
- `main` returning `true` becomes exit status 0, which a shell reads as "it
  worked"; `false` becomes 1. (`emit.c`, `emit_c_main`)
- Parameters of `main` come from the command line: `./program 1 0`, after
  `-simd 8` and `-int 16` if those are there.
- A program that uses `int` does not run without `-int`. The numbers in the program must
  fit in that width (`check.c`, `bits_needed`), and so must a number that is typed in
  (`emit.c`, `int_prologue`). What gets too big while calculating loses its highest bits.
- `/` rounds towards 0. Dividing by zero stops the program with exit status 2.
- An index outside its array stops the program with exit status 2. An array can have
  up to a million places. (`parser.y`, `array_size`)
- `>>` copies the sign, and shifting by the width or more leaves nothing else.
- A function may be used above its definition.
- Calls happen from left to right, and both sides of every operator always run.
- A `bit` or `int` function that can end without `return` is an error. (`check.c`)
- `printf` knows `%d` for a number, `%b` for bits, and `%%`.
- Comments are written as in C: `//` and `/* */`.
