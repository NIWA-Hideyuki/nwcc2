# tiny-forth 仕様書

## 1. 概要

`tiny-forth` は nwcc2 で生成される Forth 系の小規模言語です。`example/tiny-forth/` に配置され、`tiny-basic` / `tiny-pascal` / `tiny-scheme` と同様に、nwcc2 の `.n` 文法ファイルからパーサを生成し、手書きの実行ランタイムと組み合わせる例です。

標準 Forth の構文をベースにしつつ、次の独自要素を持ちます。

- データ型は浮動小数点（C の `double` 精度）と文字列の 2 つ
- 算術式は `[ ... ]` で囲み、中置記法（`[ a+b - c/10.22 ]`）で書く
- 条件分岐は `if ... fi` / `if ... else ... fi` で、終端に `fi` を使う
- ワード名は大文字小文字を区別する
- その他（ワード定義、スタック操作、ループ、入出力）は標準 Forth の構文に従う

### 1.1 ビルドと実行（インタプリタ + REPL）

tiny-forth は tiny-scheme と同じ方式のインタプリタです。`tiny-forth.n` の EBNF 規則から nwcc2 が再帰下降パーサを生成し、その `</ ... />` アクションが実行ノード (AST) を組み立て、`tf_runtime.c` がツリー走査で実行します。

```sh
cd example/tiny-forth
../../nwcc2 tiny-forth.n          # 入力: tiny-forth.n（*.4th ではない）
g++ -c -g tiny-forth.c -o tiny-forth.o
g++ -c -g nwcclex.c -o nwcclex.o
g++ -c -g tf_runtime.c -o tf_runtime.o
g++ -o tiny-forth tiny-forth.o nwcclex.o tf_runtime.o
./tiny-forth                     # REPL (引数なし)
./tiny-forth hello.4th           # ファイル実行
```

`tf_runtime.c` はスタック、プリミティブ、トークナイザ、AST、REPL を提供します。生成コードは `tf_runtime.h` を include し、`tf_runtime.c` は別途コンパイルしてリンクします。

この文書は実装に基づく設計仕様です。

## 2. ディレクトリ構成とビルド

```
example/tiny-forth/
├── tiny-forth.n          # nwcc2 文法ファイル
├── tf_runtime.c          # ランタイム（スタック・辞書・プリミティブ）
├── tf_runtime.h          # ランタイムの宣言
├── nwcclex.c             # nwcc2 生成ランタイム
├── nwcclex.h
├── nwcc.h
├── nwcc_rt.h
├── Makefile
├── run_tests.sh          # テストスクリプト
├── README.md             # ビルド・使い方の要約
├── tiny-forth仕様書.md    # 本ファイル
├── tiny-forth使用手引書.md # ユーザーマニュアル
├── tiny-forth-ebnf.txt   # EBNF の抜粋
├── hello.4th              # サンプル
├── fib.4th
├── games/                # ゲームとドキュメント
└── tests/                # テストスイート
    ├── *.4th
    └── *.expected
```

### 2.1 ビルド

```
cd example/tiny-forth
make
```

手動でビルドする場合は:

```
../../nwcc2 tiny-forth.n
g++ -c -g tiny-forth.c -o tiny-forth.o
g++ -c -g nwcclex.c -o nwcclex.o
g++ -c -g tf_runtime.c -o tf_runtime.o
g++ -o tiny-forth tiny-forth.o nwcclex.o tf_runtime.o
```

### 2.2 実行

```
./tiny-forth                # REPL (引数なし)
./tiny-forth input.4th      # ファイル実行
```

- 引数なしで起動すると、標準入力から対話的に実行する REPL になります。
- ファイルを引数に取ると、その `.4th` ファイルを実行します。
- `Suffix 4th;` のため、入力は `.4th` です。出力ファイルは作りません。

## 3. 言語の基本

### 3.0 全体文法（EBNF）

tiny-forth の構文を EBNF で表す。語は空白類文字で区切られ、`( ... )` は任意の位置に置けるコメント。

> 実装との対応: `tiny-forth.n` の EBNF 規則はこの通りですが、C の識別子にハイフンが使えないため、規則名は `word-definition` → `word_definition` のようにアンダースコアで書きます。各規則は `</ ... />` アクションで AST ノードを組み立てます（§6.1 / §6.4）。

