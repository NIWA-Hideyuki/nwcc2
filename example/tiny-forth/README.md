# tiny-forth (nwcc2 example)

`tiny-forth` is a small Forth-like language built with nwcc2. The grammar in
`tiny-forth.n` is plain EBNF; nwcc2 generates a recursive-descent parser from it,
and the parser's actions build an execution tree (AST) that `tf_runtime.c`
interprets. It runs as an **interpreter with a REPL** — the same style as the
sibling `tiny-scheme` example.

```
./tiny-forth            # REPL: read from stdin, evaluate interactively
./tiny-forth hello.4th  # run a source file
```

## Build

```sh
cd example/tiny-forth
make          # ../../nwcc2 tiny-forth.n && g++ ... (生成: tiny-forth.c -> tiny-forth)
```

## Usage

```sh
./tiny-forth hello.4th      # run a file
./tiny-forth                # interactive REPL (Ctrl-D to exit)
```

Example session:

```forth
: square dup * ;
5 square . cr        \ 25
[ 1+2 ] . cr         \ 3
variable x
7 x ! x @ . cr       \ 7
```

The REPL keeps reading lines until a `:` definition is closed by `;`, so
multi-line word definitions can be entered directly. Runtime errors are
reported with a line number and the REPL continues with the next input.

## Language

- Values are `double` (numbers) and strings.
- Postfix words: `3 4 + .`
- Infix arithmetic in brackets: `[ 2*3 + 4*5 ] .`
- `if ... fi` / `if ... else ... fi`, `begin ... again` / `until` / `while ... repeat`,
  `do ... loop` / `+loop`, `?do`.
- Word definitions `: name ... ;`, `variable`, `constant`, `@`, `!`, `+!`.
- Strings `"..."`, `s" ..."`, `." ..."`, `type`, `.`, `emit`, `cr`, `key`.
- `rnd` pushes a pseudo-random number in `[0, 1)`.
- `clr` clears the screen (ANSI clear + cursor home).
- `( n -- ) sleep` pauses for `n` seconds; fractional values supported.
- `inkey` pushes the ASCII code (0-255) of a pressed key, or `-1` when no key is available (non-blocking).
- `flush` flushes buffered stdout (call it before `sleep` in animations so each frame is shown immediately).
- `\e` in a string becomes ESC (0x1b), for ANSI color/cursor sequences.

See `tiny-forth使用手引書.md` (user manual) and `tiny-forth仕様書.md` (spec).

## Games

`games/` には tiny-basic のアニメーション移植 3 本と、シューティングゲーム 1 本があります。

```sh
make -C games shoot     # シューティングゲーム
make -C games check     # 4 本の出力チェック
```

`shooter.4th` は `inkey` を使います。`a` / `d`（または左右矢印）で移動、`space`（または `z`）で射撃します。配列がないため敵と弾はスカラ変数で表現しています。詳細は `games/shooter.md` を参照してください。

## Test

```sh
make test         # == sh run_tests.sh
```

`run_tests.sh` runs every `tests/*.4th` through the interpreter and diffs the
output against `tests/*.expected`. All 14 tests pass, including `err_recovery`
(line-by-line error recovery) and `feats` (rnd/clr/sleep/\e).

## Files

- `tiny-forth.n`: nwcc2 grammar (EBNF rules + `</ ... />` actions that build the AST)
- `tf_runtime.c`: interpreter runtime (stack, primitives, tokenizer, AST, REPL)
- `nwcclex.c` / `nwcclex.h` / `nwcc.h` / `nwcc_rt.h`: nwcc2 runtime copies. The
  generated parser driver starts the REPL for no-argument invocations
  (`RdFp = stdin`); no local patches are needed.
- `tiny-forth使用手引書.md`: user manual (Japanese)
- `tiny-forth仕様書.md`: language spec (Japanese)
- `tiny-forth-ebnf.txt`: EBNF excerpt
- `run_tests.sh`: test runner
- `tests/`: test suite (`*.4th` / `*.expected`)
