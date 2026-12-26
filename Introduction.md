# Introduction

This is a walk through the examples, for someone who can program in C and is
curious what is left of it when everything is made of bits, and what happens when the bits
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

One warning if you have written C for years: **there is no shortcut in `&&` and
`||`.** C skips the right side when the left side already decides. Here they are
operators like all the others, so both sides always run, the left one first. When
something may only happen if something else is true, say so with an `if`:

```c
if (b != 0) {
    if (a / b > 1) { putbit(1); }
}
```

In C you might write `b != 0 && a / b > 1`. Here that still divides, also when `b`
is 0. (The numbers in this example come later on.)

## What the machine sees

Ask for the instructions, for a machine that has NAND and nothing else:

```console
$ bpucc -S -m nand and.bit
; machine: nand

; line 1: bit not(bit b) {
not: [b]

; line 2: return b ~~ b;
    nand   [.1], [b], [b]
    ret    [.1]

; line 5: bit and(bit a, bit b) {
and: [a], [b]

; line 6: return not(a ~~ b);
    nand   [.2], [a], [b]
    call   [.1], not, [.2]
    ret    [.1]

; line 9: bit main(bit a, bit b) {
main: [a], [b]

; line 10: printf("%b and %b = %b\n", a, b, and(a, b));
    call   [.1], and, [a], [b]
    print  "%b and %b = %b\n", [a], [b], [.1]

; line 11: return true;
    ret    1
```

It is your program, with each line above what was made of it. A name between `[ ]` is a
place for one bit, and those with a dot are the ones the compiler needed for itself. Try
`-m nor`, and see the same program on a machine that has never heard of NAND.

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

## One answer from all lanes

Lanes never touch, so how do you find out whether two rows are the same? In every
lane you can compare two bits. Then you need one answer about all of them, and that
is what `all` is for. Its sister `any` tells whether it is so in at least one lane.
From `any.bit`:

```c
simd bit s = same(a, b);
```

```console
$ bpucc any.bit
$ echo 11001010 11001110 | ./a.out -simd 8
11111011
the same in all lanes: 0
the same in any lane:  1
```

In C, `if (n)` asks whether any bit of `n` is 1. That was `any` all along.

## Numbers

The bits of a `simd bit` never touch each other. In a number they have to: when you
add, a 1 may have to be carried to the next place. So there is a second kind of row,
the `int`. The five operators work on it bit by bit, and it also has the `<<`, `>>`,
`+`, `-`, `*`, `/` and `%` that you know from C.

How do you add if you have no `+`? Look at one column at a time. 1 and 0 make 1, and 1
and 1 make 0, with a 1 to carry. The first is xor, and the second is and. The carry
belongs one place to the left, and there it has to be added again. `plus.bit` does
that until nothing is left to carry:

```c
int plus(int a, int b) {
    while (any(b)) {
        printf("%b\n%b\n\n", a, b);
        int carry = (a && b) << 1;
        a = xor(a, b);
        b = carry;
    }
    return a;
}
```

```console
$ bpucc plus.bit
$ ./a.out -int 8 45 20
00101101
00010100

00111001
00001000

00110001
00010000

00100001
00100000

00000001
01000000

01000001
65, and with + it is 65
```

`-int 8` makes every `int` eight bits wide. You always have to say it, because the
program itself does not know. Follow the second
row of each pair: that is the 1 on its way to the left.

Now add 90 and 45, still in eight bits. The answer is negative. Look at the highest
bit, and then try `-int 16`.

## Many numbers

`simd int` is a number in every lane, and `-int` and `-simd` have nothing to do with
each other. This is the picture to keep in mind for CUDA: many threads, and each of
them has its own `int`. From `numbers.bit`:

```c
int three_times(int n) { return (n << 1) + n; }

bit is_odd(int n) { return any(n && 1); }
```

```console
$ bpucc numbers.bit
$ echo 3 8 -5 12 | ./a.out -int 16 -simd 4
9 24 -15 36
103 108 95 112
1010
0010
```

