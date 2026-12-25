# tiny-basic 使用手引書

tiny-basic を「ビルドして、書いて、実行する」ための手引きです。言語の完全な文法は `tiny-basic.md`、実装の詳細は `README.md` を参照してください。ここでは実際に書くときに必要な手順と出力例をまとめます。

---

## 目次

- [1. tiny-basic とは](#1-tiny-basic-とは)
- [2. セットアップ](#2-セットアップ)
- [3. クイックスタート](#3-クイックスタート)
- [4. 言語の基礎](#4-言語の基礎)
- [5. 機能リファレンス](#5-機能リファレンス)
- [6. サンプル集](#6-サンプル集)
- [7. エラーのトラブルシューティング](#7-エラーのトラブルシューティング)
- [8. 既知の制限と注意点](#8-既知の制限と注意点)
- [9. 動作確認](#9-動作確認)
- [10. ファイル構成](#10-ファイル構成)
- [11. 関連資料](#11-関連資料)

---

## 1. tiny-basic とは

tiny-basic は、nwcc2 (コンパイラ・コンパイラ) の `.n` 文法から生成される BASIC 系の小規模言語です。`tiny-forth` と同じ方式で、EBNF 規則のアクションが実行ノード (AST) を組み立て、`basic_runtime.c` が解釈実行します。

```
tiny-basic.n (EBNF)  --(nwcc2)-->  再帰下降パーサ  --(アクション)-->  AST
                                                       --(basic_runtime.c)-->  実行結果
```

- ファイルを引数に渡すとその `.bas` を実行します。
- 引数なしで起動すると REPL になります (終了は EOF / Ctrl-D)。
- 行番号は不要で、文は改行で区切ります。
- データ型は **倍精度数 (`double`)** と **文字列** の 2 つです。式は動的型です。
- 制御構文は `if ... end if` / `while ... wend` / `for ... next` です。`GOTO` はありません。
- キーワードは大文字・小文字を区別しません（表記は小文字を推奨します）。
- 実行時エラーは行単位で復帰し、その後の行を実行し続けます。

---

## 2. セットアップ

### 2.1 必要環境

- C++ コンパイラ (`g++` 推奨)
- `make`
- リポジトリの nwcc2 バイナリ (Makefile の既定は `../../nwcc2`)

### 2.2 ビルド

```sh
cd example/tiny-basic
make
```

`make` は次の処理を行います。

```sh
../../nwcc2 tiny-basic.n           # tiny-basic.c を生成
g++ -c -g tiny-basic.c -o tiny-basic.o
g++ -c -g nwcclex.c -o nwcclex.o
g++ -c -g basic_runtime.c -o basic_runtime.o
g++ -o tiny-basic tiny-basic.o nwcclex.o basic_runtime.o
```

### 2.3 実行形式

```sh
./tiny-basic program.bas    # ファイル実行
./tiny-basic                # REPL
```

`Suffix bas;` (出力サフィックスなし) なので、実行時に `.c` やその他の出力ファイルは作られません。

---

## 3. クイックスタート

### 3.1 いちばん小さいプログラム

次の内容で `hello.bas` を作成します:

```basic
print "Hello, world"
end
```

```sh
./tiny-basic hello.bas
```

出力:

```text
Hello, world
```

### 3.2 計算式

`calc.bas`:

```basic
print 2 + 3 * 4
end
```

出力:

```text
14
```

### 3.3 REPL

```sh
./tiny-basic
```

以下は実際の入力と出力です (末尾の空行は Ctrl-D による終了時に表示されます)。

```text
tiny-basic  (REPL: 終わるには EOF / Ctrl-D)
> let a = 2
> print a + 3
5
> for i = 1 to 3
> print i
> next i
1
2
3
>
```

- `if ... end if`、`while ... wend`、`for ... next` は閉じるまで入力を継続し、完成した時点でまとめて実行されます。
- 終了は Ctrl-D (EOF) です。

### 3.4 変数を使う

`var.bas`:

```basic
let a = 2
print a + 3
end
```

出力:

```text
5
```

---

## 4. 言語の基礎

### 4.1 文と空白

- プログラムは文の列です。行番号は書かず、改行で区切ります。
- トークナイザは空白・タブ・改行を読み飛ばすため、構文上は必ずしも 1 行 1 文である必要はありません (可読性のため 1 行 1 文を推奨します)。
- 予約語は大文字・小文字を区別しません。`let` や `print` はキーワードとして扱われます。
- 識別子は英字または `_` で始まり、英数字と `_` を続けられます。末尾に `$` を付けると文字列変数です。

### 4.2 数値と文字列

- 数値はすべて倍精度浮動小数点です。整数型はありません。`10 / 4` は `2.5` になります。
- 指数表記 `1.5e2` が使えます。
- 文字列は `'` または `"` で囲みます。同じ引用符を 2 連続させると引用符 1 文字になります。
- 文字列中の `\n`、`\t`、`\r` は改行・タブ・復帰に、`\e` は ESC (0x1b) に変換されます。
- `\e` を使えば ANSI エスケープ (`\e[31m` など) を普通のテキストとして書けます。生の ESC バイトを埋め込む必要はありません。

```basic
print "It""s a ""test"""
print 'It''s a ''test'''
print "a\nb"
print "tab:\tend"
print "\e[31mRED\e[0m"
end
```

出力例:

```text
It's a "test"
It's a 'test'
a
b
tab:    end
<ESC>[31mRED<ESC>[0m
```

### 4.3 rem と end

```basic
rem これはコメント
print 1
end
print 2
```

出力:

```text
1
2
```

- `rem` は行末までコメントとして読み飛ばします。
- `end` はトップレベルでは構文上受け付けられますが、**実行を停止しません**。上の例では `end` の後の `print 2` も実行されています。終了は EOF です。
- `end if` は `if` の終端として別途扱われます。`end` 単独はブロック内では使えません。

### 4.4 rnd と clr

```basic
rem rnd は [0,1) の乱数。rnd() と書いても同じ。
let x = rnd
print "x = ", x
let y = rnd * 10
print "y = ", y
clr
print "画面をクリアした"
end
```

出力例 (`rnd` は実行ごとに変わります):

```text
x = 0.331175
y = 4.92761
<ESC>[2J<ESC>[H画面をクリアした
```

- `rnd` / `rnd()` は数値式ならどこでも使えます (`let`, `print`, 条件, 配列添字など)。
- 乱数系列はプロセス起動時に時刻で初期化されます。
- `clr` は ANSI エスケープ (`ESC [ 2 J` + `ESC [ H`) を出力して画面を消去し、カーソルを先頭へ移動します。リダイレクトした場合も同じバイト列が出力されます。

### 4.5 sleep — 待機

```basic
print "start"
sleep 0.25
print "0.25 秒たった"
let t = 0.5
sleep t
print "さらに 0.5 秒たった"
sleep 1
print "1 秒たった"
end
```

- `sleep` の引数は秒数 (数値式)。`0.25` のような小数秒も指定できます。
- 変数や式を渡せます (`sleep t`、`sleep 1 / 4`)。
- `0` や負の値は何もしません。
- 待機中にシグナルで中断された場合は残り時間だけ待ち直します。

### 4.6 inkey — キー入力

次の内容で `inkey.bas` を作成します:

```basic
rem inkey は押されたキーの ASCII コード。キーがなければ -1。
let k = inkey
print "code=", k
if k = -1 then
  print "no key"
else
  print "key pressed"
end if
end
```

キーを押さずに実行した出力:

```text
code= -1
no key
```

`printf 'A' | ./tiny-basic inkey.bas` のように `A` を渡した出力:

```text
code= 65
key pressed
```

- `inkey` / `inkey()` は非ブロックです。キーが押されていれば ASCII コード (0〜255)、押されていなければ `-1` を返します。
- 端末では Enter を押さずに 1 キーを読み取ります。初回呼び出しで raw モード (ICANON/ECHO オフ) に切り替え、実行中はそのまま維持します (終了時と SIGINT で元に戻ります)。
- 数値式ならどこでも使えます。`if k = -1 then` で「キーなし」、`if k > 0 then` で「何か押された」を判定できます。
- 矢印キーなどのエスケープシーケンスは先頭の `27` (ESC) が返ります。
- ファイルからプログラムを読み込む場合も、キーは標準入力から読みます。

### 4.7 エラー時の挙動

- 実行時エラー (`array not dimensioned` など) は行番号付きで表示され、その行の残りの文を読み飛ばして続行します。
- 構文エラーはファイル実行では診断を表示して exit code 1 で終了します。REPL では診断を表示して次の入力へ進みます。

---

## 5. 機能リファレンス

### 5.1 print — 出力

```basic
print "A", "B"
print "A"; "B"
print "x=";
print "y=", 2
print
end
```

出力:

```text
A B
AB
x=
y= 2

```

- `,` は項目の後ろに空白を 1 つ出力し、`;` は空白を出力しません。
- 末尾の区切り文字だけの `print "x=";` も書けます (改行だけが追加されます)。
- 引数なしの `print` は改行だけを出力します。
- 数値は C の `%g` 形式で表示されます。

### 5.2 input — 入力

数値の場合:

```basic
input n
print n * 2
end
```

入力 `21` を与えると出力は:

```text
42
```

文字列の場合:

```basic
input s$
print s$
end
```

入力 `world` を与えると出力は:

```text
world
```

- プロンプトは表示されません。必要なら `print "名前? ";` のように先行させてください。
- 数値は `%lf`、文字列は行単位 (`fgets`) で読み込みます。

### 5.3 let — 代入

```basic
let x = 7
print x
x = x + 1
print x
end
```

出力:

```text
7
8
```

- `let` は省略可能です。
- 文字列変数 (`$` 付き) には文字列を、数値変数には数値を代入します。

### 5.4 dim — 配列

```basic
dim a(5)
a(1) = 10
a(5) = 50
print a(1), a(5), a(6)
end
```

出力:

```text
10 50 50
```

- `dim a(5)` は添字 `0`〜`5` の 6 要素を確保します (指定値に 1 を加えたサイズ)。
- 範囲外の添字は端数に丸められます (上の例では `a(6)` は `a(5)` と同じ値)。負の添字は `0` になります。

多次元配列:

```basic
dim a(2, 3)
a(1, 2) = 7
print a(1, 2)
end
```

出力:

```text
7
```

文字列配列と複数宣言:

```basic
dim a$(2)
a$(1) = "hi"
print a$(1)
dim b(2), c$(2)
b(0) = 4
c$(1) = "ok"
print b(0), c$(1)
end
```

出力:

```text
hi
4 ok
```

添字に変数や式を使えます。入れ子の `for` と組み合わせた例:

```basic
dim a(2, 3)
for i = 0 to 2
  for j = 0 to 3
    a(i, j) = i * 10 + j
  next j
next i
for i = 0 to 2
  print a(i, 0), a(i, 1), a(i, 2), a(i, 3)
next i
end
```

出力:

```text
0 1 2 3
10 11 12 13
20 21 22 23
```

### 5.5 if — 条件分岐

```basic
let x = 5
if x > 3 then
  print "big"
else
  print "small"
end if
end
```

出力:

```text
big
```

`else` を省略できます。終端は `end if` または `endif` です。

```basic
let x = 1
if x = 1 then print "one" endif
if x = 2 then print "two" endif
end
```

出力:

```text
one
```

入れ子も可能です。

```basic
let x = 0
if x >= 0 then
  if x = 0 then print "zero" else print "not zero" endif
endif
end
```

出力:

```text
zero
```

### 5.6 while — 繰り返し

```basic
let n = 3
while n > 0
  print n
  n = n - 1
wend
end
```

出力:

```text
3
2
1
```

- 条件はループの先頭で評価されます (pre-test)。
- 終端は `wend` です。

### 5.7 for — カウント付き繰り返し

```basic
for i = 1 to 5
  print i
next i
end
```

出力:

```text
1
2
3
4
5
```

`step` と `next` の変数名省略:

```basic
for i = 1 to 6 step 2
  print i
next
for j = 3 to 1 step -1
  print j
next j
end
```

出力:

```text
1
3
5
3
2
1
```

- `step` 省略時は `1` です。`step 0` も `1` として扱われます。
- 終了後も制御変数の値は残ります。

```basic
for i = 1 to 3
  print i
next i
print "i="; i
end
```

出力:

```text
1
2
3
i=4
```

入れ子にできます。

```basic
for i = 0 to 2
  for j = 0 to 2
    print i; j
  next j
next i
end
```

出力:

```text
00
01
02
10
11
12
20
21
22
```

### 5.8 式と演算子

`expr` → `cmp_expr` → `add_expr` → `mul_expr` → `unary` → `primary` の順に優先順位が下がります。

| 優先順位 (高い順) | 演算子 |
|---|---|
| 1 | 単項 `+` `-` `not` |
| 2 | `*` `/` `and` |
| 3 | `+` `-` `or` |
| 4 | `=` `==` `<>` `<` `>` `<=` `>=` |

```basic
print 1 + 2 * 3
print (1 + 2) * 3
print 7 - 2 - 3
end
```

出力:

```text
7
9
2
```

```basic
print 1 < 2, 2 <= 2, 3 <> 3
print 1 and 0, 1 or 0, not 0
print 1 = 1 and 2 > 1
end
```

出力:

```text
1 1 0
0 1 1
1
```

- `=` と `==` は同じです。比較は 1 つだけ評価され、連鎖しません。
- `and` は `*` と、`or` は `+` と同じ優先順位です。
- 0 以外の数値と空でない文字列は真として扱われます。
- 0 による除算はエラーではなく `0` になります。
- 文字列と数値の `+` は連結になります。

```basic
print "n=" + 42
print "x=", 1 + 2
end
```

出力:

```text
n=42
x= 3
```

---

## 6. サンプル集

### 6.1 1 から 5 までの和

```basic
rem 1から5までの和
let s = 0
for i = 1 to 5
  s = s + i
next i
print "sum = ", s
if s = 15 then
  print "OK"
else
  print "NG"
end if
end
```

出力:

```text
sum =  15
OK
```

### 6.2 階乗 (while)

```basic
let n = 5
let f = 1
while n > 0
  f = f * n
  n = n - 1
wend
print "5! = ", f
end
```

出力:

```text
5! =  120
```

### 6.3 入力と条件分岐

```basic
input name$
input age
print "Hello, "; name$
if age >= 20 then print "adult" else print "minor" endif
end
```

入力:

```text
Alice
20
```

出力:

```text
Hello, Alice
adult
```

---

## 7. エラーのトラブルシューティング

### 7.1 実行時エラー

実行時エラーは `# 行番号 : error... メッセージ` の形で標準エラー出力に表示され、その行の残りをスキップして続行します。

```basic
print a(1)
print "still here"
end
```

出力 (stdout):

```text
still here
```

エラー (stderr):

```text
# 1 : error... array not dimensioned: a
```

主なメッセージ:

| メッセージ | 原因 |
|---|---|
| `array not dimensioned: name` | `dim` していない配列を参照/代入した |
| `array already dimensioned: name` | 同じ配列を 2 回 `dim` した |
| `too many subscripts` | 宣言より多い添字を付けた |
| `bad array dimensions` | 添字の数が 0 または上限 (16) 超 |
| `too many variables` | 変数数が上限 (4096) を超えた |
| `block nesting too deep` | ブロック入れ子が上限 (256) を超えた |

例:

```basic
dim a(2)
dim a(3)
end
```

```text
# 2 : error... array already dimensioned: a
```

```basic
dim a(2)
print a(1, 2)
end
```

```text
# 2 : error... too many subscripts
```

### 7.2 構文エラー

構文エラーはファイル実行では nwcc2 の生成パーサが診断を表示して exit code 1 で終了します。次の内容で `bad.bas` を作成します:

```basic
print (1 + 2
end
```

```sh
./tiny-basic bad.bas
```

```text
# 2:1 : error... BkMulOp is missing (expected one of: BkMulOp, BkAddOp, BkCmpOp, BkCloseParen, primary, unary, mul_expr, add_expr, cmp_expr, expr, print_stmt, statement) [rule: mul_expr <- add_expr <- cmp_expr <- expr <- primary <- unary <- mul_expr <- add_expr]
    end
    ^
```

```basic
FOO 1
print "after"
end
```

```text
# 1:5 : error... BkOpenParen is missing (expected one of: BkOpenParen, BkAssign, assign_stmt, statement) [rule: assign_stmt <- statement <- program <- Main]
    FOO 1
        ^
```

- `... is missing` の部分は、最遠失敗位置で期待された文法要素 (マッチャ) の名前です。
- `(expected one of: ...)` は同じ位置で期待された候補、`[rule: ...]` は失敗時の規則スタック (内側から) です。
- 構文エラー時は実行フェーズへ進まないため、その入力バッファ内の文 (エラーより前の文を含む) は実行されません。ファイル実行では exit code 1 で終了し、REPL では次の入力へ進みます。
- `if` を `end if` で閉じ忘れると `BkEndIf is missing` になります。

### 7.3 REPL でのエラー

```text
tiny-basic  (REPL: 終わるには EOF / Ctrl-D)
> print a(1)
> print "next line"
> 
```

```text
# 1 : error... array not dimensioned: a
```

REPL でも行単位で復帰し、次の入力を待ちます。構文エラーでも診断を表示して次の入力へ進みます。

---

## 8. 既知の制限と注意点

- キーワードは大文字・小文字を区別しません (`print` も `PRINT` も同じキーワードです)。
- `GOTO` / `GOSUB` / 行番号 / ユーザー定義関数はありません。
- `end` は実行を止めません。プログラムの末尾は入力の終端 (EOF) です。
- `rem` は行末までをコメントにします (複数行コメントはありません)。
- 0 による除算は `0` を返します。
- 配列の添字は範囲外で端に丸められます (エラーにはなりません)。
- 多次元配列は最大 16 次元、変数 4096 個、配列 1024 個です。
- 1 トークンは 4096 バイト、名前は 512 バイトまでです。
- 文字列の比較は数値変換 (`atof`) で行われるため、`"a" < "b"` は `0` になります。
- 文字列と数値の `+` は連結なので、`"3" + 4` は `7` ではなく `"34"` になります。
- `input` はプロンプトを出しません。
- `inkey` はキーが来るまで待ちません。待機したい場合は `while k = -1 ... wend` でポーリングしてください。
- REPL の入力継続判定はキーワード数えです。文字列内のキーワードは無視されますが、`end if` と単独の `end` が混在する複雑な入力はファイル実行を推奨します。
- 旧コンパイラ版 (BASIC → C 変換) は `tiny-basic-compiler.n` に保存されています。現在の `make` はインタプリタをビルドします。

---

## 9. 動作確認

`make test` は `tests/*.bas` を BASIC→C コンパイラで変換・ビルドして実行します (現在 17 件)。同梱の `.bas` は `tests/` と `games/` にあり、インタプリタでも実行できます。

```sh
cd example/tiny-basic
make
./tiny-basic tests/hello.bas
./tiny-basic tests/cf.bas
./tiny-basic tests/for.bas
./tiny-basic tests/strtest.bas
./tiny-basic tests/inkey.bas   # キー入力 (キーなしなら -1)
./tiny-basic            # REPL
```

`games/shooter.bas` は `inkey` を使うシューティングゲームです。
`make -C games shoot` (インタプリタ) または `make -C games shoot-c` (コンパイラ経由) で実行します。
`a` / `d` (または左右矢印) で移動、`space` (または `z`) で射撃します。
敵に当たると自機が爆発し、3 秒間停止した後に自機が中央へ戻って再開します。

`cf.bas` の出力:

```text
sum =  15
ok
5
4
3
2
1
```

`for.bas` の出力:

```text
1
2
3
4
5
```

`strtest.bas` の出力:

```text
x =  3.5
a(1) =  7
```

---

## 10. ファイル構成

```text
example/tiny-basic/
├── tiny-basic.n          # nwcc2 文法 (EBNF + AST 構築アクション)
├── tiny-basic.c          # nwcc2 が生成したパーサ
├── tiny-basic.o
├── tiny-basic            # インタプリタの実行バイナリ
├── basic_runtime.c       # 解釈ランタイム (値/配列/AST/実行/REPL)
├── basic_runtime.h       # マッチャ・アクションの宣言
├── nwcclex.c             # nwcc2 ランタイム (生成コードのドライバが REPL を起動)
├── nwcclex.h
├── nwcc.h
├── nwcc_rt.h             # 再利用ランタイムのコピー
├── Makefile              # ビルド
├── README.md             # ビルド/使い方の要約
├── tiny-basic.md         # EBNF による言語仕様
├── tiny-basic使用手引書.md # この文書
├── tiny-basic-compiler.n # 旧コンパイラ版の文法 (参考)
├── tests/                # テストスイート (*.bas)
└── games/                # ゲーム (*.bas)
```

---

## 11. 関連資料

- `tiny-basic.md` — EBNF による完全な文法と実装の対応表
- `README.md` — ビルド・使い方の要約
- `tiny-basic-compiler.n` — 旧 BASIC → C コンパイラ版の文法
- 兄弟サンプル: `example/tiny-forth`, `example/tiny-pascal`, `example/tiny-scheme`
