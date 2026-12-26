# The grammar of both languages

There are two languages here, and they are mostly one. The first part of this page
is what they share. After that comes what only the bit language has (`.bit`,
compiled by `bpucc`) and what only the quantum language has (`.qc`, compiled by
`qpucc`).

You are expected to know C. Where nothing is said, it is as in C.

The difference that is easiest to miss: **`&&` and `||` have no shortcut.** Both sides
always run, the left one first. Use an `if` when the right side may only run after
the left side was true.

## The shared language

Both languages have `bit` and `int`, for what is known. The quantum language adds
`qbit` and `qunsigned`, for what nobody has looked at yet. Write `T` for the type that each of them
is about: `bit` in the bit language, `qbit` in the quantum language.

| | |
|---|---|
| function | `T name(T a, T b) { ... }` |
| variable | `T c = <expr>;` |
| numbers | `int n = 42;` |
| lanes | `simd T c = <expr>;` |
| change a `bit` or an `int` | `n = n + 1;` `n++;` |
| answer | `return <expr>;` |
| call | `name(a, b)` |
| values | `0` `1` `false` `true` |
| operators | `~~` `!!` `!` `&&` `\|\|` |
| operators for `int` | `+` `-` `*` `/` `%` `<<` `>>` `==` `!=` `<` `>` `<=` `>=` |
| ask all lanes, or all bits of an `int` | `any(c)` `all(c)` |
| choice | `if (a) { ... } else { ... }` |
| loops | `while (a) { ... }` `do { ... } while (a);` `for (int i = 0; i < 8; i++) { ... }` |
| output | `putbit(b);` `putint(n);` `printf("%d %b\n", n, b);` |
| comments | `//` and `/* */` |

So this function is a correct piece of both languages once you replace the `T`:

```
T not(T a) {
    return a ~~ a;
}
```

### Two new operators

C has no operator for NAND or NOR on truth values, and `~~` and `!!` were free.

| `a` | `b` | `a ~~ b` (nand) | `a !! b` (nor) | `a && b` | `a \|\| b` |
|---|---|---|---|---|---|
| 0 | 0 | 1 | 1 | 0 | 0 |
| 0 | 1 | 1 | 0 | 0 | 1 |
| 1 | 0 | 1 | 0 | 0 | 1 |
| 1 | 1 | 0 | 0 | 1 | 1 |

Either of the two is enough to build all the others.

### The shared rules, as BNF

```
<program>    ::= <function> | <function> <program>
<function>   ::= <type> <name> "(" <params> ")" <block>
<type>       ::= "void" | <value-type>
<value-type> ::= "bit" | "simd" "bit" | "int"

<params>     ::= "" | "void" | <param-list>
<param-list> ::= <param> | <param> "," <param-list>
<param>      ::= <value-type> <name>

<block>      ::= "{" <statements> "}"
<statements> ::= "" | <statement> <statements>

<statement>  ::= <declaration> ";"
  | <change> ";"
  | <call> ";"
  | "return" ";"
  | "return" <expr> ";"
  | "if" "(" <expr> ")" <block>
  | "if" "(" <expr> ")" <block> "else" <block>
  | "while" "(" <expr> ")" <block>
  | "do" <block> "while" "(" <expr> ")" ";"
  | "for" "(" <start> ";" <expr> ";" <change> ")" <block>
  | "printf" "(" <string> ")" ";"
  | "printf" "(" <string> "," <arg-list> ")" ";"

<declaration> ::= <value-type> <name> "=" <expr>
<start>      ::= <declaration> | <change>
<change>     ::= <place> "=" <expr> | <step>
<step>       ::= "++" <place> | "--" <place> | <place> "++" | <place> "--"
<place>      ::= <name>

<expr>       ::= <or> | <simple> "~~" <simple> | <simple> "!!" <simple>
<or>         ::= <and> | <or> "||" <and>
<and>        ::= <equal> | <and> "&&" <equal>
<equal>      ::= <less> | <equal> "==" <less> | <equal> "!=" <less>
<less>       ::= <shift> | <less> "<" <shift> | <less> ">" <shift>
  | <less> "<=" <shift> | <less> ">=" <shift>
<shift>      ::= <sum> | <shift> "<<" <sum> | <shift> ">>" <sum>
<sum>        ::= <product> | <sum> "+" <product> | <sum> "-" <product>
<product>    ::= <not> | <product> "*" <not> | <product> "/" <not>
  | <product> "%" <not>
<not>        ::= <simple> | "!" <not> | "!!" <not> | "-" <not>
<simple>     ::= <place> | <step> | <literal> | <call> | "(" <expr> ")"

<call>       ::= <name> "(" <args> ")"
<args>       ::= "" | <arg-list>
<arg-list>   ::= <expr> | <expr> "," <arg-list>

<literal>    ::= "0" | "1" | "false" | "true" | <number>
```

