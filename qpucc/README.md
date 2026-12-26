# qpucc

The compiler for the quantum language, and the simulated machine that runs it. The
README, the introduction and the grammar in the folder above this one tell how to
use it. This page is about the source.

## Build and test

    cmake -B build
    cmake --build build
    ctest --test-dir build

This also makes `qrun`, which runs a list of instructions, from `qpucc -S` or
written by hand. A program made by `qpucc` is the same simulator with its list
inside.

## The machine

    set0 [q]                 a fresh qbit that is 0
    turn [q], 45.0d          rotate it
    flip [c], [a], [b]       flip c if a and b are both 1
    look [x], [q]            the bit x gets the answer
    putbit [x]               show it
    jump .L1                 go on at the line .L1:
    jump0 [x], .L1           the same, but only if x is 0

`flip` takes any number of inputs, also none, and `turn [q], 45.0d, [a]` only
turns `q` where `a` is 1. That is all an `if` with a qbit needs. In a loop,
`set0` throws away what the qbit was before. All five operators are made of `set0`
and `flip`; `src/gates.c` shows how. There can be many qbits, but at most 20 may
depend on each other.

The line `.simd` says that a program has lanes, and a `v` in front of an
instruction (`vset0`, `vturn`, `vflip`) means: in every lane. How many there are
is not in the list: `build/qrun -simd 8 program.s`.

## Where things are

- `src/parser.y`: the grammar
- `src/lexer.l`: names, 0 and 1, angles, comments
- `src/check.c`: the rules a grammar does not express
- `src/gates.c`: turns the program into one list of instructions
- `src/listing.c`: writes that list for each machine
- `src/run.c`: the simulated machine, also put into every program
- `src/main.c`, `src/qrun.c`: the two commands