The first row is three times each number and the third says which are odd. The
functions were written for one number, and know nothing about lanes. The second row
is each number plus 100, by a `plus` like the one above. It has a loop, and a loop
can only go one way. So all lanes keep going until the last one has nothing to carry.

## A row in memory

An array is as in C, and so are `for` and `++`. `primes.bit` has a bit for every number
below 100, and crosses out all that can be divided:

```c
bit crossed[100] = { 1, 1 };

for (int n = 2; n < 100; n++) {
    if (!crossed[n]) {
        printf("%d ", n);
        for (int i = n + n; i < 100; i = i + n) { crossed[i] = 1; }
    }
}
```

```console
$ bpucc primes.bit
$ ./a.out -int 16
2 3 5 7 11 13 17 19 23 29 31 37 41 43 47 53 59 61 67 71 73 79 83 89 97 
```

Try it with `-int 8`. The biggest number is then 127, and 86 + 43 does not fit any more.
It becomes a negative number, and the program stops because there is no such place. An
index is always checked.

With `-int 6` it does not even start, because the 100 in the program does not fit:

```console
$ ./a.out -int 6

100 does not fit in an int of 6 bits, use -int 8 or more
```

`sort.bit` sorts eight numbers, with a function that gets the array itself:

```console
$ bpucc sort.bit
$ echo 3 1 4 1 5 -9 2 6 | ./a.out -int 16
-9 1 1 2 3 4 5 6 
```

A `for` is only a `while` in one line, and `-S` shows the same jumps for both. It has no
need of numbers: `for (bit b = getbit(); b; b = getbit())` works as well.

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

## Leaving no trace

An answer has to be kept somewhere. For `a && b` the compiler takes a fresh qbit, and
that qbit remembers something about `a` and `b`. In the quantum world that matters: to
remember is almost the same as to look.

So an `if` cleans up. After the block it takes the steps of its condition once more,
backwards, until its helpers are 0 again. In `clean.qc` two qbits are turned halfway,
an `if (a && b)` with nothing in it stands in between, and then they are turned the
other half:

```console
$ qpucc clean.qc
$ ./a.out -n 1000
11  1000 times
```

Now replace the `if` by `qbit c = a && b;`. This time you keep the answer, and the
certainty is gone.

## Watching

`watch (q) { ... }` keeps looking at `q` and stops when it sees a 0. `coin.qc` uses it
to toss a coin until it lands on 0, and shows a 1 for every round:

```
qpucc coin.qc
./a.out -n 1000
```

You will see that each extra round happens about half as often as the one before.

A bit that you got by looking is an ordinary bit, and the ordinary side of the bit
language is here too: `int`, its operators, `while`, `for` and `printf`. `dice.qc` makes
a number out of three coins, and throws again when it is too high for a die:

```console
$ qpucc dice.qc
$ ./a.out -int 8 -n 6000
1  1066 times
2  999 times
3  988 times
4  942 times
5  1008 times
6  997 times
```

## Many coins

Lanes work here too. In `lanes.qc` every lane has a coin of its own, and below it is
its opposite:

```console
$ qpucc lanes.qc
$ ./a.out -simd 16
0000001110011110
1111110001100001
```

And `all` works without looking. In `all.qc` a single qbit `t` is turned only where
all lanes are 1:

```console
$ qpucc all.qc
$ ./a.out -simd 2 -n 1000
00 0  251 times
01 0  243 times
10 0  262 times
11 1  244 times
```

## Grover's search

Now everything comes together. Somebody has a question that says yes for only one of
eight inputs, and you want to know which one. Trying them takes four or five questions
on average. `grover.qc` asks two. It is written to be read, so open it and start at the
top. The question is the first function:

```c
qbit secret(qbit a, qbit b, qbit c) {
    return a && !b && c;
}
```

All eight inputs are asked at once. The one that says yes gets a minus sign, which
nobody can see, and then `mirror` turns that difference into a bigger chance:

