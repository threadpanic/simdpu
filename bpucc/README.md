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
- `src/emit.c`: writes the C, and holds `getbit`, `putbit` and the start of `main`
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
  `-simd 8` if that is there.
- A function may be used above its definition.
- Calls happen from left to right, and both sides of every operator always run.
- A `bit` function that can end without `return` is an error. (`check.c`)
- `printf` knows `%b` and `%d` for a bit, and `%%`.
- Comments are written as in C: `//` and `/* */`.