A `<name>` and a `<string>` are as in C, and a `<number>` is written as `42`, `0x2a` or
`0b101010`. The words of the language cannot be names, and in both languages neither
can `char`. A function cannot be called `any` or `all`.

What this says, and C does not:

- **`~~` and `!!` do not chain.** `a ~~ b ~~ c` is an error, because
  `(a ~~ b) ~~ c` and `a ~~ (b ~~ c)` are different things. The same goes for mixing
  them with `!`, `&&` or `||`. Write the parentheses.
- **`!!` in front of a value** is `!` twice, as in C. Between two values it is NOR.
- **Braces are never optional.**
- **A variable always starts with a value.** `bit b;` is an error.
- **`void` is not a value** and there are no casts.

Rules that do not fit in a BNF:

- A name is declared before it is used. A function may be used above its
  definition.
- A call passes the right number of values, of the right type.
- **`a = b;`** is a statement, not a value.
- **`for (start; condition; change) { ... }`** is a `while` with its three parts in one
  line. It does not need an `int`: `for (bit b = f(); b; b = f()) { ... }` is fine too.
  All three parts have to be there. A variable from the first part exists only in the
  loop.
- **A function that promises a value must return one** on every way through it.
- **`putbit(b)` and `putint(n)`** show a bit or a number, and nothing around it.
- **`printf`** knows `%d` for a number, `%b` for bits, and `%%`. This is the only place
  where a string can stand.
- **The parameters of `main`** come from the command line: `void main(bit a, int n)`
  runs as `./a.out -int 16 1 -12`.
- Both sides of every operator always run, the left one first. In C, `&&` and `||`
  may skip the right side; here they never do.
- **A function never calls itself**, also not through others.

### Lanes: `simd`

`simd` in front of a type makes a row of values, one in every lane. It is part of
the type, so parameters and functions can have it too.

- The number of lanes is not in the language. You choose it when you run the
  program: `./a.out -simd 64`.
- An operator works in every lane, and there the lanes never touch each other.
- **`any(a)`** is 1 when `a` is 1 in at least one lane, and **`all(a)`** when it is 1
  in all of them. They turn a `simd T` into one `T`, and they are the only place
  where lanes meet.
- A function written for plain values also takes `simd` values. Then all of it
  happens in every lane. So it cannot use `any` or `all`, which are about all lanes
  together.
- A plain `bit` may stand for a `simd bit`: it is the same in every lane. The other
  way round is an error.
- A `simd bit` cannot decide an `if` or a loop, because the program can only go one
  way. `any(a)` and `all(a)` can.
- `putbit` of a `simd bit` shows all lanes on a line of their own.

### Numbers: `int`

An `int` is a row of bits, like a `simd bit`. But the bits of an `int` belong
together: they are one number, and they may touch each other.

- The width is not in the language. You choose it when you run the program:
  `./a.out -int 16`. It can be 1 to 64 bits. A program that uses `int` does not run
  without it, and tells you so.
