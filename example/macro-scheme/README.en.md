# Macro Scheme interpreter (nwcc2 example)

Japanese version: [README.md](README.md)

This is a sample that adds Common Lisp style `defmacro` to `tiny-scheme`.
It is a small Scheme interpreter generated with nwcc2: a macro receives its
argument forms unevaluated at expansion time, and the resulting form is
evaluated by the evaluator in the same tail position.

## Build

```sh
make
```

## Usage

```sh
./macro-scheme input.scm     # Run a script file
./macro-scheme               # Start interactive REPL (Ctrl-D to exit)
```

The REPL reads additional lines until parentheses are balanced, so multiline
`define` and `defmacro` forms can be entered directly. Evaluation results are
printed unless the expression returns `void` (as with `define` or `display`).

## Supported Scheme subset

- Numbers, symbols, strings, characters, booleans, lists, vectors
- `define`, `lambda`, `let`, `let*`, `letrec`, `if`, `cond`, `case`, `and`, `or`, `when`, `unless`, `begin`, `do`
- Quasiquote/unquote/unquote-splicing
- Common Lisp style macros: `defmacro` (`&optional` / `&rest` / `&body` / `&key` / `&aux` / `&whole` / `&environment`, destructuring, docstrings), `define-macro`, `macrolet`, `macroexpand`, `macroexpand-1`, `gensym` (`(gensym)` / `(gensym "prefix")`)
- Arithmetic, comparisons, type predicates
- List, string, vector, character operations
- Basic I/O: `display`, `write`, `newline`, `read`, `load`
- `map`, `for-each`, `foldr`, `apply`, `eval`
- `rnd` — pseudo-random number in `[0, 1)`.
- `clr` — clear the screen (ANSI clear + cursor home).
- `sleep` — `(sleep seconds)` pauses for the given number of seconds; fractional values supported.
- `inkey` — non-blocking key read: returns the ASCII code (0-255) of a pressed key, or `-1` when no key is available.
- `\e` inside a string literal becomes ESC (0x1b), for ANSI color/cursor sequences.

## Macros

```scheme
(defmacro my-when (test &body body)
  `(if ,test (begin ,@body)))

(my-when #t (display "yes") (newline))
```

Macros are expanded when the interpreter evaluates a call. Argument forms are
not evaluated; they are bound to the macro parameters, the macro body is
evaluated in the macro's definition environment, and the returned form is
evaluated in the caller's environment. The expansion stays in tail position,
so tail-call optimization is preserved.

- `defmacro` / `define-macro` can define macros globally or locally (for
  example inside a `lambda` body).
- `macrolet` defines lexically scoped local macros.
- `macroexpand-1` expands one step; `macroexpand` expands until the head is no
  longer a macro (`macro-expand` is an alias of `macroexpand`).
- Hygienic macros (`define-syntax` / `syntax-rules`) are not supported. Avoid
  variable capture with `gensym`, as in Common Lisp.
- A macro cannot shadow a special form name (`if`, `when`, etc.); special
  forms take precedence.

A set of 11 worked examples specific to macro-scheme is in `macro-examples.scm` (run `./macro-scheme macro-examples.scm`).

See [macro-scheme使用手引書.en.md](macro-scheme使用手引書.en.md) for details.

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

- The interpreter is generated from `macro-scheme.n` by nwcc2.
- `Program` is a real nwcc2 EBNF rule: `Program = { datum </ TsEvalTop(); /> } ;`.
  Each rule builds an S-expression `Val*` and `TsEvalTop()` evaluates it,
  the same way `tiny-forth` drives `program()` from its runtime.
- `ts_parser.c` contains the token matchers and AST-building actions that
  bridge `RdFp` to the generated rules; `ts_runtime.c` keeps the evaluator
  and builtins.
- Tail calls in evaluator tail positions (`if` branches, last expression of
  `begin`/`let`/`let*`/`letrec`/`cond`/`case`/`when`/`unless`, `and`/`or`,
  `do` results, `apply`/`eval`/`force`, macro expansions, and closure calls)
  are evaluated iteratively without growing the C stack.
- Macro expansion happens on every evaluation of a macro call (there is no
  separate compile/pre-expansion pass), so a macro call inside a function
  body is expanded again on each call to that function.
- `Val` and `Env` objects are managed by a conservative mark-sweep garbage
  collector with automatic collection during evaluation; `(gc)` runs a full
  collection explicitly. Cyclic structures and closure environments are
  reclaimed. `gcverbose`, `tracing`, and `new-segment` remain compatibility
  stubs.
