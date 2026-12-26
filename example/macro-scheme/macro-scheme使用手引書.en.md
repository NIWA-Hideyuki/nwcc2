# Macro Scheme User Manual

`macro-scheme` is a small Scheme interpreter generated with nwcc2: `tiny-scheme`
extended with Common Lisp style macros. It reads a single `.scm` file or, with
no arguments, starts a REPL, evaluates expressions in order, and writes results
to standard output.

## 1. Build

```sh
make
```

Output: the `macro-scheme` executable. Clean with `make clean`.

## 2. Running

```sh
./macro-scheme input.scm   # Run a script file
./macro-scheme             # Start interactive REPL (Ctrl-D to exit)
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
- Macros: objects created by `defmacro` / `define-macro` / `macrolet` (printed as `#<macro name>`)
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
- `defmacro`, `define-macro`: macro definition (section 6)
- `macrolet`: local macro definition (section 6)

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

`interaction-environment`, `current-environment`, `defined?`, `gensym`, `oblist`, `macro-expand`, `macroexpand`, `macroexpand-1`, `get-closure-code`, `make-closure`, `put`, `get`

- `macroexpand-1` expands a form one step. If the head is not a macro it
  returns the form unchanged.
- `macroexpand` expands repeatedly while the head of the form is a macro.
- `macro-expand` is an alias of `macroexpand`.
- These primitives resolve macros in the current environment; an optional
  environment argument is ignored.
- `(gensym)` returns a unique symbol `g0`, `g1`, ...; `(gensym "prefix")` or
  `(gensym 'prefix)` returns `prefix0`, `prefix1`, ...
- `make-closure` has limited support.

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

## 6. Common Lisp style macros

### 6.1 Definition and expansion model

```scheme
(defmacro name lambda-list body...)
```

When the evaluator reaches a macro call `(name arg...)`, the arguments are not
evaluated: the argument forms are bound to the macro parameters, and the macro
body is evaluated in the macro's definition environment. The form returned by
the body is evaluated in place of the call.

```scheme
(defmacro my-when (test &body body)
  `(if ,test (begin ,@body)))

(my-when #t 1 2 3)   ; => 3
```

- The macro body runs at expansion time, so helper functions called from the
  body must be defined before the macro is used.
- The expansion is evaluated in the caller's environment; an expansion that
  contains `define` or `set!` defines or assigns in the caller.
- Expansion happens in the evaluator's tail position, so tail-call
  optimization is preserved when a macro expands into `if` and similar forms.
- There is no separate compile or bulk pre-expansion pass. A macro call inside
  a function body is expanded again every time that function is called (same
  semantics, but expansion-time side effects repeat as well).
- Macro objects print as `#<macro name>`. `procedure?` returns `#t` for them,
  but calling one through `apply` runs the macro body as an ordinary closure
  instead of expanding a call. Macros are expanded only in operator position.
- If the first body form is a string and more forms follow, it is discarded as
  a docstring.

### 6.2 Lambda lists

Macro lambda lists support Common Lisp style parameter specifications.

| Specification | Meaning |
|---------------|---------|
| `x` | Required parameter; binds one argument form |
| `&optional (x default supplied-p)` | Optional parameter; `supplied-p` is `#t` when supplied, `#f` otherwise |
| `&rest r` / `&body r` | Binds the list of remaining argument forms |
| `&key x` / `&key (x default supplied-p)` | Keyword parameter; keyword name is `:x` |
| `&key ((:kw var) default supplied-p)` | Separate keyword name and variable name |
| `&aux (x expr)` | Auxiliary variable that consumes no argument; `expr` is evaluated at expansion time |
| `&whole w` | Binds the whole call form `(name arg...)` |
| `&environment e` | Environment parameter; this implementation binds `nil` as a placeholder |

- Default expressions for `&optional` / `&key` / `&aux` are evaluated at
  expansion time in an environment where earlier parameters are already bound.
- Unknown keyword arguments are ignored in this implementation (and
  `&allow-other-keys` is accepted). An odd number of keyword argument forms is
  an error.
- Parameters support destructuring: a list pattern such as `(a b)` destructures
  the corresponding argument form, and a dotted pattern `(a . r)` binds the
  rest of the pair to `r`.

```scheme
(defmacro opt (a &optional (b 10) (c (+ b 1) cp))
  `(list ,a ,b ,c ,cp))