- **The five operators** work on an `int` bit by bit. So `a && b` is what C writes as
  `a & b`, and `!a` is `~a`.
- **`a << n` and `a >> n`** shift the bits. What goes over the edge is gone. `<<`
  brings in zeros. `>>` brings in copies of the highest bit, so a negative number
  stays negative. After a shift by the width or more, only those are left.
- **`a + b`, `a - b` and `-a`** are in two's complement: the highest bit is the sign,
  and what does not fit is lost. With `-int 8`, 127 + 1 is -128.
- **`a * b`** also keeps only what fits. **`a / b`** rounds towards 0, so `-7 / 2` is
  -3, and **`a % b`** is what is left, so `-7 % 2` is -1.
- **Dividing by zero stops the program.** Both sides of `&&` always run, so
  `b != 0 && a / b > 1` does not protect you. Use an `if`.
- **`==`, `!=`, `<`, `>`, `<=` and `>=`** compare two numbers and give a `bit`.
- **`any(n)`** is 1 when `n` has a 1 somewhere, and **`all(n)`** when it has only ones.
- **A `bit` is not an `int`**, and neither turns into the other by itself. From `int`
  to `bit`: compare, or use `any`. The other way round: `if (b) { n = 1; }`. So a
  number cannot decide an `if`; write `any(n)` or `n != 0`.
- **`i++`, `++i`, `i--` and `--i`** add or subtract 1. In front, the value is the new
  one, and behind, the old one. Here it is always clear what `i + i++` does, because
  everything goes from left to right: the first `i` is still the old one.
- **0 and 1 can be both**, and what they are used for decides. Where nothing decides,
  as in a `printf`, they are bits.
- **A number in the program has to fit.** If it does not, the program stops before it does
  anything, and says how wide an `int` has to be. A number like `100` is an amount, and
  needs room for the sign too, so it fits from `-int 8`. A number like `0xff` or `0b1010`
  is a row of bits, and only needs room for those: with `-int 8`, `0xff` is -1. This is
  about the numbers in the program text. A sum that gets too big still loses its highest
  bits.
- A number that is typed in when the program runs has to fit too, or the program stops.

### What the `int` instructions are made of

With `-S` you see that `a + b` is one instruction, `iadd`, on every machine. It
is a short way to write something that is made of bits. Here is what is inside each
of them. `x` and `y` are the bits of `a` and `b` at one place. The steps go from the
lowest place to the highest, which is the sign.

| you write | instruction | at every place | to start with |
|---|---|---|---|
| `a ~~ b`, `a !! b`, `!a`, `a && b`, `a \|\| b` | `inand` `inor` `inot` `iand` `ior` | the same operator on `x` and `y` | |
| `a + b` | `iadd` | answer: `xor(xor(x, y), carry)`<br>next carry: `(x && y) \|\| (carry && (x \|\| y))` | `carry` is 0 |
| `a - b` | `isub` | as `iadd`, with `!y` instead of `y` | `carry` is 1 |
| `-a` | `isub` | as `0 - a` | `carry` is 1 |
| `a++`, `++a` | `iadd` | as `a + 1` | `carry` is 0 |
| `a--`, `--a` | `isub` | as `a - 1` | `carry` is 1 |
| `a << 1` | `ishl` | answer: the `x` of the place below | below the lowest is a 0 |
| `a >> 1` | `ishr` | answer: the `x` of the place above | above the sign is the sign again |
| `a * b` | `imul` | if `y`: `sum = iadd(sum, a)`<br>then `a = ishl(a, 1)` | `sum` is 0 |
| `a / b`, `a % b` | `idiv` `irest` | long division, see below | |
| `a == b` | `iequal` | `same = same && !xor(x, y)` | `same` is 1 |
| `a < b` | `iless` | if `xor(x, y)`: `less = y`, but at the sign `less = x` | `less` is 0 |
| `any(a)` | `iany` | `found = found \|\| x` | `found` is 0 |
| `all(a)` | `iall` | `full = full && x` | `full` is 1 |