#### 3.0.1 プログラムとユニット

```
program         = { unit } ;

unit            = word-definition
                | declaration
                | expression
                | invocation ;

word-definition = ":" word-name { token } ";" ;

declaration     = "variable" word-name
                | "constant" word-name ;

expression      = "[" arithmetic-expression "]" ;

invocation      = token ;

token           = word-name
                | number-literal
                | string-literal
                | expression
                | if-statement
                | begin-block
                | do-loop ;
```

- `word-definition` は `:` で始まり `;` で終わる。本体はトークン列として辞書に蓄積され、実行時に解釈される。
- `declaration` はグローバルな変数・定数を宣言する。
- `expression` は `[ ]` で囲んだ中置記法の算術式。評価結果が 1 つの数値としてスタックに積まれる。
- `invocation` はそれ以外のトークン全般（ワード名、数値・文字列リテラル、制御ワード）を指す。

#### 3.0.2 トークン

```
word-name       = identifier | symbol-word ;
identifier      = letter { letter | digit | "_" } ;
symbol-word     = ( "+" | "-" | "*" | "/" | "<" | ">" | "=" | "@" | "!" | "." )
                | ( "<>" | "<=" | ">=" | "+!" | "1+" | "1-" | "2*" | "2/" )
                | ( "?do" | "?dup" | ".s" | "/mod" | "[" | "]" | ":" | ";" ) ;

number-literal  = [ sign ] digits [ "." [ digits ] ]
                  [ ( "e" | "E" ) [ sign ] digits ] ;
sign            = "+" | "-" ;
digits          = digit { digit } ;

string-literal  = '"' { string-char } '"'
                | "s\"" { string-char } '"'
                | ".\"" { string-char } '"' ;
string-char     = 任意の文字（ '"' と '\' を除く ）
                | "\" ( "n" | "t" | "r" | "\" | """ ) ;
```

#### 3.0.3 制御構文

制御構造はワードの並びとして記述し、入れ子は各構文のキーワードで構造的に完結する。

```
if-statement    = "if" { token } [ "else" { token } ] "fi" ;
begin-block     = "begin" { token }
                  ( "again"
                  | "until"
                  | "while" { token } "repeat" ) ;
do-loop         = ( "do" | "?do" ) { token } ( "loop" | "+loop" ) ;
```

#### 3.0.4 算術式

```
arithmetic-expression = logic-or ;

logic-or        = logic-and { "or" logic-and } ;
logic-and       = comparison { "and" comparison } ;
comparison      = additive [ compare-operator additive ] ;
compare-operator= "<" | ">" | "<=" | ">=" | "=" | "<>" ;
additive        = term { ( "+" | "-" ) term } ;
term            = unary { ( "*" | "/" ) unary } ;
unary           = [ "+" | "-" | "not" ] primary ;
primary         = number-literal
                | variable-name
                | "(" arithmetic-expression ")" ;
```

- 優先順位は §3.4 の表のとおり（`logic-or` が最も低く、`unary` が最も高い）。
- 式の中では変数は `@` を省略した変数名だけで参照できる。
- `[ ]` の外では同じ演算子をポストフィックスワードとして使える。

### 3.1 データ型

| 型 | 説明 |
|----|------|
| 数値 | 倍精度浮動小数点（C の `double` と同じ精度・範囲） |
| 文字列 | 可変長（最大 4096 バイト）。スタック上では 1 つの値として保持 |

整数は持たず、数値はすべて `double` です。整数演算は 2^53 までの精度で正しく行えます。

真偽値は C と同様に、`0` が偽、`0` 以外が真です。

### 3.2 語と空白

- 語（ワード）は空白文字で区切られます。
- 語の種類: 識別子（`[A-Za-z_][A-Za-z0-9_]*`）と記号（`+ - * / . < > = @ !` など）。
- ワード名は大文字小文字を区別します。`DUP` と `dup` は別のワードです（nwcc2 の `COMP` の挙動に合わせる）。
- プリミティブワードはすべて小文字で登録します。

### 3.3 コメント

- `( ... )` — 丸括弧で囲んだコメント。Forth 標準のコメントで、行の途中に置けます。
- ブロックコメントのネストはできません。

