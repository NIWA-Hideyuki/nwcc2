# Tiny Scheme User Manual

`tiny-scheme` is a small Scheme interpreter generated with nwcc2. It reads a
single `.scm` file or, with no arguments, starts a REPL, evaluates expressions
in order, and writes results to standard output.

## 1. Build

```sh
make
```

Output: the `tiny-scheme` executable. Clean with `make clean`.

## 2. Running

```sh
./tiny-scheme input.scm   # Run a script file
./tiny-scheme             # Start interactive REPL (Ctrl-D to exit)
```

- Normal invocation takes 0 arguments (REPL) or 1 argument (`.scm` file). The
  common generated-parser options `-o`, `-`, and `--trace` are also available.
- `display`/`write` output goes to standard output.
- Because the grammar uses `Suffix scm;` (no output suffix), no output file
  with the same base name as the input file is created.
- In file mode, `init.scm` in the current directory is loaded automatically
  at startup if present.
- On error, an error message is printed, the rest of the line is skipped, and
  execution continues.

## 3. Language basics

### 3.1 Data types

- Numbers: double-precision floating point (`number?`, `integer?`, `real?`)
- Booleans: `#t`, `#f` (`#T`/`#F` are also accepted)
- Characters: `#\a`, `#\space`, `#\newline`, `#\tab`, `#\return`, `#\x41` (hex)
- Strings: `"..."` (escapes: `\n`, `\t`, `\r`, `\\`, `\"`, `\0`, `\xHH`)
- Symbols: `foo`, `+`, `-`, etc.
- Lists and pairs: `'(a b c)`, dotted pair `(a . b)`
- Vectors: `#(1 2 3)`
- Procedures: primitives and closures
- Ports: input/output ports
- Empty list: `'()` or `nil`
- EOF object

### 3.2 Comments

- Line comments: from `;` to the end of the line
- Block comments: `#| ... |#` (nestable)

### 3.3 Reader syntax

| Syntax | Meaning |
|--------|---------|
| `'x` | `(quote x)` |
| `` `x `` | `(quasiquote x)` |
| `,x` | `(unquote x)` |
| `,@x` | `(unquote-splicing x)` |
| `#(a b)` | vector |

### 3.4 Truth values

Only `#f` and the empty list are false. Everything else is true (`0` and `""`
are also true).

## 4. Special forms

- `quote`, `quasiquote`, `unquote`, `unquote-splicing`
- `if`: `(if test then else)`
- `define`: `(define x v)` / `(define (f params...) body...)`
- `set!`: `(set! x v)`
- `lambda`: `(lambda (params...) body...)`
- `begin`: evaluate expressions in order
- `let`, `let*`, `letrec`, named `let`
- `cond`: `(cond (test body...) ... (else body...))`, with `=>` support
- `and`, `or`
- `when`, `unless`
- `case`: `(case key ((a b) body...) (else body...))`
- `delay`: `(delay expr)` (converted to a `lambda` thunk)
- `do`: `(do ((var init step) ...) (test result...) body...)`

## 5. Built-in procedures

### 5.1 Arithmetic

`+`, `-`, `*`, `/`, `remainder`, `modulo`, `quotient`, `abs`, `min`, `max`, `floor`, `ceiling`, `trunc`, `round`, `sqrt`, `expt`, `exp`, `log`, `sin`, `cos`, `tan`, `asin`, `acos`, `atan`, `gcd`, `lcm`

### 5.2 Comparisons

`=`, `<`, `>`, `<=`, `>=`, `zero?`, `positive?`, `negative?`, `odd?`, `even?`, `exact?`, `inexact?`

Note: `exact?` always returns `#t` and `inexact?` always returns `#f` (all
numbers are double precision).

### 5.3 Type predicates

`null?`, `pair?`, `list?`, `number?`, `integer?`, `real?`, `string?`, `symbol?`, `char?`, `boolean?`, `port?`, `procedure?`, `vector?`, `eof-object?`, `environment?`, `atom?` / `atom`

### 5.4 Lists

`cons`, `car`, `cdr`, `caar`, `cadr`, `cdar`, `cddr`, `not`, `list`, `length`, `append`, `reverse`, `last-pair`, `list-tail`, `list-ref`, `member`, `memq`, `memv`, `assoc`, `assq`, `assv`

