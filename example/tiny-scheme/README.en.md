# Tiny Scheme interpreter (nwcc2 example)

This directory contains a small Scheme interpreter built with nwcc2.

## Build

```sh
make
```

## Usage

```sh
./tiny-scheme input.scm     # Run a script file
./tiny-scheme               # Start interactive REPL (Ctrl-D to exit)
```

The REPL reads additional lines until parentheses are balanced, so multiline
`define` and `lambda` forms can be entered directly. Evaluation results are
printed unless the expression returns `void` (as with `define` or `display`).

## Supported Scheme subset

- Numbers, symbols, strings, characters, booleans, lists, vectors
- `define`, `lambda`, `let`, `let*`, `letrec`, `if`, `cond`, `case`, `and`, `or`, `when`, `unless`, `begin`, `do`
- Quasiquote/unquote/unquote-splicing
- Arithmetic, comparisons, type predicates
- List, string, vector, character operations
- Basic I/O: `display`, `write`, `newline`, `read`, `load`
- `map`, `for-each`, `foldr`, `apply`, `eval`
- `rnd` — pseudo-random number in `[0, 1)`.
- `clr` — clear the screen (ANSI clear + cursor home).
- `sleep` — `(sleep seconds)` pauses for the given number of seconds; fractional values supported.
- `inkey` — non-blocking key read: returns the ASCII code (0-255) of a pressed key, or `-1` when no key is available.
- `\e` inside a string literal becomes ESC (0x1b), for ANSI color/cursor sequences.

## Games

`games/` contains three animation ports of tiny-basic programs and one
shooting game.

```sh
make -C games shoot     # Shooting game
make -C games test      # Check output of 4 programs
```

`shooter.scm` uses `inkey`. Use `a` / `d` (or the left/right arrow keys) to
move and `space` (or `z`) to shoot. See `games/shooter.md` for details.

## Notes

- The interpreter is generated from `tiny-scheme.n` by nwcc2.
- `Program` is a real nwcc2 EBNF rule: `Program = { datum </ TsEvalTop(); /> } ;`.
  Each rule builds an S-expression `Val*` and `TsEvalTop()` evaluates it,
  the same way `tiny-forth` drives `program()` from its runtime.
- `ts_parser.c` contains the token matchers and AST-building actions that
  bridge `RdFp` to the generated rules; `ts_runtime.c` keeps the evaluator
  and builtins.
- Tail calls in evaluator tail positions (`if` branches, last expression of
  `begin`/`let`/`let*`/`letrec`/`cond`/`case`/`when`/`unless`, `and`/`or`,
  `do` results, `apply`/`eval`/`force`, and closure calls) are evaluated
  iteratively without growing the C stack.
- `Val` and `Env` objects are managed by a conservative mark-sweep garbage
  collector with automatic collection during evaluation; `(gc)` runs a full
  collection explicitly. Cyclic structures and closure environments are
  reclaimed. `gcverbose`, `tracing`, and `new-segment` remain compatibility
  stubs.