```
( これはコメント )
: square dup * ;   ( 定義直後のコメント )
```

### 3.4 数式 `[ ... ]`

算術式は `[ ]` で囲んで書きます。式の中は中置記法で、C 言語と同じ演算子・優先順位を使います。

```
[ 1+2 ]            → 3 をスタックに積む
[ a+b - c/10.22 ]  → (a+b) - (c/10.22) を積む
[ (1+2)*3 ]        → 9 を積む
[ x*x + y*y ]      → x²+y² を積む
```

- オペランドは数値リテラルと変数名（`variable` で宣言した `double` 変数）です。
- 式の評価結果は 1 つの数値としてスタックに積まれます。
- 変数は `x @` を省略して `x` と書けます（`[ ]` の外では従来どおり `x @`）。

数値リテラル:

| 例 | 値 |
|----|-----|
| `42` | 42 |
| `3.14159` | 3.14159 |
| `1e3` | 1000 |
| `-2.5e-3` | -0.0025 |

演算子と優先順位（高い順）:

| 優先順位 | 演算子 | 意味 |
|----------|--------|------|
| 1 | `+` `-` `not`（単項） | 単項プラス/マイナス/論理否定 |
| 2 | `*` `/` | 乗算・除算 |
| 3 | `+` `-` | 加算・減算 |
| 4 | `<` `>` `<=` `>=` `=` `<>` | 比較（結果は 1/0） |
| 5 | `and` | 論理積 |
| 6 | `or` | 論理和 |

括弧 `( )` でくくって優先順位を変えられます。

なお、`[ ]` の外では、標準 Forth のポストフィックスワード `+ - * /` もそのまま使えます。

```
3 4 + .        ( 標準 Forth の書き方 )
[ 3+4 ] .      ( tiny-forth の数式 )
```

### 3.5 スタックワード

標準 Forth のスタック操作ワードをポストフィックスで使えます。スタック効果は `( before -- after )` で表します。

| ワード | 効果 | 説明 |
|--------|------|------|
| `dup` | `( a -- a a )` | 先頭を複製 |
| `drop` | `( a -- )` | 先頭を破棄 |
| `swap` | `( a b -- b a )` | 先頭 2 つを交換 |
| `over` | `( a b -- a b a )` | 2 番目を複製して先頭へ |
| `rot` | `( a b c -- b c a )` | 先頭 3 つをローテート |
| `nip` | `( a b -- b )` | 2 番目を破棄 |
| `tuck` | `( a b -- b a b )` | 先頭を 2 番目の下へ |
| `2dup` | `( a b -- a b a b )` | 先頭 2 つを複製 |
| `2drop` | `( a b -- )` | 先頭 2 つを破棄 |
| `2swap` | `( a b c d -- c d a b )` | 先頭 2 組を交換 |
| `?dup` | `( a -- a a )` または `( 0 -- 0 )` | 0 でなければ複製 |
| `.s` | `( -- )` | スタックを `<個数> 値...` の形式で表示 |

### 3.6 制御構文

#### 3.6.1 条件分岐

```
if ... fi
if ... else ... fi
```

- `if` はスタックから 1 つ値を取り出し、`0` でなければ直後の節を実行します。
- `fi` が終端です（Forth 標準の `then` は使いません）。
- `else` は省略可能です。
- 入れ子は自由にできます。

```
: abs
  dup 0 < if
    negate
  fi
;

: sign
  dup 0 > if 1 exit fi
  dup 0 < if -1 exit fi
  0
;
```

#### 3.6.2 ループ

| 構文 | 効果 |
|------|------|
| `begin ... again` | 無限ループ |
| `begin ... until` | スタックの値が 0 でないまで繰り返す |
| `begin ... while ... repeat` | スタックの値が 0 でない間、while と repeat の間を実行 |
| `do ... loop` | `( limit index -- )` を取り、index を 1 ずつ増やし limit に達するまで繰り返す |
| `do ... +loop` | `( limit index -- )` と増分 `( n -- )` を取り、index に n を足す |
| `?do ... loop` | limit = index なら実行しない |

ループカウンタは `i`（インデックス）、`j`（外側ループのインデックス）で参照できます。`leave` でループから抜けられます。