```c
void mark(qbit a, qbit b, qbit c) {
    if (secret(a, b, c)) { minus(); }
}
```

```console
$ qpucc grover.qc
$ ./a.out -n 1000
000  12 times
001  5 times
010  9 times
011  8 times
100  8 times
101  943 times
110  8 times
111  7 times
```

By the theory it is right 94.5% of the time. Change the question, and it finds another
one. Then add a third round, and see that more is not always better.

## Shor's rhythm

The most famous quantum program finds the factors of a number, and it does that by
finding a rhythm. Multiply by 7 again and again, and look at the rest after dividing
by 15: 1, 7, 4, 13, and then 1 again. The rhythm is 4 steps long, and `shor.qc` finds
it:

```console
$ qpucc shor.qc
$ ./a.out -n 1000
000  244 times
010  280 times
100  259 times
110  217 times
```

Those are 0, 2, 4 and 6, each a quarter of the time, as the theory says. At the end of
the file you can read how 2 and 6 lead to the 4, and the 4 to the factors 3 and 5. The
multiplication is also made for 15 only. But the heart of it is the real thing.

## All numbers at once

`shor.qc` writes out every qbit. You can also let the machine count. A `qunsigned` is a
number in superposition, and this one line makes it all numbers at once:

```c
qunsigned x = turn(0, 45.0d);
```

Then you can ask about it without looking. `guess.qc` is Grover's search again, and its
question is now one line too: `if (x == secret) { minus(); }`. The secret is 11 here, out
of 16 numbers, and it asks 3 times:

```console
$ qpucc guess.qc
$ ./a.out -int 8 -qunsigned 4 -n 1000 11 3 | grep '^11 '
11  963 times
```

You can also calculate with it, as long as there is a way back. `x = x + 3` is fine, because
minus 3 undoes it. `x = 3` is an error, because then nobody could tell what `x` was, and
qbits cannot forget.

## Shor's algorithm, as it is meant

With that, `factor.qc` is the whole of Shor's algorithm. This is its heart:

```c
qunsigned x = turn(0, 45.0d);       // every number of steps at once
qunsigned y = power(a, x, n);       // and next to each of them, where it ends
qft(x);
int peak = look(x);
```

`power` is an ordinary function for `int`, written as you would in C. Here it gets a
`qunsigned`, and does its work for every `x` at the same time. `qft` is short
for quantum Fourier transform, the step that finds the rhythm. `shor.qc` writes it out, in
`find_rhythm`. After the look, everything is ordinary arithmetic, with a
`gcd` that is 2300 years old:

```console
$ qpucc factor.qc
$ ./a.out -int 16 -qunsigned 4 15 7
15 = 3 * 5
$ ./a.out -int 18 -qunsigned 8 255 7
255 = 15 * 17
```

`-qunsigned 8` means 256 numbers at once, and with `y` next to them and a few helpers that
is close to the 20 qbits that this machine can hold together.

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
- Write a `minus` without `-`. You only have to change one thing in `plus`.
- Multiply two numbers without `*`, with only `<<`, `>>`, `+` and a loop.
- Turn `sort.bit` around, so that the biggest number comes first.
- Make a coin that lands on 1 three times out of four. Which angle do you need?
- Give `secret` in `grover.qc` two inputs that say yes. How many rounds are best now?
- Ask `guess.qc` more often: 4 times, 5, 6. Does it get better and better?
- Give `factor.qc` the numbers 15 and 14. What goes wrong, and why does 2 work?
- In `half.qc`, turn by 30 degrees three times. Then look in between.
- In `all.qc`, use `any`. Then try `if (!any(a))`.
- Write `xor` for qbits. The one in `bool.bit` is a good start.
- In `not.qc`, turn `a` by 45 degrees once more before you look. Without the `not` it
  would be a sure 1. What do you see now, and who is remembering what?

[Grammar.md](Grammar.md) has the exact rules of both languages.