Long division starts with `rest` and `answer` at 0 and both numbers without their
sign. It goes from the highest place to the lowest, and does this at each:

```
rest = ishl(rest, 1), with x in the lowest place
answer = ishl(answer, 1)
if rest is not below b:
    rest = isub(rest, b)
    answer gets a 1 in the lowest place
```

`idiv` gives `answer`, with a minus if just one of the numbers had one. `irest` gives
`rest`, with the sign of `a`. "Below" is `iless` without its exception for the sign.

`xor(x, y)` is `(x ~~ y) && (x || y)`. A shift by `n` is `n` shifts by one. `a > b` is
`iless` the other way round, and `!=`, `<=` and `>=` have a `not` behind them. `iset`
copies a number. With a `v` in front, all of this happens in every lane.

In the bit language three more instructions are for memory and do not calculate: `array`
makes the places, `load` copies one of them out and `store` copies one in. For an array
of `int` they are `iarray`, `iload` and `istore`.

`examples/microcode.bit` in `bpucc` is this table as a program. It shows its own
answers next to those of the real instructions.

## Only in the bit language

```
<value-type> ::= ... | "simd" "int"

<statement>  ::= ...
  | <value-type> <name> "[" <number> "]" "=" "{" <arg-list> "}" ";"
<param>      ::= ... | <value-type> <name> "[" <number> "]"
<place>      ::= ... | <name> "[" <expr> "]"
```

The dots stand for the shared rules.

- **`getbit()`** reads a 0 or a 1 and skips spaces and line ends. Where a
  `simd bit` is needed, it reads one bit for every lane.
- **`getint()`** does the same for a number, written as in `-12`.
- **`main`** returns `bit` or `void`.
- **A function with an `if` or a loop** cannot run in every lane.

### A number in every lane: `simd int`

- The width has nothing to do with the number of lanes. You can run a program with
  `-int 16 -simd 1000`.
- `==`, `<` and the others give a `simd bit`, one answer for every lane.
- One lane that divides by zero stops the program.
- `any(n)` and `all(n)` are about all bits in all lanes. In a function that is written
  for a plain `int` and runs in every lane, each lane gets its own answer.

### Arrays

`bit a[100] = { 1 };` makes a row of 100 places in memory. `a[0]` is the first one and
`a[99]` the last.

- **It has to start with values,** like every variable. Places that you leave out are
  0, as in C, so `{ 0 }` makes all of them 0.
- **The size is a number in the program,** from 1 to 1000000. The index is an `int`, so a
  program with an array needs `-int`, wide enough to count to the end.
- **`a[i]++` and the like** work too. In `a[i] = i++` the first `i` is still the old one.
- **An index outside the array stops the program,** and it tells you which one. Because
  both sides of `&&` always run, `while (i < n && a[i] != 0)` also reads `a[n]`. Put an
  `if` inside the loop instead.
- **A function can ask for an array** of one size: `int sum(int a[100])`. It gets the
  array itself and not a copy, so it can change it.
- **There are no pointers.** `a` without an index is only for giving it to a function.
- **There are no arrays with `simd` yet.** Each lane could have an array of its own, or
  all lanes could share one. So a function with an array does not run in every lane
  either, and a `simd int` cannot be an index.

## Only in the quantum language

```
<value-type> ::= ... | "qbit" | "simd" "qbit" | "qunsigned"

<statement>  ::= ...
  | "look" "(" <expr> ")" <block>
  | "look" "(" <expr> ")" <block> "else" <block>
  | "watch" "(" <expr> ")" <block>
  | "do" <block> "watch" "(" <expr> ")" ";"

<call>       ::= ...
  | "turn" "(" <expr> "," <angle> ")"
  | "look" "(" <expr> ")"
  | "any" "(" <expr> ")"
  | "all" "(" <expr> ")"
  | "width" "(" <expr> ")"
  | "qft" "(" <expr> ")"
```

