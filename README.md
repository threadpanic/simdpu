# simdpu

Two tiny C-like shader languages, one for bits and one for qubits, with the same
five operators. Each has its own small compiler:

- **`bpucc`** compiles a C in which everything is made of bits.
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

**If you know C, one thing is different on purpose:** `&&` and `||` have no shortcut.
Both sides always run. When the right side may only happen if the left side is true,
write an `if`.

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
| choose the width of `int` | `./a.out -int 16` | `./a.out -int 16` |
| choose the width of `qunsigned` | | `./a.out -int 16 -qunsigned 4` |
| parameters of `main` | `./a.out 1 0` | `./a.out 1 0` |
| what does it need, and who made it? | `./a.out -h`, `-V` | `./a.out -h`, `-V` |

The switches come before the parameters. `-h` and `-V` may stand anywhere, and the program
answers them without running:

```console
$ qpucc factor.qc
$ ./a.out -h
usage: ./a.out [-n times] -int 32 -qunsigned 4 n a
  -n times      run it that often, 1 to 1000000, and count the answers
  -int 32       how many bits an int has, 6 to 64
  -qunsigned 4  how many qbits a qunsigned has, 1 to 20 and fewer
                than an int has bits
  n             a number
  a             a number
  -h            show this help
  -V            show which compiler made this
$ ./a.out -V
made by qpucc 0.2.9, -m ideal
```

A program made by `bpucc` reads its input from
the keyboard or a pipe. Its exit status is 0 when `main` returns `true`, 1 when it
returns `false`, and 2 when something is wrong with the input or a switch, when it
divides by zero, or when an index is outside its array. For a program made by `qpucc`
it is 0, 1 when it was started in a wrong way, and 2 when it had to stop.

## Lanes

A variable with `simd` in front has not one bit but a row of them, one in every
lane. As with the number of threads of a CUDA kernel, the program does not say
how many. You choose that at launch, from 1 to 1024, without compiling again:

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

`any(a)` and `all(a)` make one answer of all lanes, like the ones in GLSL and the
votes in CUDA.

Both languages also have numbers. The width of an `int` is a separate choice at launch,
from 1 to 64 bits, and a program that uses `int` cannot run without it. In the bit
language there can be one in every lane, a `simd int`:

```console
$ bpucc ../../bpucc/examples/numbers.bit
$ echo 3 8 -5 12 | ./a.out -int 16 -simd 4
9 24 -15 36
103 108 95 112
1010
0010
```

The quantum language also has a number in superposition, the `qunsigned`, with a width of
its own. It is what Shor's algorithm needs:

```console
$ qpucc factor.qc
$ ./a.out -int 16 -qunsigned 4 15 7
15 = 3 * 5
```

In `bpucc` the lanes of a `simd bit` sit in 64-bit words, so one instruction of your processor
works on 64 lanes. In `qpucc` they are only a convenient way to write it down: the
simulator does the lanes one after the other.

## Looking at the instructions

`-S` shows the program as instructions for an imagined machine, much as you would
look at PTX. Each piece has its source line above it:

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

`bitrun` does the same for the bit language. There the switches and the parameters come
after the name of the list: `bitrun and.s 1 0`. For `qrun` the switches come before the
name, and the parameters after it.

## Choosing the machine

`bpucc -m nand` writes for a machine that has NAND and nothing else. `nor` has only
NOR, `bool` has not, and, or, and `all` has all five. Every program runs on all
four; what a machine lacks is built from what it has. With `-S` you see how. All
four can also shift, compare and do arithmetic on an `int`. Think of those instructions
as microcode: [Grammar.md](Grammar.md#what-the-int-instructions-are-made-of) shows
what each one does with plain bits. `microcode.bit` does it that way, and puts the
answer of the real instruction next to it:

```console
$ bpucc ../../bpucc/examples/microcode.bit
$ ./a.out -int 8 90 3
iadd    01011101  01011101
isub    01010111  01010111
ishl    11010000  11010000
ishr    00001011  00001011
imul    00001110  00001110
idiv    00011110  00011110
irest   00000000  00000000
iequal  0  0
iless   0  0
iany    1  1
iall    0  0
```

`qpucc -m ibm`, `ionq` and `quantinuum` use the kinds of instructions that those
companies' machines have. In these lists angles are counted as in physics books,
which is twice ours. Arithmetic on a `qunsigned` is microcode too, on every machine, and
[Grammar.md](Grammar.md#what-the-qunsigned-instructions-are-made-of) has the steps.

## What to know before you trust it

- **The quantum machine is simulated** on your normal processor. Nothing here is
  faster than a normal program, and nothing here talks to real quantum hardware.
- **The lists for `ibm`, `ionq` and `quantinuum` are for reading** and for `qrun`.
  Those companies' own tools do not accept them. They are longer than needed, and
  they leave out which qubits can reach each other and the noise. A question to all
  lanes, `all(a)`, is written as one step there, and a real machine needs many. The same
  goes for arithmetic on a `qunsigned`: those lists are short because the work is inside.
- **At most 20 qubits can depend on each other.** There can be more in total. With more
  the program stops and says so. For Shor's algorithm that means numbers of about 8 bits.
- **Rotations are real.** `turn` is the Ry gate of the books, with half the angle.
  There is no phase gate in the language, but `qft` has them inside. A `flip` with two
  inputs is a Toffoli gate.
- **An `if` cleans up after itself, a variable does not.** Every operator puts its
  answer in a fresh qubit. When it stands in an `if`, those helpers are undone after
  the block. When you keep the answer in a variable, it stays entangled with what it
  came from. See [Grammar.md](Grammar.md).
- **It is young.** This is version 0.2.9. The tests cover both compilers on all
  machines, on Linux, but the languages can still change.

For real work with quantum computers there are CUDA-Q, OpenQASM and Qiskit. This
is a small language to think with.

## Who made this

The languages were designed by threadpanic, in conversation with Claude, the AI
model by Anthropic. Claude wrote the compilers and these documents.

The licence is BSD 2-Clause, see [LICENSE](LICENSE).
