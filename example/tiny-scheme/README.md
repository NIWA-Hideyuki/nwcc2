# Tiny Scheme interpreter (nwcc2 example)

English version: [README.en.md](README.en.md)

This directory contains a small Scheme interpreter built with nwcc2.

## Build

```sh
make
```

## Usage

```sh
./tiny-scheme input.scm     # スクリプトファイルを実行
./tiny-scheme               # 対話型 REPL を起動（Ctrl-D で終了）
```

REPL では括弧が閉じるまで行を読み足すため、複数行の `define` や `lambda` もそのまま入力できます。
評価結果は `define` や `display` など `void` を返す式以外に表示されます。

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

`games/` には tiny-basic のアニメーション移植 3 本と、シューティングゲーム 1 本があります。

```sh
make -C games shoot     # シューティングゲーム
make -C games test      # 4 本の出力チェック
```

`shooter.scm` は `inkey` を使います。`a` / `d`（または左右矢印）で移動、`space`（または `z`）で射撃します。詳細は `games/shooter.md` を参照してください。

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