### 5.5 Equality

`equal?`, `eq?`, `eq`, `eqv?`

### 5.6 Strings

`string-length`, `string-ref`, `string-set!`, `substring`, `string-append`, `string-copy`, `string-fill!`, `string->symbol`, `symbol->string`, `string->number`, `number->string`, `string=?`, `string<?`, `string-ci=?`

### 5.7 Characters

`char->integer`, `integer->char`, `char=?`, `char<?`

### 5.8 Vectors

`make-vector`, `vector`, `vector-length`, `vector-ref`, `vector-set!`, `vector->list`, `list->vector`, `vector-fill!`

### 5.9 Higher-order and control

`apply`, `eval`, `force`, `map`, `for-each`, `foldr`, `load`, `exit`, `quit`

### 5.10 Environment and introspection

`interaction-environment`, `current-environment`, `defined?`, `gensym`, `oblist`, `macro-expand`, `get-closure-code`, `make-closure`, `put`, `get`

Note: `macro-expand` is a stub that returns its input unchanged.
`make-closure` has limited support.

### 5.11 I/O and ports

`display`, `write`, `newline`, `flush`, `write-char`,
`read-char`, `peek-char`, `char-ready?`, `read`, `eof-object?`, `current-input-port`, `current-output-port`, `open-input-file`, `open-output-file`, `open-input-output-file`, `close-input-port`, `close-output-port`, `close-port`, `set-input-port`, `set-output-port`, `input-port?`, `output-port?`, `input-output-port?`, `open-input-string`, `open-output-string`, `get-output-string`

Note: string ports (`open-input-string`, etc.) are stubs and do not fully
work.

`flush` writes a string or other value and immediately flushes the buffer.
`(flush "abc")` writes to the current output port, `(flush "abc" port)` writes
to the given port, and `(flush)` flushes the current output port without
writing anything.

`(inkey)` reads a key without blocking. If a key is pressed it returns the
ASCII code (0-255); otherwise it returns `-1`. On a terminal it reads one key
without waiting for Enter. Use `(eqv? (inkey) -1)` to test for no key.

### 5.12 Other

`gc`, `gcverbose`, `tracing`, `new-segment`

`(gc)` explicitly performs a mark-sweep garbage collection. `Val` and `Env`
objects are also collected automatically based on allocation volume.
`gcverbose`, `tracing`, and `new-segment` are compatibility stubs.

## 6. Examples

### 6.1 Factorial

```scheme
(define (fact n)
  (if (= n 0) 1 (* n (fact (- n 1)))))
(display (fact 5))   ; 120
(newline)
```

### 6.2 File output

```scheme
(define op (open-output-file "out.txt"))
(display "hello" op)
(newline op)
(close-output-port op)
```

### 6.3 File input

```scheme
(define ip (open-input-file "out.txt"))
(display (read ip)) (newline)
(close-input-port ip)
```

### 6.4 Higher-order functions

```scheme
(display (map (lambda (x) (* x x)) '(1 2 3)))   ; (1 4 9)
(newline)
(display (foldr + 0 '(1 2 3)))                    ; 6
(newline)
```

## 7. Limitations and notes

- All numbers are double-precision floating point. There are no rationals,
  complex numbers, or exact integer arithmetic.
- `load` resolves relative paths against the current directory.
- Error recovery is line-based, so evaluation state may be left partially
  updated.
- `delay`/`force` are simple implementations.
- String ports are stubs.
- Macros (`define-macro` / `define-syntax`) are not supported.
- Concurrency is not supported. Tail calls are optimized. `Val` and `Env`
  objects are managed by a mark-sweep GC and collected automatically based on
  allocation volume (use `(gc)` to collect explicitly).

## 8. Distribution

- `tiny-scheme.n`: nwcc2 grammar file
- `ts_runtime.c` / `ts_runtime.h`: runtime (evaluator and built-in procedures)
- `ts_parser.c` / `ts_parser.h`: token matchers and AST-building actions
- `nwcclex.c`, `nwcc.h`, `nwcclex.h`, `nwcc_rt.h`: nwcc2 generated runtime / reusable headers
- `Makefile`: build and tests
- `hello.scm`, `testall.scm`, `feats.scm`, `inkey.scm`, `tco.scm`, `gc.scm`: samples and tests
- `games/`: games and `shooter.md`
