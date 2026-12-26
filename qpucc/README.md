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
    qset [q], [x]            a fresh qbit that starts as what the bit x is
    turn [q], 45.0d          rotate it
    flip [c], [a], [b]       flip c if a and b are both 1
    look [x], [q]            the bit x gets the answer
    putbit [x]               show it
    jump .L1                 go on at the line .L1:
    jump0 [x], .L1           the same, but only if x is 0

`flip` takes any number of inputs, also none, and `turn [q], 45.0d, [a]` only
turns `q` where `a` is 1. That is all an `if` with a qbit needs. In a loop,
`set0` and `qset` throw away what the qbit was before. All five operators are made of `set0`
and `flip`; `src/gates.c` shows how. There can be many qbits, but at most 20 may
depend on each other.

The line `.simd` says that a program has lanes, and a `v` in front of an
instruction (`vset0`, `vturn`, `vflip`) means: in every lane. How many there are
is not in the list: `build/qrun -simd 8 program.s`. Without the `v`, an instruction
can ask all lanes together:

    flip [c], all [a]        flip c if a is 1 in all lanes
    any [x], [b]             the bit x is 1 if the bit b is 1 in any lane
    all [x], [b]             the same, but in all lanes

The rest is ordinary work, with the same instructions as `bpucc -S` writes: `set`,
`nand`, `nor`, `not`, `and`, `or` for bits, and with an `i` in front (`iset`, `iand`,
`iadd`, `iless`) for ints. `print "text", [a]` is a `printf`, and `arg [x]` takes the next
value from the command line. The line `.int` says that a program has ints, and their
width is not in the list either: `build/qrun -int 16 program.s`. `.int 8, 100` also says
that it needs at least 8 bits, because there is a 100 in the program. `.qunsigned` can say
the same.

The line `.qunsigned` says that it has numbers in superposition:
`build/qrun -int 16 -qunsigned 4 program.s`. `iset0`, `iturn`, `iflip` and `ilook` work on
all digits of one, and `all [x]` asks them all. The others let the digits meet, and work in
place:

    qiset [x], [n]           a fresh one that starts as the int n
    qiadd [x], [n]           x + n, and n can be a qunsigned too
    qisub [x], [n]           x - n
    qimul [x], [a], [n]      x * a % n, and qiunmul is its way back
    qft [x]                  the quantum Fourier transform
    width [n], [x]           how many digits

Behind `qiadd`, `qisub`, `qimul`, `qiunmul` and `qft` can come qbits that decide, as with
`flip`. Grammar.md, in the folder above this one, has the steps of each.

A piece that starts with `; line 5, clean up:` makes the helpers of an `if` 0 again;
`clean_up` in `src/gates.c` tells when that is possible.

## Where things are

- `src/parser.y`: the grammar
- `src/lexer.l`: names, numbers, angles, strings, comments
- `src/check.c`: the rules a grammar does not express, and the copies of functions that get
  a qbit where they expect a bit
- `src/gates.c`: turns the program into one list of instructions
- `src/listing.c`: writes that list for each machine
- `src/run.c`: the simulated machine, also put into every program
- `src/main.c`, `src/qrun.c`: the two commands