(opt 1)        ; => (1 10 11 #f)
(opt 1 5 9)    ; => (1 5 9 #t)

(defmacro kw (&key a (b 2))
  `(list ,a ,b))
(kw :a 1)      ; => (1 2)

(defmacro nested ((a (b c)) &rest d)
  `(list ,a ,b ,c ',d))
(nested (1 (2 3)) 4 5)   ; => (1 2 3 (4 5))
```

### 6.3 Local macros

- `macrolet` defines lexically scoped local macros.

```scheme
(macrolet ((twice (x) `(+ ,x ,x)))
  (twice 21))                  ; => 42
```

In the body of `macrolet`, the local macros take precedence over global macros.
Macros defined in the same `macrolet` can refer to each other.

- Running `defmacro` inside a `lambda` body or similar defines the macro in
  that evaluation environment (usable as a local macro).

```scheme
(define (add-x x)
  (defmacro addx (y) `(+ ,y ,x))
  (addx 10))
(add-x 5)                      ; => 15
```

- When a variable with the same name as a macro is bound by `let`, that scope
  treats the name as an ordinary procedure/closure rather than a macro.

### 6.4 define-macro

Scheme-style definition syntax is also accepted.

```scheme
(define-macro (name . lambda-list) body...)
(define-macro name lambda-list body...)
```

Both use the same lambda-list and expansion rules as `defmacro`.

### 6.5 Avoiding variable capture with gensym

Macros in this implementation are not hygienic (as in Common Lisp). Use
`gensym` for temporary variables introduced by an expansion.

```scheme
(defmacro swap! (a b)
  (let ((tmp (gensym "tmp")))
    `(let ((,tmp ,a)) (set! ,a ,b) (set! ,b ,tmp))))
```

### 6.6 macroexpand / macroexpand-1

```scheme
(defmacro inc (x) `(+ ,x 1))
(macroexpand-1 '(inc (inc 5)))   ; => (+ (inc 5) 1)
(macroexpand   '(inc (inc 5)))   ; => (+ (inc 5) 1)
```

Both operate on the head macro call only. `macroexpand` repeats while the head
of the result is again a macro, but it does not expand inside special forms
such as `if`.

### 6.7 Example exercises

`macro-examples.scm` contains 11 worked examples specific to macro-scheme. Run it with `./macro-scheme macro-examples.scm`; each exercise includes the problem, the solution, and the expected output as comments.

1. `my-when` — `&body` and quasiquote
2. `my-or` — recursive expansion, short-circuit evaluation, `gensym`
3. `swap!` / `inc!` — macros that update a place
4. `dolist` — destructuring, `&body`, and loop generation
5. `defrecord` — a macro that generates a bundle of `define`s
6. `macrolet` — lexically scoped local macros
7. `debug-print` — `&key` and `&optional`
8. `def-const-macro` / `def-alias` — a macro that defines macros
9. `aif` — intentional variable capture (unhygienic macro)
10. `while` — a control-structure macro in tail position
11. `macroexpand-1` / `macroexpand` — inspecting expansions

### 6.8 Limitations

- Hygienic macros (`define-syntax` / `syntax-rules`) are not supported.
- A macro cannot have the same name as a special form. The evaluator checks
  special-form names before macros, so `defmacro` with a name such as `if` or
  `when` is shadowed by the special form.
- `&environment` is a placeholder bound to `nil`.
- Infinite macro expansion is not detected (a macro that keeps returning
  itself will not terminate).
- Unknown `&key` keywords are ignored rather than signalled as errors.

## 7. Examples

### 7.1 Factorial

```scheme
(define (fact n)
  (if (= n 0) 1 (* n (fact (- n 1)))))
(display (fact 5))   ; 120
(newline)
```

### 7.2 File output

```scheme
(define op (open-output-file "out.txt"))
(display "hello" op)
(newline op)
(close-output-port op)
```

### 7.3 File input

```scheme
(define ip (open-input-file "out.txt"))
(display (read ip)) (newline)
(close-input-port ip)
```

### 7.4 Higher-order functions

```scheme
(display (map (lambda (x) (* x x)) '(1 2 3)))   ; (1 4 9)
(newline)
(display (foldr + 0 '(1 2 3)))                    ; 6
(newline)
```

### 7.5 Defining defun with a macro

```scheme
(defmacro defun (name args &body body)
  `(define ,name (lambda ,args ,@body)))
(defun sq (x) (* x x))
(display (sq 7))   ; 49
(newline)
```

## 8. Limitations and notes

- All numbers are double-precision floating point. There are no rationals,
  complex numbers, or exact integer arithmetic.
- `load` resolves relative paths against the current directory.
- Error recovery is line-based, so evaluation state may be left partially
  updated.
- `delay`/`force` are simple implementations.
- String ports are stubs.
- Only Common Lisp style unhygienic `defmacro` is supported; `define-syntax` /
  `syntax-rules` (hygienic macros) are not supported.
- Concurrency is not supported. Tail calls are optimized. `Val` and `Env`
  objects are managed by a mark-sweep GC and collected automatically based on
  allocation volume (use `(gc)` to collect explicitly).

## 9. Distribution

- `macro-scheme.n`: nwcc2 grammar file
- `ts_runtime.c` / `ts_runtime.h`: runtime (evaluator, macro expander, built-in procedures)
- `ts_parser.c` / `ts_parser.h`: token matchers and AST-building actions
- `nwcclex.c`, `nwcc.h`, `nwcclex.h`, `nwcc_rt.h`: nwcc2 generated runtime / reusable headers
- `Makefile`: build and tests
- `hello.scm`, `testall.scm`, `testmacro.scm`, `macro-examples.scm`, `feats.scm`, `inkey.scm`, `tco.scm`, `gc.scm`: samples and tests (`macro-examples.scm` is the exercise collection)
- `games/`: games and `shooter.md`