```
: count-up
  5 0 do
    i . space
  loop
;
count-up        ( 0 1 2 3 4 )
```

#### 3.6.3 その他の制御

- `exit` — 実行中のワードを即座に終了します。
- `recurse` — 実行中のワードを再帰呼び出しします。

### 3.7 ワード定義

```
: name ... ;
```

- `:` の後にワード名を置き、`;` で終わります。
- 定義されたワードはそれ以降の行で呼び出せます。
- 再帰は `recurse` で行います。

```
: square dup * ;
: cube   dup square * ;
: fact
  dup 1 > if
    dup 1 - recurse *
  fi
;
```

`noname` や遅延バインディングはサポートしません。

### 3.8 変数・定数

| 構文 | 説明 |
|------|------|
| `variable name` | `double` の変数 `name` を宣言（0 で初期化） |
| `constant name` | スタックから値を取り、定数 `name` を定義 |
| `name @` | 変数の値をスタックに積む |
| `name !` | スタックから値を取り、変数に格納 |
| `name +!` | 変数にスタックの値を加算 |

```
variable x
5 x !
x @ .           ( 5 )
[ x ] .         ( 5 )  ← 数式の中では @ 省略
```

`variable` / `constant` はグローバルで、ワード定義の外に書きます。

### 3.9 文字列

- `"..."` — 文字列リテラル。スタックに 1 つの値として積みます。
- `s" ..."` — 実行時の文字列リテラル（ANS Forth 互換）。
- `." ..."` — 文字列を即座に出力します。
- エスケープ: `\n` `\t` `\r` `\\` `\"`。

```
." hello, world" cr
s" abc" type cr
```

### 3.10 入出力

| ワード | 効果 | 説明 |
|--------|------|------|
| `.` | `( a -- )` | 数値を 1 行表示（`%g` 形式） |
| `emit` | `( c -- )` | 数値を 1 文字として出力 |
| `cr` | `( -- )` | 改行 |
| `space` | `( -- )` | 空白 1 文字 |
| `spaces` | `( n -- )` | 空白を n 個 |
| `type` | `( str -- )` | 文字列を出力 |
| `flush` | `( -- )` | 出力バッファをフラッシュ（`sleep` の前に呼ぶ） |
| `key` | `( -- c )` | 標準入力から 1 文字読む |
| `key?` | `( -- flag )` | 常に 1 を返す (入力待ちはしない。非ブロック判定には `inkey` を使う) |
| `inkey` | `( -- c )` | 非ブロックのキー入力。ASCII コード (0〜255)、キーがなければ -1 |

```
: stars
  0 do [ i ] 46 emit loop cr   ( 0..i を . で表示 )
;
```

## 4. ワード一覧

### 4.1 算術・数値

| ワード | 効果 | 説明 |
|--------|------|------|
| `+` `-` `*` `/` | `( a b -- a+b )` | 四則演算 |
| `negate` | `( a -- -a )` | 符号反転 |
| `abs` | `( a -- \|a\| )` | 絶対値 |
| `min` / `max` | `( a b -- min/max )` | 最小・最大 |
| `1+` / `1-` | `( a -- a±1 )` | インクリメント/デクリメント |
| `2*` / `2/` | `( a -- 2a )` | 2 倍 / 2 割る |
| `mod` | `( a b -- a mod b )` | 剰余 |
| `/mod` | `( a b -- 剰余 商 )` | 商と剰余 |
| `sqrt` | `( a -- √a )` | 平方根 |

### 4.2 比較

| ワード | 効果 | 説明 |
|--------|------|------|
| `=` `<>` | `( a b -- flag )` | 等しい / 等しくない |
| `<` `>` `<=` `>=` | `( a b -- flag )` | 大小比較 |
| `0=` `0<>` `0<` `0>` | `( a -- flag )` | 0 との比較 |

### 4.3 論理・ビット

| ワード | 効果 | 説明 |
|--------|------|------|
| `and` / `or` / `xor` | `( a b -- a∧b )` | ビット単位の論理演算 |
| `invert` / `not` | `( a -- ~a )` | ビット反転 (`not` は `invert` の別名) |
| `lshift` / `rshift` | `( a n -- a<<n )` | シフト |

### 4.4 変数アクセス

