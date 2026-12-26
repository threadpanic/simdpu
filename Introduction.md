# Introduction

This is a walk through the examples, for someone who can program in C and is
curious what is left of it when everything is a bit, and what happens when the bits
become quantum bits. You do not need to know any physics.

Build the two compilers first, as in [README.md](README.md). Then try things as you
go. Changing an example and running it again is the whole idea.

# Part one: the BPU

```
cd bpucc/examples
```

## One operator

The only new thing to learn is `~~`, NAND. Its answer is 0 when both sides are 1,
and otherwise it is 1. Give it the same bit twice and you have `not`:

```c
bit not(bit b) {
    return b ~~ b;
}
```

```console
$ bpucc not.bit
$ ./a.out 1
not 1 = 0
```

The bit after `./a.out` goes to `main(bit b)`.

From `not` you get `and`, and from those you get `or`. Here is `and.bit`:

```c
bit and(bit a, bit b) {
    return not(a ~~ b);
}
```

```console
$ bpucc and.bit
$ ./a.out 1 1
1 and 1 = 1
```

`bool.bit` goes on until all of them are there. It does everything twice, because
there is a second operator that can do the same job: `!!`, NOR. The two families are
mirror images.

```console
$ bpucc bool.bit
$ ./a.out
Each answer twice: first from NAND, then from NOR.

not 0 = 11, not 1 = 00

a b | and  or xor same
0 0 |  00  00  00  11
0 1 |  00  11  11  00
1 0 |  00  11  11  00
1 1 |  11  11  00  11
```

You also have the `!`, `&&` and `||` of C, so you never have to do this again. But
now you know that you could.

## What the machine sees

Ask for the instructions, for a machine that has NAND and nothing else:

```console
$ bpucc -S -m nand and.bit
; machine: nand

not: [b]
    nand   [.1], [b], [b]
    ret    [.1]

and: [a], [b]
    nand   [.2], [a], [b]
    call   [.1], not, [.2]
    ret    [.1]

main: [a], [b]
    call   [.1], and, [a], [b]
    print  "%b and %b = %b\n", [a], [b], [.1]
    ret    1
```

It is your program, line for line. A name between `[ ]` is a place for one bit, and
those with a dot are the ones the compiler needed for itself. Try `-m nor`, and see
the same program on a machine that has never heard of NAND.

## A conversation

`talk.bit` asks, waits and answers. `getbit()` reads a bit, and `while` is the one
you know.

```
bpucc talk.bit
./a.out
```

`add.bit` adds two numbers of any length, with a single bit of memory for the carry.
You give the lowest digits first, with a 1 in front of each pair, and a 0 to stop.
So this is 3 + 5, digit by digit:

```console
$ bpucc add.bit
$ echo 1 11 1 10 1 01 0 | ./a.out
0001
```

Read it from right to left, since the lowest digit comes first: 1000, which is 8.

## A small universe

Take a row of cells that are on or off. Each cell looks at itself and its two
neighbours, and decides whether it will be on in the next row. That is all that
`rule110.bit` does:

```c
bit rule(bit left, bit me, bit right) {
    return and(or(me, right), and(left, me) ~~ right);
}
```

```console
$ bpucc rule110.bit
$ ./a.out
...............#
..............##
.............###
............##.#
...........#####
..........##...#
.........###..##
........##.#.###
.......#######.#
......##.....###
.....###....##.#
....##.#...#####
...#####..##...#
..##...#.###..##
.###..####.#.###
##.#.##..#####.#
```

This rule is famous. Stephen Wolfram suspected, and Matthew Cook proved, that with a
long enough row it can compute anything a computer can.

Three neighbours can be on or off in eight ways, and a rule gives one bit for each.
So a rule is eight bits, a number from 0 to 255. `wolfram.bit` runs them all. Give it
the number in binary, and here is rule 30:

```console
$ bpucc wolfram.bit
$ ./a.out 0 0 0 1 1 1 1 0
...............#
..............##
.............##.
............##.#
...........##..#
..........##.###
.........##..#..
........##.####.
.......##..#...#
......##.####.##
.....##..#....#.
....##.####..###
...##..#...###..
..##.####.##..#.
.##..#....#.####
##.####..##.#...
```

Try 0 1 0 1 1 0 1 0, too. That one is worth seeing for yourself.

## Many lanes

Now the simd part. In `lanes.bit` is the same `rule` as before, not one letter
different. But its three inputs are declared with one extra word:

```c
simd bit left = getbit();
```

That is a row of bits, one in every lane. How many is up to you, when you run it.
With eight lanes, `rule` can answer all eight neighbourhoods at once:

```console
$ bpucc lanes.bit
$ echo 11110000 11001100 10101010 | ./a.out -simd 8
01101110
```

Read the three inputs from top to bottom, one lane at a time: 111, 110, 101 and so
on down to 000. The answer is the eight bits of the rule. And `01101110` is 110. The
rule tells you its own number.

# Part two: the QPU

```
cd ../../qpucc/examples
```

## A coin

