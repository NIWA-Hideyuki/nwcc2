# tiny-forth 使用手引書

tiny-forth を「インストールして、書いて、動かす」ための手引きです。言語の完全な仕様は `tiny-forth仕様書.md` にあります。この手引書は、実際にプログラムを書くときに開くことを想定しています。

---

## 目次

- [1. tiny-forth とは](#1-tiny-forth-とは)
- [2. セットアップ](#2-セットアップ)
- [3. クイックスタート](#3-クイックスタート)
- [4. 言語の基礎](#4-言語の基礎)
- [5. 機能リファレンス](#5-機能リファレンス)
- [6. サンプル集](#6-サンプル集)
- [7. エラーのトラブルシューティング](#7-エラーのトラブルシューティング)
- [8. 既知の制限と注意点](#8-既知の制限と注意点)
- [9. テストの実行](#9-テストの実行)
- [10. ファイル構成](#10-ファイル構成)
- [11. 関連資料](#11-関連資料)

---

## 1. tiny-forth とは

tiny-forth は、nwcc2 (H.Niwa 作のコンパイラ・コンパイラ) の `.n` 文法ファイルから生成される Forth 系の小規模言語です。`tiny-basic` / `tiny-pascal` / `tiny-scheme` と同じく、`example/tiny-forth/` に配置された nwcc2 のサンプルです。

tiny-scheme と同様に **REPL つきのインタプリタ** として動作します。

```
tiny-forth.n (EBNF)  --(nwcc2)-->  パーサ  --(アクション)-->  実行ノード (AST)
                                                          --(tf_runtime.c)-->  実行結果
```

- `.n` の EBNF 規則が `</ ... />` アクションで実行ノードを組み立てます。
- データ型は **浮動小数点 (`double`)** と **文字列** の 2 つだけです。
- 算術式は `[ ... ]` で囲んで中置記法で書きます。
- 条件分岐は `if ... fi` / `if ... else ... fi` です。
- コメントは `( ... )` です。
- ワード名は大文字小文字を区別し、プリミティブは小文字で登録されます。
- 引数なしで起動すると REPL になります。ファイルを引数に取るとそのファイルを実行します。

---

## 2. セットアップ

### 2.1 必要環境

- C++ コンパイラ (`g++` 推奨)
- `make`
- このリポジトリの nwcc2 バイナリ (`../../nwcc2` が既定)

### 2.2 ビルド

```sh
cd example/tiny-forth
make
```

`make` は次の処理を行います。

```sh
../../nwcc2 tiny-forth.n          # 文法から tiny-forth.c を生成
g++ -c -g tiny-forth.c -o tiny-forth.o
g++ -c -g nwcclex.c -o nwcclex.o
g++ -c -g tf_runtime.c -o tf_runtime.o
g++ -o tiny-forth tiny-forth.o nwcclex.o tf_runtime.o
```

---

## 3. クイックスタート

### 3.1 REPL を起動する

```sh
./tiny-forth
```

```
tiny-forth  (REPL: 終わるには EOF / Ctrl-D)
ok : square dup * ;
ok 5 square . cr
25
ok 
```

- プロンプト `ok ` の後に語を入力します。
- `: ... ;` の定義は `;` で閉じるまで入力を継続します (複数行でも可)。
- 終了は Ctrl-D (EOF) です。
- 実行時エラーが出ても REPL は続行します。

### 3.2 ファイルを実行する

`hello.4th`:

```forth
( hello のテスト )
." hello, world" cr
```

```sh
./tiny-forth hello.4th
```

出力:

```
 hello, world
```

### 3.3 計算してみる

```forth
3 4 + . cr
[ 1+2 ] . cr
7 3 mod . cr
9 sqrt . cr
```

```sh
./tiny-forth calc.4th
```

出力:

```
7

3

1

3

```

- `[ ]` の外は **ポストフィックス (Forth 標準)**: `3 4 +` は 3 と 4 を積んで `+`。
- `[ ]` の中は **中置記法**: `[ 1+2 ]` は 1+2。

### 3.4 ワードを定義する

```forth
: square dup * ;
5 square . cr
```

出力:

```
25
```

---

## 4. 言語の基礎

### 4.1 スタック

tiny-forth はスタックベースです。数値はスタックに積み、ワードはスタックを操作します。

```forth
1 2 3      ( スタック: 1 2 3 )
.          ( 3 を表示 )
.          ( 2 を表示 )
.          ( 1 を表示 )
```

出力:

```
3

2

1

```

スタック効果は `( 前 -- 後 )` で表します。たとえば `dup` は `( a -- a a )` です。

### 4.2 語と空白

- 語は空白文字で区切られます。
- ワード名は大文字小文字を区別します (`DUP` と `dup` は別物)。
- プリミティブはすべて小文字で登録されています。
- ワード名に使えるのは識別子 (`[A-Za-z_][A-Za-z0-9_]*`) だけです。`: count-up` のような名前は使えません。`count_up` としてください。

### 4.3 コメント

`( ... )` はコメントです。語の間や行の途中に置けます。

### 4.4 数値

- 数値はすべて `double` (倍精度浮動小数点) です。
- 整数型はありません。`[ 10 / 3 ]` は `3.33333` になります。
- `.` の表示形式は C の `%g` に近い形式です。
- 指数表記 `1e3` は `[ ]` の中でも使えます。

---

## 5. 機能リファレンス

### 5.1 数式 `[ ... ]`

`[ ]` で囲むと、中置記法の算術式として評価され、結果が 1 つの数値としてスタックに積まれます。

```forth
[ 1+2 ] . cr
[ (1+2)*3 ] . cr
[ 2*3 + 4*5 ] . cr
[ 10 - 2 - 3 ] . cr
[ 1 < 2 ] . cr
[ 2 = 2 ] . cr
[ 1 and 1 ] . cr
[ not 0 ] . cr
```

出力:

```
3

9

26

5

1

1

1

1

```

優先順位 (高い順):

| 優先順位 | 演算子 |
|---|---|
| 1 | `+` `-` `not` (単項) |
| 2 | `*` `/` |
| 3 | `+` `-` |
| 4 | `<` `>` `<=` `>=` `=` `<>` |
| 5 | `and` |
| 6 | `or` |

変数は `@` を省略して参照できます (`x @` → `x`)。

```forth
variable a
variable b
3 a ! 4 b !
[ a + b ] . cr          ( 7 )
[ a*a + b*b ] . cr      ( 25 )
[ (a+b)*2 ] . cr        ( 14 )
```

### 5.2 スタックワード

| ワード | 効果 | 説明 |
|---|---|---|
| `dup` | `( a -- a a )` | 先頭を複製 |
| `drop` | `( a -- )` | 先頭を破棄 |
| `swap` | `( a b -- b a )` | 先頭 2 つを交換 |
| `over` | `( a b -- a b a )` | 2 番目を複製 |
| `rot` | `( a b c -- b c a )` | 先頭 3 つをローテート |
| `nip` | `( a b -- b )` | 2 番目を破棄 |
| `tuck` | `( a b -- b a b )` | 先頭を 2 番目の下へ |
| `2dup` | `( a b -- a b a b )` | 先頭 2 つを複製 |
| `2drop` | `( a b -- )` | 先頭 2 つを破棄 |
| `2swap` | `( a b c d -- c d a b )` | 先頭 2 組を交換 |
| `?dup` | `( a -- a a )` または `( 0 -- 0 )` | 0 でなければ複製 |
| `.s` | `( -- )` | スタックを `<個数> 値...` で表示 |

### 5.3 演算・比較・論理

**算術**: `+` `-` `*` `/` `negate` `abs` `min` `max` `1+` `1-` `2*` `2/` `mod` `/mod` `sqrt`

**比較**: `=` `<>` `<` `>` `<=` `>=` `0=` `0<>` `0<` `0>`

**論理・ビット**: `and` `or` `xor` `invert` `not` `lshift` `rshift`

`/mod` は `( a b -- 剰余 商 )` で、商がスタックの先頭に来ます。

```forth
7 3 /mod . . cr     ( 2 と 1 )
```

### 5.4 制御構文

#### if / else / fi

```forth
1 if ." yes" fi cr
0 if ." yes" else ." no" fi cr
```

出力:

```
 yes
 no
```

`if` はスタックから 1 つ値を取り、0 でなければ直後の節を実行します。終端は `fi`。入れ子もできます。

#### begin / again / until / while / repeat

| 構文 | 効果 |
|---|---|
| `begin ... again` | 無限ループ |
| `begin ... until` | スタックの値が 0 でないまで繰り返す |
| `begin ... while ... repeat` | スタックの値が 0 でない間、while と repeat の間を実行 |

```forth
: t 0 begin 1 + dup 3 >= until dup . ;
t cr
: u 0 begin dup 4 < while 1 + repeat . ;
u cr
```

出力:

```
3

4

```

`begin ... again` は `exit` で抜けます。

#### do / ?do / loop / +loop

`do` は `( limit index -- )` を取り、index を 1 ずつ増やして limit に達するまで繰り返します。

```forth
5 0 do i . loop cr
10 0 do i . 2 +loop cr
5 5 ?do i . loop cr
: l 5 0 do i 3 = if leave fi i . loop ;
l cr
```

出力:

```
0
1
2
3
4

0
2
4
6
8


0
1
2

```

ループカウンタは `i` (内側) と `j` (外側) で参照できます。`leave` で抜けられます。

#### exit / recurse

- `exit` — 実行中のワードを即座に終了します。
- `recurse` — 実行中のワードを再帰呼び出しします。

```forth
: fib dup 2 < if exit fi dup 1 - recurse swap 2 - recurse + ;
10 fib . cr
```

出力:

```
55
```

### 5.5 ワード定義

```forth
: name ... ;
```

- 定義されたワードはそれ以降で呼び出せます (REPL でも同じ)。
- 再帰は `recurse` で行います。
- `variable` / `constant` はグローバルで、ワード定義の外に書きます。

### 5.6 変数・定数・メモリ

| 構文 | 説明 |
|---|---|
| `variable name` | `double` の変数を宣言 (0 初期化) |
| `constant name` | スタックから値を取り、定数を定義 |
| `name @` | 変数の値をスタックに積む |
| `name !` | スタックから値を取り、変数に格納 |
| `name +!` | 変数にスタックの値を加算 |

```forth
variable x
5 x !
x @ . cr
3 x +! x @ . cr
7 x !
[ x ] . cr
42 constant c
c . cr
2 3 * constant d
d . cr
```

出力:

```
5

8

7

42

6

```

### 5.7 文字列

| 構文 | 効果 |
|---|---|
| `"..."` | 文字列リテラル (スタックに積む) |
| `s" ..."` | 実行時文字列リテラル |
| `." ..."` | 文字列を即座に出力 |
| `type` | 文字列を出力 |

エスケープは `\n` `\t` `\r` `\\` `\"` が使えます。

```forth
." hello" cr
s" world" type cr
." a\nb" cr
." tab:\tend" cr
```

出力:

```
 hello
 world
 a
b
 tab:	end
```

### 5.8 入出力

| ワード | 効果 | 説明 |
|---|---|---|
| `.` | `( a -- )` | 数値を 1 行表示 |
| `emit` | `( c -- )` | 数値を 1 文字として出力 |
| `cr` | `( -- )` | 改行 |
| `space` | `( -- )` | 空白 1 文字 |
| `spaces` | `( n -- )` | 空白を n 個 |
| `type` | `( str -- )` | 文字列を出力 |
| `flush` | `( -- )` | 出力を即座に表示（`sleep` の前などに使う） |
| `key` | `( -- c )` | 標準入力から 1 文字読む |
| `key?` | `( -- flag )` | 入力があれば 1 |
| `inkey` | `( -- c )` | 非ブロックのキー入力。ASCII コード (0〜255)、キーがなければ -1 |
| `.s` | `( -- )` | スタックを表示 |

---

## 6. サンプル集

### 6.1 階乗 (再帰)

```forth
: fact dup 1 > if dup 1 - recurse * fi ;
6 fact . cr
10 fact . cr
```

出力:

```
720

3628800

```

### 6.2 フィボッチ (再帰)

```forth
: fib
  dup 2 < if exit fi
  dup 1 - recurse
  swap 2 - recurse
  +
;
10 fib . cr
20 fib . cr
```

出力:

```
55

6765

```

### 6.3 最大公約数 (再帰)

```forth
: gcd dup 0 = if drop exit fi swap over mod recurse ;
48 18 gcd . cr
```

出力:

```
6
```

### 6.4 変数と数式

```forth
variable n
variable acc
: fact-iter
  1 acc !
  begin
    n @ 0 >
  while
    n @ acc @ * acc !
    n @ 1 - n !
  repeat
;
5 n ! fact-iter acc @ . cr
[ 1+2 ] . cr
[ 2*3 + 4*5 ] . cr
." hello, world" cr
```

出力:

```
120

3

26

 hello, world
```

### 6.5 条件分岐とループのまとめ

```forth
: abs dup 0 < if negate fi ;
: sign dup 0 > if 1 exit fi dup 0 < if -1 exit fi 0 ;
: count_up 5 0 do i . loop cr ;
count_up
0 5 - sign . cr
0 5 - abs . cr
```

出力:

```
0
1
2
3
4

-1

5

```

---

## 7. エラーのトラブルシューティング

### 7.1 実行時エラー

エラーは行番号つきで報告され、**その行の残りを読み飛ばして続行**します
(ファイル実行でも REPL でも同じです)。

```
# 2 : error... undefined word: undefined-word
# 4 : error... stack underflow
```

| エラー | 原因 |
|---|---|
| `undefined word: xxx` | 未定義のワード (ハイフン等を含む語) を使った |
| `stack underflow` | スタックが空のときに pop した |
| `division by zero` | 0 で割った |
| `not a number on stack` | 数値を期待するところに文字列/変数があった |
| `not a variable` | `@` / `!` の対象が変数ではなかった |
| `undefined variable: xxx` | `[ ]` の中で宣言されていない変数を使った |
| `word name expected` | `:` の直後にワード名がない |

`err_recovery.4th` の例:

```forth
( エラー復帰のテスト: エラー後も行単位で継続する )
undefined-word
1 . cr
1 2 + drop drop drop
7 . cr
```

出力:

```
# 2 : error... undefined word: undefined-word
# 4 : error... stack underflow
1

7
```

### 7.2 文法エラー

`[ ]` の閉じ忘れ、`if` の `fi` 忘れなどはパーサが報告します。

---

## 8. 既知の制限と注意点

- データ型は `double` と文字列のみ。整数型・配列型はありません。
- `[ ]` の外では `+ - * /` はポストフィックス、中では中置演算子です。
- ワード名は識別子 (`[A-Za-z_][A-Za-z0-9_]*`) に限られます。
- プリミティブは小文字。大文字小文字を区別します。
- `if` の終端は `fi` です (`then` は使えません)。
- `do` は `( limit index -- )` の順でスタックから取ります (`5 0 do` が 0..4)。
- `do ... loop` は **後判定 (do-while)** です。
- 深い再帰は末尾呼び出し最適化をしないため、C のスタックを消費します。
- 文字列リテラル 1 つは 4096 バイトまでです。
- `key?` は常に 1 を返します (入力待ちはしません)。非ブロック判定には `inkey` を使ってください (キーなしは -1)。
- `here` / `allot` / `cells` / `cell+` / `fill` / `erase` は実装されていません。
- REPL は `:` の定義が `;` で閉じるまで入力を継続します。`if` / `begin` / `do` の
  複数行入力は 1 行で書くか、ファイルで実行してください。

---

## 9. テストの実行

```sh
cd example/tiny-forth
make test
```

`run_tests.sh` が次の処理を繰り返します。

```sh
./tiny-forth tests/$base.4th > tests/$base.out 2>&1
diff tests/$base.expected tests/$base.out
```

`err_recovery` もインタプリタでは行単位復帰が有効なので照合対象です。

テストファイルを追加するには `tests/xxx.4th` と `tests/xxx.expected` を置くだけです。

---

## 10. ファイル構成

```
example/tiny-forth/
├── tiny-forth.n          # nwcc2 文法 (EBNF + AST 構築アクション)
├── tiny-forth.c          # nwcc2 が生成したパーサ
├── tiny-forth            # インタプリタの実行バイナリ
├── tf_runtime.c          # 解釈ランタイム (スタック/プリミティブ/REPL)
├── tf_runtime.h          # ランタイムの宣言
├── nwcclex.c             # nwcc2 ランタイム (生成コードのドライバが REPL を起動)
├── nwcclex.h
├── nwcc.h
├── nwcc_rt.h             # 再利用ランタイムのコピー
├── Makefile              # ビルドとテスト
├── run_tests.sh          # テストスクリプト
├── README.md             # ビルド/使い方の要約
├── tiny-forth使用手引書.md # この文書
├── tiny-forth仕様書.md    # 言語の詳細仕様
├── tiny-forth-ebnf.txt    # EBNF の抜粋
├── hello.4th, fib.4th     # サンプル
├── games/                # ゲームとドキュメント
└── tests/                # テストスイート (*.4th / *.expected)
```

---

## 11. 関連資料

- `tiny-forth仕様書.md` — 言語の完全な仕様 (データ型、ワード一覧、実装ノート)
- `tiny-forth-ebnf.txt` — EBNF の抜粋
- `README.md` — ビルド/使い方の要約
- 兄弟サンプル: `example/tiny-basic`, `example/tiny-pascal`, `example/tiny-scheme`
