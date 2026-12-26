# Macro Scheme interpreter (nwcc2 example)

English version: [README.en.md](README.en.md)

`tiny-scheme` に Common Lisp 風の `defmacro` を追加したサンプルです。nwcc2 で生成した小さな Scheme インタプリタで、マクロは展開時に未評価の引数を受け取り、展開結果の式を評価器が同じ末尾位置で評価します。

## Build

```sh
make
```

## Usage

```sh
./macro-scheme input.scm     # スクリプトファイルを実行
./macro-scheme               # 対話型 REPL を起動（Ctrl-D で終了）
```

REPL では括弧が閉じるまで行を読み足すため、複数行の `define` や `defmacro` もそのまま入力できます。
評価結果は `define` や `display` など `void` を返す式以外に表示されます。

## Supported Scheme subset

- Numbers, symbols, strings, characters, booleans, lists, vectors
- `define`, `lambda`, `let`, `let*`, `letrec`, `if`, `cond`, `case`, `and`, `or`, `when`, `unless`, `begin`, `do`
- Quasiquote/unquote/unquote-splicing
- Common Lisp 風マクロ: `defmacro`（`&optional` / `&rest` / `&body` / `&key` / `&aux` / `&whole` / `&environment`、分割代入、ドキュメント文字列）、`define-macro`、`macrolet`、`macroexpand`、`macroexpand-1`、`gensym`（`(gensym)` / `(gensym "prefix")`）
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

マクロはインタプリタの評価時に展開されます。引数は評価されずにマクロのパラメータへ束縛され、マクロ本体は定義時の環境で評価され、式を返します。その式は呼び出し側の環境で評価され、末尾位置のまま評価されるため末尾呼び出し最適化も保たれます。

- `defmacro` / `define-macro` で大域または局所（`lambda` 本体など）に定義できます。
- `macrolet` はレキシカルスコープのローカルマクロを定義します。
- `macroexpand-1` は 1 段、`macroexpand` は先頭がマクロでなくなるまで展開します（`macro-expand` は `macroexpand` の別名）。
- 衛生マクロ（`define-syntax` / `syntax-rules`）は未対応です。変数捕獲は Common Lisp と同様に `gensym` で回避してください。
- 特殊形式と同名のマクロは定義できません（`if` や `when` などは特殊形式が優先されます）。

例題集: `macro-examples.scm` に macro-scheme ならではの例題を 11 本収録しています（`./macro-scheme macro-examples.scm` で実行）。

詳細は [macro-scheme使用手引書.md](macro-scheme使用手引書.md) を参照してください。

## Games

`games/` には tiny-basic のアニメーション移植 3 本と、シューティングゲーム 1 本があります。

```sh
make -C games shoot     # シューティングゲーム
make -C games test      # 4 本の出力チェック
```

`shooter.scm` は `inkey` を使います。`a` / `d`（または左右矢印）で移動、`space`（または `z`）で射撃します。詳細は `games/shooter.md` を参照してください。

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