A bit is 0 or 1. Picture a qbit as an arrow instead: 0 lies flat, at 0 degrees, and
1 stands up, at 90. Now it can also point in between. `turn` rotates the arrow, and
`look` forces it to choose. `hello.qc` turns it halfway:

```c
putbit(look(turn(0, 45.0d)));
```

```console
$ qpucc hello.qc
$ ./a.out -n 1000
0  512 times
1  488 times
```

With `-n 1000` the program runs a thousand times and counts the answers. Yours will
differ a little. It is a coin.

## Not just a coin

So is a quantum program only a program with dice in it? `half.qc` shows that it is
not. It turns by 45 degrees twice:

```c
qbit q = 0;
turn(q, 45.0d);
// look(q);
turn(q, 45.0d);
putbit(look(q));
```

```console
$ qpucc half.qc
$ ./a.out -n 1000
1  1000 times
```

If the first turn had tossed a coin, the second could never have made it certain
again. It did not toss anything. It turned an arrow, and twice 45 is 90.

Now remove the `//` in the middle, compile it again and run it. You do nothing with
the answer of that `look`, and still the certainty is gone: you have a coin again.
**Looking changes things.** That is the one strange fact that the rest is built on.

## An `if` where nobody looks

What should `if (a)` do when `a` is somewhere in between? Look at it first? Then the
arrow would be gone. So this language has two kinds of choice:

- `look (a) { ... }` looks, and then does it or not.
- `if (a) { ... }` does not look. It happens where `a` is 1, and not where `a` is 0,
  both at the same time.

In `if.qc`, `c` starts at 0 and is turned to 1 if `a` is 1:

```c
qbit a = turn(0, 45.0d);
qbit c = 0;
if (a) { turn(c, 90.0d); }
```

```console
$ qpucc if.qc
$ ./a.out -n 1000
00  515 times
11  485 times
```

Each of the two is a coin, but they always fall the same way. The books call that
entanglement.

`look.qc` shows the difference in the sharpest way. Its `if` has nothing at all
between the braces, and the program always ends with 1. Replace the word `if` by
`look`, still with nothing between the braces, and it becomes a coin.

## The old operators still work

`~~`, `!!`, `!`, `&&` and `||` work on qbits as well. `not.qc` has the same `not` as
in part one:

```c
qbit not(qbit a) {
    return a ~~ a;
}
```

```console
$ qpucc not.qc
$ ./a.out -n 1000
01  487 times
10  513 times
```

`a` is half 0 and half 1, and its opposite is always its opposite.

`foo.qc` mixes them with `turn`. And `wolfram.qc` tries something bigger. In the year
2000 Wolfram found one short law from which all of the logic of 0 and 1 follows:

```
((a ~~ b) ~~ c) ~~ (a ~~ ((a ~~ c) ~~ a))  is  c
```

Does it also hold when `a`, `b` and `c` are all somewhere in between? The program
shows both sides next to each other:

```console
$ qpucc wolfram.qc
$ ./a.out -n 1000
00  301 times
11  699 times
```

They are always the same. For 0 and 1 you can work out on paper why.

## Watching

`watch (q) { ... }` keeps looking at `q` and stops when it sees a 0. `coin.qc` uses it
to toss a coin until it lands on 0, and shows a 1 for every round:

```
qpucc coin.qc
./a.out -n 1000
```

You will see that each extra round happens about half as often as the one before.

## Many coins

Lanes work here too. In `lanes.qc` every lane has a coin of its own, and below it is
its opposite:

```console
$ qpucc lanes.qc
$ ./a.out -simd 16
0000001110011110
1111110001100001
```

## What the machine sees, again

```console
$ qpucc -S if.qc
; machine: ideal

; line 4: qbit a = turn(0, 45.0d);
    set0   [a]
    turn   [a], 45.0d

; line 5: qbit c = 0;
    set0   [c]

; line 6: if (a) { turn(c, 90.0d); }
    turn   [c], 90.0d, [a]

; line 7: putbit(look(a));
    look   [.1], [a]
    putbit [.1]

; line 8: putbit(look(c));
    look   [.2], [c]
    putbit [.2]
```

There is no jump in it. The `if` became one `turn` with an extra input: turn `c`, but
only where `a` is 1. A `look (a)` would give a jump, because then the program knows
which way to go.

There are only four instructions that matter: `set0`, `turn`, `look`, and `flip`,
which all five operators are made of. Try `qpucc -S not.qc` to see it. Real machines
have other instructions. `qpucc -S -m ibm hello.qc` shows how even a coin takes more
steps there.

# Things to try

- Change `rule` in `rule110.bit`. There are 255 other universes.
- Make a coin that lands on 1 three times out of four. Which angle do you need?
- In `half.qc`, turn by 30 degrees three times. Then look in between.
- Write `xor` for qbits. The one in `bool.bit` is a good start.
- In `not.qc`, turn `a` by 45 degrees once more before you look. Without the `not` it
  would be a sure 1. What do you see now, and who is remembering what?

[Grammar.md](Grammar.md) has the exact rules of both languages.
