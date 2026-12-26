# simdpu

Two tiny C-like shader languages, one for bits and one for qubits, with the same
five operators. Each has its own small compiler:

- **`bpucc`** compiles a C in which everything is a bit.
- **`qpucc`** compiles its sister, in which the bits are quantum bits.

Think of two coprocessors next to your normal processor: a BPU that only knows
bits and a QPU that only knows qubits. Neither is a real chip. `bpucc` makes a
program for your own processor, and `qpucc` makes one with a simulated quantum
machine inside.

```c
void main() {
    putbit(look(turn(0, 45.0d)));
}
```

That is a complete quantum program: a fair coin.

```console
$ qpucc hello.qc
$ ./a.out -n 1000
0  512 times
1  488 times
```

This page is about the commands. [Introduction.md](Introduction.md) walks through
the examples, and [Grammar.md](Grammar.md) describes both languages.

## Build

You need a C compiler, CMake 3.16, Make, Flex 2.6 and Bison 3.6, or newer.

```
cmake -S bpucc -B bpucc/build
cmake --build bpucc/build
ctest --test-dir bpucc/build

cmake -S qpucc -B qpucc/build
cmake --build qpucc/build
ctest --test-dir qpucc/build
```

Then put the four commands in your path, from the folder of this file:

```
export PATH="$PWD/bpucc/build:$PWD/qpucc/build:$PATH"
```

Or install them with `cmake --install bpucc/build --prefix ~/.local`, and the
same for `qpucc`. The compilers call `cc` when they run, or what the variable `CC`
says, so a C compiler must stay installed.

## Compile, run, change, repeat

If you know `nvcc`, you know the routine:

```console
$ cd qpucc/examples
$ qpucc half.qc -o half
$ ./half
1
$ ./half -n 1000
1  1000 times
```

Now open `half.qc`, remove the `//` in front of `look(q);`, and do it again:

```
qpucc half.qc -o half
./half -n 1000
```

Looking halfway turned a certainty into a coin.

| | `bpucc` | `qpucc` |
|---|---|---|
| source file | `.bit` | `.qc` |
| result | a program, `a.out` or the name after `-o` | the same |
| see the instructions | `-S` | `-S` |
| see the C it makes | `-C` | |
| choose the machine | `-m nand`, `nor`, `bool`, `all` | `-m ideal`, `ibm`, `ionq`, `quantinuum` |
| run a list of instructions | `bitrun` | `qrun` |
| help, version | `-h`, `-V` | `-h`, `-V` |

## Switches of the finished program

| | made by `bpucc` | made by `qpucc` |
|---|---|---|
| choose the number of lanes | `./a.out -simd 8` | `./a.out -simd 8` |
| run it often and count | | `./a.out -n 1000` |
| parameters of `main` | `./a.out 1 0` | |

`-simd` comes before the parameters. A program made by `bpucc` reads its input from the keyboard or a pipe. Its exit
status is 0 when `main` returns `true`, 1 when it returns `false`, and 2 when
something is wrong with the input.

## Lanes

A variable with `simd` in front has not one bit but a row of them, one in every
lane. As with the number of threads of a CUDA kernel, the program does not say
how many. You choose that at launch, from 1 to 512, without compiling again:

```console
$ qpucc lanes.qc
$ ./a.out -simd 16
0000001110011110
1111110001100001
$ ./a.out -simd 4
0110
1001
```

Without `-simd` there is one lane.

In `bpucc` the lanes sit in 64-bit words, so one instruction of your processor
works on 64 lanes. In `qpucc` they are only a convenient way to write it down: the
simulator does the lanes one after the other.

## Looking at the instructions

`-S` shows the program as instructions for an imagined machine, much as you would
look at PTX. For the quantum language each piece has its source line above it:

```console
$ qpucc -S hello.qc
; machine: ideal

; line 3: putbit(look(turn(0, 45.0d)));
    set0   [.1]
    turn   [.1], 45.0d
    look   [.2], [.1]
    putbit [.2]
```

Save the list and you can change it by hand and run it:

```console
$ qpucc -S lanes.qc -o lanes.s
$ qrun -simd 4 -n 10000 lanes.s | wc -l
16
```

`bitrun` does the same for the bit language. There `-simd` and the parameters come
after the name of the list: `bitrun and.s 1 0`.

## Choosing the machine

`bpucc -m nand` writes for a machine that has NAND and nothing else. `nor` has only
NOR, `bool` has not, and, or, and `all` has all five. Every program runs on all
four; what a machine lacks is built from what it has. With `-S` you see how.

`qpucc -m ibm`, `ionq` and `quantinuum` use the kinds of instructions that those
companies' machines have. In these lists angles are counted as in physics books,
which is twice ours.

## What to know before you trust it

- **The quantum machine is simulated** on your normal processor. Nothing here is
  faster than a normal program, and nothing here talks to real quantum hardware.
- **The lists for `ibm`, `ionq` and `quantinuum` are for reading** and for `qrun`.
  Those companies' own tools do not accept them. They are longer than needed, and
  they leave out which qubits can reach each other and the noise.
- **At most 20 qubits can depend on each other.** There can be more in total.
- **Rotations are real.** `turn` is the Ry gate of the books, with half the angle.
  There is no phase gate in the language. A `flip` with two inputs is a Toffoli
  gate.
- **Qubits left behind stay entangled.** Every operator puts its answer in a fresh
  qubit, and nothing is undone afterwards. That limits interference; see
  [Grammar.md](Grammar.md).
- **It is young.** This is version 0.1.0. The tests cover both compilers on all
  machines, on Linux, but the languages can still change.

For real work with quantum computers there are CUDA-Q, OpenQASM and Qiskit. This
is a small language to think with.

## Who made this

The languages were designed by threadpanic, in conversation with Claude, the AI
model by Anthropic. Claude wrote the compilers and these documents.

The licence is BSD 2-Clause, see [LICENSE](LICENSE).