変数の読み書きは `name @` / `name !` / `name +!` を使います（3.8 節参照）。`here` / `allot` / `cells` / `cell+` / `fill` / `erase` といった Forth のメモリ確保ワードは実装されていません。

### 4.5 制御・定義

| ワード | 説明 |
|--------|------|
| `if` `else` `fi` | 条件分岐 |
| `begin` `again` `until` `while` `repeat` | 不定ループ |
| `do` `?do` `loop` `+loop` `leave` | 計数ループ |
| `i` `j` | ループカウンタ |
| `exit` | ワードの終了 |
| `recurse` | 再帰呼び出し |
| `:` `;` | ワード定義 |

### 4.6 文字列・入出力

| ワード | 効果 | 説明 |
|--------|------|------|
| `"..."` | `( -- addr len )` | 文字列リテラル |
| `s"` | `( -- addr len )` | 実行時文字列リテラル |
| `."` | `( -- )` | 即座に文字列を出力 |
| `.` `emit` `cr` `space` `spaces` `type` `flush` | — | 出力 |
| `key` `key?` `inkey` | — | 入力 |

## 5. サンプル

### 5.1 hello.4th

```
( tiny-forth の hello world )
." hello, world" cr
```

```
$ ./tiny-forth hello.4th
 hello, world
```

### 5.2 階乗と数式

```
variable n
variable acc

: fact
  1 acc !
  begin
    n @ 0 >
  while
    n @ acc @ * acc !
    n @ 1 - n !
  repeat
;

5 n ! fact acc @ . cr       ( 120 )

variable a
variable b
3 a !  4 b !
[ a + b ] . cr              ( 7 )
[ a*a + b*b ] . cr          ( 25 )
[ (a+b)*2 ] . cr            ( 14 )
```

### 5.3 フィボナッチ（再帰）

```
: fib
  dup 2 < if exit fi
  dup 1 - recurse
  swap 2 - recurse
  +
;
10 fib . cr        ( 55 )
```

### 5.4 条件分岐とループ

```
: abs
  dup 0 < if negate fi
;

: sign
  dup 0 > if 1 exit fi
  dup 0 < if -1 exit fi
  0
;

: table
  1 1 do
    i 3 spaces
    i 10 * . cr
  loop
;

table
sign swap . cr
abs 0 < if ." negative" else ." nonnegative" fi cr
```

## 6. 実装ノート（nwcc2）

### 6.1 ファイル構成

`tiny-forth.n` は、先頭アクション（`tf_runtime.c` の include とプロトタイプ）と、§3.0 の EBNF に対応する生成パーサからなります。EBNF の各規則は `</ ... />` アクションで **実行ノード (AST)** を組み立てます。

実行は 2 段階です。

1. **構築**: `Main` → `TfMain()` → `program()` → `unit()` → 各規則が、トークン列から AST (`TfNode`) を組み立てます。`[ ... ]` の中は演算子を 1 文字単位に分割し、式は `TfExpr` になります。
2. **実行**: `tf_exec_root()` が AST をツリー走査し、スタックに作用します。

`tf_runtime.c` はスタック、プリミティブ、トークナイザ、AST、REPL を提供します。

### 6.2 ビルドと実行

```sh
cd example/tiny-forth
../../nwcc2 tiny-forth.n          # 入力: tiny-forth.n（*.4th ではない）
g++ -c -g tiny-forth.c -o tiny-forth.o
g++ -c -g nwcclex.c -o nwcclex.o
g++ -c -g tf_runtime.c -o tf_runtime.o
g++ -o tiny-forth tiny-forth.o nwcclex.o tf_runtime.o
./tiny-forth                     # REPL
./tiny-forth input.4th           # ファイル実行
```

`Suffix 4th;` のため、入力は `.4th` です。出力ファイルは作りません。

### 6.3 テスト

```sh
make test
```

`run_tests.sh` はインタプリタで各テストを実行します:

```sh
./tiny-forth tests/$base.4th > tests/$base.out 2>&1
diff tests/$base.expected tests/$base.out
```

`err_recovery` も行単位復帰が有効なので照合対象です (14/14 パス)。

### 6.4 ノードとアクション

`simple_token` / `expression` / `if_statement` / `begin_block` / `do_loop` の各規則が `TfNode` を組み立て、`tf_list_add()` で現在のリストに追加します。