An `<angle>` is a constant number with a unit: `45.0d` is in degrees and `0.5r` in
radians. It may be negative.

### `turn` and `look`

- **`turn(q, 45.0d)`** rotates `q`. Think of 0 as an arrow at 0 degrees and 1 as an
  arrow at 90. Halfway, a look gives either one half of the time. Its value is `q`
  itself.
- **`look(q)`** gives a `bit`, by chance, and leaves `q` in what was seen. A `bit` is
  what you get by looking, and only a `bit` can be shown.

- **`qbit r = b;`** also works when `b` is a bit. Then `r` starts as what the bit is.
  That is allowed because a bit is known, so nothing is copied that cannot be. With
  `simd` every lane gets its own bit, or all of them the same one.
- **An operator may have a bit on one side and a qbit on the other.** Then the bit
  first becomes a fresh qbit in the same way, and the answer is a qbit. Everywhere
  else that a qbit is needed, a bit is an error.
- **A function for bits also takes qbits.** See
  [below](#a-function-for-known-values-also-takes-quantum-ones).

### Two kinds of choice

| | |
|---|---|
| `if (a) { ... }` | nobody looks: it happens where `a` is 1, and not where `a` is 0 |
| `look (a) { ... }` | look once, then do it or not |
| `watch (a) { ... }` | keep looking, and stop at 0 |
| `do { ... } watch (a);` | the same, but do it once first |

`look (a) { ... }` is short for `if (look(a)) { ... }`, and `watch (a) { ... }` for
`while (look(a)) { ... }`. A loop has to know whether to go on, so `while` and `for`
only take a `bit`. An `if` with a `bit` is the one you know from C. An `if` with a `qbit` works in lanes too, if everything in it
does.

Inside an `if` with a `qbit` you cannot look, show a bit, or turn a qbit that
decides. Nobody may find out which way it went. So you cannot `return` there either, or
change a `bit` or an `int` from outside: it would no longer be known. What is declared
inside the block may change, and an ordinary loop is fine. In `if (a && !b)` both `a` and `b`
decide, so neither can be turned there.

The same difference exists for lanes. `any(look(a))` looks in every lane and gives a
`bit`. `any(a)` does not look and gives a `qbit`, so `if (all(a)) { ... }` happens
where every lane is 1, and nobody knows. After that the lanes depend on each other.

### An `if` leaves nothing behind

A condition such as `a && !b` needs helper qbits for the answers in between. After the
block, and after the `else`, their steps are done once more, backwards. That makes
the helpers 0 again, and they remember nothing. So an `if` does what is in its block,
and nothing else.

There are cases in which a helper has to stay:

- It was turned, as in `if (turn(0, 45.0d))`. That is a coin, and nobody can know how
  it fell without looking.
- It depends on a qbit that the same condition turns later.
- The condition calls a function that has an `if` with a `bit`, or a `look` or
  `watch` with a block.

### What a qbit cannot do

- **It cannot be copied.** `qbit b = a;` is an error, and it is a law of nature, not
  a missing feature. For the same reason a plain `qbit` cannot stand for a
  `simd qbit`. A function gets the qbit itself, so a `turn` inside a function also
  turns it for the caller.
- **It cannot be overwritten.** `a = b;` would forget what `a` was. The only thing that
  can stand there is a step that can be taken back: `a = !a;`. In an `if` that is worth
  having: `if (b) { a = !a; }`.
- **It does not forget.** An operator leaves `a` and `b` as they were and puts its
  answer in a fresh qbit. In an `if` that is cleaned up, but an answer that you keep
  stays tied to where it came from. After `qbit b = a ~~ a;`, turning `a` twice by 45
  degrees no longer ends at a sure 1.

Also, `main` is always `void`. A function that gives a qbit has one `return`, at its
end. A `printf` with a qbit is an error: look first. And there are no arrays, no
`simd int`, and no `getbit` and `getint` here yet. What a program needs to know comes in
through the parameters of `main`.

### Numbers in superposition: `qunsigned`

A `qunsigned` is a row of qbits that belong together, like the bits of an `int`. It can
be every number at once. It counts from 0 upwards and has no negative numbers, so the
name is C's `unsigned` with a q.

- You choose the width when you run the program, apart from the `int`:
  `./a.out -int 16 -qunsigned 4`. It can be 1 to 20 qbits. **`width(x)`** tells how many,
  and it also works on an `int`.
- **`qunsigned x = n;`** starts as the number `n`. **`qunsigned x = turn(0, 45.0d);`** is
  all numbers at once, because `turn` turns every digit.
- **`look(x)`** gives an `int`. That needs one bit more than `x` has, for the sign.
- **A number in the program has to fit here too,** if it stands next to a `qunsigned` or
  becomes one. There is no sign, so `15` fits in 4 qbits and `20` does not.
- **The five operators, `==` and `!=`** ask without looking. The answer of `x == 5` is a
  `qbit`, and so is that of `any(x)` and `all(x)`. So `if (x == 5) { ... }` happens where
  `x` is 5, and `if (any(x && (1 << i))) { ... }` where digit `i` of `x` is 1.
- **`x + n`, `x - n` and `x * a % n`** make a fresh `qunsigned`. An `int` may stand next to
  a `qunsigned`, and in `x + y` and `x - y` both may be one. Too high starts again at 0, and
  below 0 comes the highest number. `5 - x` is not there yet; put the `x` in front.
- **`x = <expr>;` must have a way back.** The new value has to be made of the old one, and
  what else it uses has to be something else: `x = x + n;`, `x = x - n;`,
  `x = x * a % n;`, `x = !x;`, `x++;` or `x--;`. After `x = 5;` or `x = x / 2;` nobody could
  tell what `x` was, and a qbit cannot forget.
- **In `x * a % n`** only `x` is quantum. It has a way back when `a` and `n` share no factor
  and `x` is below `n`. If not, the program stops and says so. (A real machine could not
  see that, and would give wrong answers.) `x * a` without `% n` is an error.
- **`qft(x)`** is the quantum Fourier transform. A Fourier transform takes something
  apart into the rhythms it is made of, so this finds what comes back at equal distances.
  If the numbers in `x` that belong together are 4 apart, and there are 16 numbers, then
  after `qft(x)` a look gives 0, 4, 8 or 12: a whole number of times 16 / 4. Its value is
  `x` itself. To undo it, write `qft(x); x = !x + 1;`.
- `/`, `<<`, `>>`, `<` and `>` are not there for a `qunsigned`, and there is no
  `simd qunsigned` yet.

### A function for known values also takes quantum ones

A function that is written for a `bit` or an `int` can be called with a `qbit` or a
`qunsigned`. Then it works for all values at once:

```
int power(int a, int x, int n) {
    int y = 1;
    for (int i = 0; i < width(x); i++) {
        if (any(x && (1 << i))) { y = y * a % n; }
        a = a * a % n;
    }
    return y;
}
```

With a `qunsigned` for `x` the `if` asks without looking, so whether `y` changes is no
longer known. So `y` is a `qunsigned` there, and so is the answer. But `i` and `a` do not
depend on `x`: they stay an `int`, and the loop can count as always. The rule is: a
variable becomes quantum when a quantum value goes into it, or when it changes where a
qbit decides.

The function gets values and not the qbits themselves, so it never changes them for the
caller. And all rules for qbits hold in it. A loop that depends on `x` or an `=` without a
way back is an error, and the message says from which call it came.

### What the `qunsigned` instructions are made of

These are single instructions on every machine, like `iadd`. Inside they consist of
`flip` and `turn`. Here `x.0` is the lowest digit of `x`, and "flip `c` where `a`, `b`" is
`flip [c], [a], [b]`. An `if` around the instruction adds its qbit to the inputs of every
step.

| you write | instruction | steps |
|---|---|---|
| `qunsigned x = n;` | `qiset` | `qset` for every digit |
| `turn(x, 45.0d)`, `look(x)`, `!x`, `x && y` ... | `iturn` `ilook` `iset0` `iflip` | the same as for one qbit, for every digit |
| `x == y` | `iflip` `flip` | flip each `x.i` where `y.i`, and then every `x.i`<br>flip the answer where all of `x` is 1<br>then the first two backwards |
| `x + n` | `qiadd` | for each place `k` from the lowest, if `n` has a 1 there:<br>for `j` from the highest place down to `k`: flip `x.j` where `x.k` up to `x.(j-1)` are all 1 |
| `x + y` | `qiadd` | the same, and `y.k` is one more input |
| `x - n`, `x - y` | `qisub` | the steps of `qiadd`, backwards |
| `x * a % n` | `qimul` | see below |
| the way back of `qimul` | `qiunmul` | `qimul` with the number `b` for which `a * b % n` is 1 |
| `qft(x)` | `qft` | see below |

A fresh `qunsigned` that follows another one, as for `y = x + 1`, is an `iset` to 0 and then
an `iflip` with the other one as its input. `width` calculates nothing.

**`qimul`** needs a helper `z` that starts at 0 and has one digit more, and a helper `h`:

```
for each place k of x, from the lowest:
    c = a * (1 << k) % n            (a known number)
    where x.k:   z = qiadd(z, c)
                 z = qisub(z, n)
    flip h where the highest digit of z is 1, which means below 0
    where h:     z = qiadd(z, n)
    where x.k:   z = qisub(z, c)
    flip h where the highest digit of z is 0, and now h is 0 again
    where x.k:   z = qiadd(z, c)
swap x and z, digit by digit, with three flips each
do the loop once more, backwards, and with b instead of a
```

After the first loop `z` is `x * a % n`. After the last one `z` is 0 again, because it is
what the new `x` came from. This is where `b` is needed, and why `a` and `n` may share no
factor.

**`qft`** needs what an arrow in a plane cannot do: a hand that points in any direction,
as on a clock. Every number that `x` can be has its own.

```
for k from the highest place to the lowest:
    where x.k:            turn the hand by 180 degrees, so there is a minus
    turn x.k by 45 degrees
    for each lower place i:
        where x.k and x.i: turn the hand by 180 / (1 << (k - i)) degrees
swap the lowest digit with the highest, and so on to the middle
```

This is the transform of the books, with their sign (a plus in the exponent) and their
order of the digits: with `N` numbers, each `x` becomes all numbers `y` at once, equally
strong, and the hand of `y` has gone round `x * y / N` times. Many books end Shor's
algorithm with the inverse, where the hand goes round the other way. That moves a peak at
`y` to `N - y`, and for Shor's algorithm the chances stay the same.

The hand can be one extra qbit that is only ever turned. `examples/shor.qc` writes out
this list in the language itself, for three digits, with a qbit called `hand`. The
simulated machine keeps the hand next to each number.

## Why things are missing

The aim was a language you can keep in your head, in which every part has a reason.

- **No `char` or `float`.** Both are made of bits.
- **No `qint`,** with negative numbers. The word is kept free for it.
- **No recursion.** So the memory a program needs is known before it runs.
- **No pointers and no preprocessor.** An array always knows its size, and a pointer
  would forget it.
- **No shift for a `simd bit`.** Lanes only meet in `any` and `all`. When bits have to
  reach their neighbours, they belong in an `int`.
- **No `while` with a qbit.** Such a loop has to look, and looking changes things. So
  the word says it: `watch`.
