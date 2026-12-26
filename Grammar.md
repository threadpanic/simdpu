# The grammar of both languages

There are two languages here, and they are mostly one. The first part of this page
is what they share. After that comes what only the bit language has (`.bit`,
compiled by `bpucc`) and what only the quantum language has (`.qc`, compiled by
`qpucc`).

You are expected to know C. Where nothing is said, it is as in C.

## The shared language

Write `T` for the type of value: `bit` in the bit language, `qbit` in the quantum
language.

| | |
|---|---|
| function | `T name(T a, T b) { ... }` |
| variable | `T c = <expr>;` |
| lanes | `simd T c = <expr>;` |
| answer | `return <expr>;` |
| call | `name(a, b)` |
| values | `0` `1` `false` `true` |
| operators | `~~` `!!` `!` `&&` `\|\|` |
| choice | `if (a) { ... } else { ... }` |
| output | `putbit(...);` |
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

<params>     ::= "" | "void" | <param-list>
<param-list> ::= <param> | <param> "," <param-list>
<param>      ::= <value-type> <name>

<block>      ::= "{" <statements> "}"
<statements> ::= "" | <statement> <statements>

<statement>  ::= <value-type> <name> "=" <expr> ";"
  | <call> ";"
  | "return" ";"
  | "return" <expr> ";"
  | "if" "(" <expr> ")" <block>
  | "if" "(" <expr> ")" <block> "else" <block>

<expr>       ::= <or> | <simple> "~~" <simple> | <simple> "!!" <simple>
<or>         ::= <and> | <or> "||" <and>
<and>        ::= <not> | <and> "&&" <not>
<not>        ::= <simple> | "!" <not> | "!!" <not>
<simple>     ::= <name> | <literal> | <call> | "(" <expr> ")"

<call>       ::= <name> "(" <args> ")"
<args>       ::= "" | <arg-list>
<arg-list>   ::= <expr> | <expr> "," <arg-list>

<literal>    ::= "0" | "1" | "false" | "true"
```

A `<name>` is as in C. The words of the language cannot be names, and neither can
`for`, `int` and `char`.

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
- Both sides of every operator always run, the left one first. In C, `&&` and `||`
  may skip the right side; here they never do.
- **A function never calls itself**, also not through others.

### Lanes: `simd`

`simd` in front of a type makes a row of values, one in every lane. It is part of
the type, so parameters and functions can have it too.

- The number of lanes is not in the language. You choose it when you run the
  program: `./a.out -simd 64`.
- An operator works in every lane, and lanes never touch each other.
- A function written for plain values also takes `simd` values. Then all of it
  happens in every lane.
- A plain `bit` may stand for a `simd bit`: it is the same in every lane. The other
  way round is an error.
- A `simd bit` cannot decide an `if` or a loop, because the program can only go one
  way.
- `putbit` of a `simd bit` shows all lanes on a line of their own.

## Only in the bit language

```
<value-type> ::= "bit" | "simd" "bit"

<statement>  ::= ...
  | <name> "=" <expr> ";"
  | "while" "(" <expr> ")" <block>
  | "do" <block> "while" "(" <expr> ")" ";"
  | "printf" "(" <string> ")" ";"
  | "printf" "(" <string> "," <arg-list> ")" ";"
```

The dots stand for the shared statements. A `<string>` is as in C.

- **A variable can change:** `a = b;` is a statement, not a value.
- **`getbit()`** reads a 0 or a 1 and skips spaces and line ends. Where a
  `simd bit` is needed, it reads one bit for every lane.
- **`putbit(b)`** shows a bit.
- **`printf`** knows `%b` and `%d` for a bit, and `%%`. This is the only place where
  a string can stand.
- **`main`** returns `bit` or `void`. Its parameters come from the command line:
  `bit main(bit a, bit b)` runs as `./a.out 1 0`.
- **A `bit` function must return** on every way through it.
- **A function with an `if` or a loop** cannot run in every lane.

## Only in the quantum language

```
<value-type> ::= "qbit" | "bit" | "simd" "qbit" | "simd" "bit"

<statement>  ::= ...
  | "putbit" "(" <expr> ")" ";"
  | "look" "(" <expr> ")" <block>
  | "look" "(" <expr> ")" <block> "else" <block>
  | "watch" "(" <expr> ")" <block>
  | "do" <block> "watch" "(" <expr> ")" ";"

<call>       ::= ...
  | "turn" "(" <expr> "," <angle> ")"
  | "look" "(" <expr> ")"
```

An `<angle>` is a constant number with a unit: `45.0d` is in degrees and `0.5r` in
radians. It may be negative. This is the only place where a number other than 0 and
1 can stand.

### `turn` and `look`

- **`turn(q, 45.0d)`** rotates `q`. Think of 0 as an arrow at 0 degrees and 1 as an
  arrow at 90. Halfway, a look gives either one half of the time. Its value is `q`
  itself.
- **`look(q)`** gives a `bit`, by chance, and leaves `q` in what was seen. A `bit` is
  what you get by looking, and only a `bit` can be shown.

### Two kinds of choice

| | |
|---|---|
| `if (a) { ... }` | nobody looks: it happens where `a` is 1, and not where `a` is 0 |
| `look (a) { ... }` | look once, then do it or not |
| `watch (a) { ... }` | keep looking, and stop at 0 |
| `do { ... } watch (a);` | the same, but do it once first |

`look (a) { ... }` is short for `if (look(a)) { ... }`. An `if` with a `bit` is the
one you know from C. An `if` with a `qbit` works in lanes too, if everything in it
does.

Inside an `if` with a `qbit` you cannot look, show a bit, or turn the qbit that
decides. Nobody may find out which way it went.

### What a qbit cannot do

- **It cannot be copied.** `qbit b = a;` is an error, and it is a law of nature, not
  a missing feature. For the same reason a plain `qbit` cannot stand for a
  `simd qbit`. A function gets the qbit itself, so a `turn` inside a function also
  turns it for the caller.
- **It cannot be overwritten.** There is no `a = b;`.
- **It does not forget.** An operator leaves `a` and `b` as they were and puts its
  answer in a fresh qbit, which stays tied to them. After `qbit b = a ~~ a;`, turning
  `a` twice by 45 degrees no longer ends at a sure 1.

Also, `main` is always `void main()`, and `return` is the last statement of a
function. The operators work on qbits, not on what you got by looking.

## Why things are missing

The aim was a language you can keep in your head, in which every part has a reason.

- **No `int`, `char` or `float`.** All of those are made of bits. `for` went with
  them, since it is mostly there to count.
- **No recursion.** So the memory a program needs is known before it runs.
- **No arrays, pointers or preprocessor.** A pointer is a number, and there are no
  numbers.
- **No shifts.** Lanes never touch, so there is no way yet to pass a bit to the
  neighbour.
- **No `while` in the quantum language.** A loop has to look, and looking changes
  things. So the word says it: `watch`.