- `simple_token` → `NK_WORD` (プリミティブ/変数/数値/文字列/ユーザワード)
- `expression` → `NK_EXPR` (`TfExpr` を評価して push)
- `if_statement` → `NK_IF` (`kids` = then、`kids2` = else)
- `begin_block` → `NK_BEGIN` (`mode` = again/until/while)
- `do_loop` → `NK_DO` (`mode` = do/?do × loop/+loop)
- `variable` / `constant` → `NK_VAR` / `NK_CONST`
- `word_definition` → `TfBeginWord()` / `TfEndWord()` でリストを辞書に登録

### 6.5 数式パーサ

`[ ]` 内の式は、EBNF の `arithmetic_expression` → `logic_or` → `logic_and` → `comparison` → `additive` → `term` → `unary` → `primary` 各規則が再帰下降でパースし、`TfExpr` を組み立てます。`or` / `and` / `not` は論理演算、比較は `OP_*` に変換されます。

## 7. 制限・注意

- 数値はすべて `double` です。有理数・複素数・多倍長整数はありません。
- 整数の精度は 2^53（約 9 × 10^15）までです。
- 文字列長は 4096 バイトまでです。
- エラー発生時は行番号付きで報告し、その行の残りを読み飛ばして続行します。
- 末尾呼び出し最適化は行いません。深い再帰はスタックオーバーフローします。
- 浮動小数点の表示は C の `%g` 形式です。
- `if` の終端は `fi` です（Forth 標準の `then` は使えません）。
- ワード名は大文字小文字を区別します。
- `[ ]` の外のポストフィックスワードと `[ ]` の中置演算子は、同じ記号（`+ - * /`）が両方に現れます。

## 8. 配布物

- `tiny-forth.n`: nwcc2 文法ファイル (EBNF + AST 構築アクション)
- `tf_runtime.c`: 解釈ランタイム（スタック・プリミティブ・トークナイザ・REPL）
- `nwcclex.c`, `nwcclex.h`, `nwcc.h`, `nwcc_rt.h`: nwcc2 生成ランタイム (ローカル変更なし)
- `hello.4th`, `fib.4th`: サンプル
- `tests/*.4th`, `tests/*.expected`: テストスイート
- `run_tests.sh`: テスト実行スクリプト
- `Makefile`: ビルド・テスト
- `tiny-forth使用手引書.md`: 使用手引書
- `tiny-forth-ebnf.txt`: EBNF の抜粋
- `tiny-forth仕様書.md`: 本ファイル

## 9. テスト

`make test`（`./run_tests.sh`）で `tests/` 以下のテストを実行します。

```
cd example/tiny-forth
make test
```

- `tests/*.4th` を `./tiny-forth` で実行し、標準出力と標準エラーを
  `tests/*.expected` と照合します。
- ランタイムエラー（`# 行 : error...`）の出力も照合対象です。
- テストを追加するには `tests/xxx.4th` と `tests/xxx.expected` を置くだけでよいです。

| ファイル | 内容 |
|----------|------|
| `hello.4th` | 文字列の出力 |
| `expr.4th` | 数式 `[ ]`、変数を含む式、比較・論理 |
| `stack.4th` | スタックワード（`dup` `swap` `rot` `tuck` `2swap` など） |
| `control.4th` | `if/fi`、`if/else/fi`、`begin/until`、`begin/while/repeat`、`exit` |
| `loop.4th` | `do/loop`、`+loop`、`?do`、`i`/`j`、`leave`、ネスト |
| `word.4th` | ワード定義、再帰、`fact`/`fib`/`gcd` |
| `var.4th` | `variable`、`constant`、`@`、`!`、`+!` |
| `str.4th` | 文字列リテラル、`type`、エスケープ |
| `arith.4th` | 算術・比較・論理 |
| `comment.4th` | `( ... )` コメント |
| `misc.4th` | ワード名の大小、`spaces`、`emit`、`.s`、`/mod` |
| `err_recovery.4th` | エラー時に行をスキップして継続すること（`err_` で始まるテストはエラーも照合） |
| `feats.4th` | `rnd` / `clr` / `sleep` / `\e` の動作確認 |
| `inkey.4th` | 非ブロックキー入力（キーがなければ -1） |
