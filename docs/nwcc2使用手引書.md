# nwcc2 使用手引書

nwcc2 は `.n` ファイルに書いた文法から、C/C++ の再帰下降パーサを生成するコンパイラ・コンパイラです。この手引書は「文法を書く」「パーサを生成する」「実際に言語として動かす」までを一通りできるようにすることを目的にしています。文法・生成コード・API の完全な仕様は `nwcc2仕様書.md` を参照してください。

本書は次の順で読むと理解しやすくなっています。

1. 1〜3 節で nwcc2 の全体像と最小の使い方を確認する。
2. 4〜5 節で `.n` の書き方と各機能を確認する。
3. 6 節で「機能をどう組み合わせて言語を作るか」を、実際に動く電卓言語を作りながら確認する。
4. 7 節以降で実装パターン、エラー対処、制限、テストを確認する。

---

## 目次

- 1. nwcc2 の全体像
- 2. セットアップとビルド
- 3. クイックスタート
- 4. `.n` ファイルの書き方
- 5. 機能リファレンス
- 6. 言語を実際に作る手順（組み合わせ編）
- 7. 実装パターンと同梱サンプル
- 8. エラーとトラブルシューティング
- 9. 既知の制限と注意点
- 10. テストの実行
- 11. ファイル構成
- 12. 関連資料

---

## 1. nwcc2 の全体像

### 1.1 何が生成されるか

nwcc2 は、文法ファイル（`.n`）から C のソースファイルを生成します。生成されたパーサは、入力ファイルを読み、文法規則に従って解析し、`</ ... />` に書いた C コード（アクション）を実行します。

```text
language.n --(nwcc2)--> language.c --(cc / g++)--> language（実行ファイル）
                                                        |
入力ソース --------------------------------------------> 解析（生成パーサ）
                                                        |
                                                 アクション実行
                                                （AST 構築 / C コード出力など）
```

生成パーサは `main()` を持ち、単体で実行できます。`Syntax` で指定したエントリ規則を呼び出し、`-o`・`-`・`--trace`・`--trace-tokens`・`--trace-backtrack`・`--coverage`・`--check` の引数を処理します。字句解析や実行時サポートの関数は `nwcclex.c` / `nwcclex.h` にあり、生成パーサと一緒にリンクします。

### 1.2 2 つの実装スタイル

nwcc2 で言語を作る方法は、大きく次の 2 つです。

1. **直接コード生成（コンパイラ）**
   - アクションの中で `fprintf(pr, ...)` を呼び、入力言語を出力言語（C など）へ変換します。
   - 例: `example/tiny-pascal/`（Pascal → C）
   - 向いている用途: 変換規則が中心で、AST や実行時型管理が不要な場合。

2. **AST 構築＋インタプリタ（または REPL）**
   - アクションで実行ノード（AST）を組み立て、別の C ファイルに書いたランタイムがそれを評価・実行します。
   - 例: `example/tiny-basic/`、`example/tiny-forth/`、`example/tiny-scheme/`、`example/macro-scheme/`
   - 向いている用途: 変数・制御構文・REPL・動的な値を扱う場合。

本書の 6 節では、両方のスタイルを実際に作ります。電卓言語 `calc` は 2 のスタイル（より軽量に `NwccExpr` と `NwccRunSource` を使う形）で実装します。

### 1.3 ファイルと役割

| ファイル / 機能 | 役割 |
|------------------|------|
| `language.n` | 文法規則、字句ディレクティブ、アクションを書く |
| `nwcc2` | `.n` から `language.c` を生成する |
| `language.c` | 生成されたパーサ（`main`、規則関数、アクション） |
| `nwcclex.c` / `nwcclex.h` | 字句解析・バックトラック・エラー処理・共通言語部品を提供する実行時ライブラリ |
| `nwcc.h` | `TOKEN`、`RdFp`、`pr`、`ErrorFlg` などの基本グローバル |
| `nwcc_rt.h` | 任意で使うヘッダオンリーの再利用ライブラリ（アリーナ、AST、値、数式評価など） |
| `runtime.c` / `runtime.h` | 利用者が書く実行時処理（AST 評価、コード生成補助など） |
| `Makefile` | パーサ生成、コンパイル、リンク、テストをまとめる |

### 1.4 言語を作るときの基本手順

実際の開発は、次の順に進めると失敗しにくくなります。

1. 入力拡張子・出力拡張子、字句、文法、実行方法（ファイル実行 / REPL、コンパイラ / インタプリタ）を決める。
2. 小さな文法を `.n` に書き、`nwcc2` で生成してコンパイルし、動くことを確認する。
3. アクションと実行時処理（C ファイル）を追加しながら、文・式・値を 1 つずつ増やす。
4. `make` とテストコマンドを整備し、テストを追加する。
5. 必要に応じて `Context;`、`Include`、`Static;`、`NwccRunSource`、`NwccExpr` などで整理する。

具体的な組み合わせ方は 6 節で詳しく説明します。

---

## 2. セットアップとビルド

### 2.1 必要環境

- C++ コンパイラ（`g++`）と `make`（nwcc2 自体のビルド用）
- C コンパイラ（`cc` / `gcc`）。`Target C;` を付けたパーサは C99 でビルドできます
- このリポジトリの nwcc2（`./nwcc2` および `bin/nwcc2`）
- 生成パーサをビルドするときは、`nwcclex.c` と `nwcc.h` / `nwcclex.h` のインクルードパスが必要です

以下では nwcc2 のリポジトリを `$NWCC_ROOT` と書きます。

```sh
export NWCC_ROOT=/home/user/nwcc2/nwcc2
```

### 2.2 nwcc2 自体のビルド

```sh
make clean
make
```

実際の出力（オブジェクト未生成時）:

```text
./nwcc2 nwcc.n
#indent nwcc.c
g++ -c -g   nwcc.c
g++ -c -g   nwcclex.c
g++ -o nwcc2 -g  nwcc.o  nwcclex.o
cp nwcc2 bin/.
```

`make clean` は `nwcc.o` / `nwcclex.o` / 編集一時ファイル / `.bootstrap` を削除します。`nwcc.c` / `nwcclex.c` はリポジトリに含まれる生成済みファイルで、`nwcc.n` / `nwcclex.n` を変更した場合は `make` が既存の `nwcc2` を使って再生成します。`nwcc2` バイナリが無い初回は、同梱の `nwcc.c` / `nwcclex.c` から stage0 を自動生成します。固定点確認は `make check-fixed-point`、2 パスのブートストラップと固定点確認は `make bootstrap`、全体の回帰テストは `make test` で行えます。

引数なしで実行すると使用方法を表示します。

```sh
./nwcc2
```

```text
 ./nwcc2 <source> [-o <output>] [--trace] [--trace-tokens] [--trace-backtrack] [--coverage] [--check]
```

終了コードは 1 です。

### 2.3 生成パーサのコンパイル

`Target C;` を付けた場合は C コンパイラでビルドできます。

```sh
$NWCC_ROOT/nwcc2 grammar.n
cc -std=c99 -I "$NWCC_ROOT" -o parser parser.c "$NWCC_ROOT/nwcclex.c"
```

`Target C;` を付けない生成コードは C++ 向けです（C++ の標準ヘッダを出力します）。その場合は `g++` でビルドします。

```sh
$NWCC_ROOT/nwcc2 grammar.n
g++ -c -g parser.c
g++ -c -g nwcclex.c -o nwcclex.o
g++ -o parser parser.o nwcclex.o
```

生成パーサの `main` は生成された `.c` 側にあり、`nwcclex.c` には `main` がありません。

---

## 3. クイックスタート

### 3.1 最小の文法 hello.n

```c
Target C;
Suffix hello;
Syntax Main;
Main = "hello" </ fprintf(pr, "Hello, nwcc2!\n"); /> Eof ;
```

- `Target C;`: C99 コンパイラでビルドできるヘッダだけを出力します。
- `Suffix hello;`: 入力拡張子を `hello` にし、出力拡張子を省略します。出力ファイルは作られず、`pr` は標準出力になります。
- `Syntax Main;`: エントリ規則を `Main` にします。
- `Eof`: 末尾まで読み終えたことを確認します。

生成・ビルド・実行:

```sh
$NWCC_ROOT/nwcc2 hello.n
cc -std=c99 -I "$NWCC_ROOT" -o hello hello.c "$NWCC_ROOT/nwcclex.c"
printf 'hello' > greet.hello
./hello greet.hello
```

出力:

```text
Hello, nwcc2!
```

生成パーサのオプション:

```sh
./hello -o copy.txt greet.hello   # 出力先を明示
cat copy.txt
```

```text
Hello, nwcc2!
```

```sh
printf 'hello' | ./hello -         # '-' は標準入力
```

```text
Hello, nwcc2!
```

```sh
./hello --trace greet.hello 2>&1   # 規則の入退場を標準エラーへ表示
```

```text
> Main
< Main
Hello, nwcc2!
```

### 3.2 scaffold で新しい言語を始める

`nwcc2 new <name>` は、最小限の文法・Makefile・README を生成します。

```sh
$NWCC_ROOT/nwcc2 new mini
ls mini
```

```text
created mini/ (mini.n, Makefile, README.md)
Makefile
README.md
mini.n
```

生成される `mini.n`:

```c
/* mini: generated by nwcc2 new */
Comment "#";
Target C;
Suffix mini;
Syntax Main;
Main = { stmt } Eof ;
stmt = "print" CSTRINGS ";" </ fprintf(pr, "%s\n", TOKEN); /> ;
```

ビルドとテスト:

```sh
cd mini
make
make test
./mini hello.mini
```

`make` はおおむね次の処理を行います（出力中のパスは環境に合わせて実際の絶対パスになります）。

```text
$NWCC_ROOT/nwcc2 mini.n
cc -I$NWCC_ROOT -c $NWCC_ROOT/nwcclex.c -o nwcclex.o
cc -I$NWCC_ROOT -o mini mini.c nwcclex.o
```

`make test` は `hello.mini` を作って `./mini hello.mini` の出力に `hello` が含まれることを確認します。`./mini hello.mini` の出力は次のとおりです。

```text
hello
```

この雛形を出発点に、6 節で実際の言語へ拡張していきます。

### 3.3 scaffold の Makefile の形

`nwcc2 new` が生成する Makefile は次の形です。実際の生成物では `NWCC ?=` の右辺に、作成時に実行した nwcc2 の絶対パスが入ります。`NWCC_ROOT` は `$(NWCC) --runtime-dir` で実行時に解決されます。

```make
NWCC ?= /path/to/nwcc2/nwcc2
NWCC_ROOT ?= $(shell $(NWCC) --runtime-dir)
RUNTIME ?= $(NWCC_ROOT)/nwcclex.c
INCLUDES = -I$(NWCC_ROOT)
CC ?= cc
all: mini
mini: mini.c nwcclex.o
	$(CC) $(INCLUDES) -o $@ mini.c nwcclex.o
mini.c: mini.n
	$(NWCC) mini.n
nwcclex.o: $(RUNTIME)
	$(CC) $(INCLUDES) -c $(RUNTIME) -o nwcclex.o
test: mini
	printf 'print "hello";\n' > hello.mini
	./mini hello.mini | grep -q hello
clean:
	rm -f mini mini.c nwcclex.o hello.mini
```

---

## 4. `.n` ファイルの書き方

### 4.1 全体構造

```text
[ディレクティブ]
[先頭アクション </ ... />]
[追加ディレクティブ]
Suffix 入力拡張子 [, 出力拡張子];
Syntax エントリ規則;
[追加ディレクティブ]
規則名 = 式 ;
規則名 = 式 ;
...
```

- ディレクティブは先頭アクションの前後、`Suffix` の前、`Syntax` の後に置けます。
- 先頭アクションはファイルスコープの C/C++ コード（型定義、ヘルパ関数、グローバル変数など）になります。
- `Suffix in, out;` の出力拡張子を省略すると出力ファイルは作られず、`pr` は標準出力になります。
- `Suffix` と `Syntax` は単体で実行するパーサに必要です。`nwcclex.n` のようにリンクして使う実行時モジュールでは省略できます。
- 入力拡張子と出力拡張子は同じ値にできません（実行時に `input/output suffix error ...` になります）。
- 規則が 1 つもないファイルは `no grammar rules` エラーになります。

### 4.2 コメントと識別子

- 文法ファイル内のコメントは `//` と `/* ... */` です。
- `Comment "#";` のようにディレクティブで追加の行コメント記号も登録できます。
- 規則名は英字または `_` で始まり、英数字と `_` を続けられます。ハイフンは使えません（`word-definition` ではなく `word_definition`）。
- 生成される関数名は規則名そのままです（`word_definition` → `int word_definition()`）。
- 文法のキーワード（`Suffix`, `Syntax`, `UNTIL`, `SKIP`, `CHECK`, `NOT`, `RECOVER`）は大文字で書きます。
- 字句の `COMP` によるリテラル照合は大文字小文字を区別します。大小無視が必要なら 5.1 節・5.10 節を参照してください。

### 4.3 規則の構文

| 構文 | 意味 |
|------|------|
| `A B C` | 連接 |
| `A \| B` | 選択（左から試し、失敗した枝は位置を戻して次を試す） |
| `( ... )` | グループ化 |
| `[ ... ]` | 省略可能（0 回か 1 回。失敗時は位置を戻して成功扱い） |
| `{ ... }` | 繰り返し（0 回以上。失敗時は位置を戻して終了） |
| `"..."` / `'...'` | リテラル（単語境界を検査） |
| `ID`, `NUM`, `FNUM`, `STRINGS`, `CSTRINGS`, `HEXNUM`, `BINNUM` など | 組み込み字句 |
| `</ ... />` | アクション（生成された関数内に挿入） |
| `</! ... />` | Factor 失敗時のアクション |
| `! "メッセージ"` | Factor 失敗時のエラーメッセージ上書き |
| `&Factor` / `!Factor` | 肯定 / 否定先読み（`!Factor` は `!("...")` のように括弧で書く） |
| `?{ C 条件式 }` | 意味述語（条件が偽ならその Factor を失敗させる） |
| `~` | カット（この枝をコミットする） |
| `UNTIL("...")` / `SKIP("...")` / `CHECK("...")` | 区切りまでコピー / 破棄 / 非消費先読み |

### 4.4 アクションで使える主な変数

| 変数 | 意味 |
|------|------|
| `pr` | 出力先（`OutputSuffix` があれば出力ファイル、なければ標準出力） |
| `RdFp` | 入力ファイルの `FILE*` |
| `TOKEN` | 直近の字句（`ID` / `NUM` / `STRINGS` / `CSTRINGS` などが設定） |
| `tokenPt` | `TOKEN` の書き込み位置 |
| `ErrorFlg` | エラー状態（0 = 成功） |
| `MESG` | エラーメッセージ |
| `_nwcc_result` | 型付き規則の戻り値を入れる変数 |
| `_ctx` | `Context;` 指定時の `NwccCtx*` 引数 |

`Char` は `nwcclex.c` 内で定義されている内部変数で、`nwcc.h` / `nwcclex.h` には宣言がありません。アクションから直接参照する場合は利用者側で `extern int Char;` を宣言する必要があります。

アクションはその位置にそのままコピーされます。アクション内で `fprintf(pr, ...)` を書く場合、生成 C に `%` を出力したいときは `%%`、バックスラッシュを出力したいときは二重にエスケープします。`TOKEN` は共有バッファなので、入れ子の解析を呼ぶ前に値が必要なら `NwccSliceFromToken()` でコピーするか、アクション内でローカルに退避します。

アクションは実行された時点でその枝をコミットします。文法全体で自動コミットを無効にしたい場合は、先頭アクションに `/* NWCC_NO_ACTION_COMMIT */` を書きます（通常は不要です）。

### 4.5 マッチとバックトラックの規則

- 選択 `|`、省略 `[ ]`、繰り返し `{ }` は、失敗した枝の入力位置とエラー状態を復元して次の枝・終了へ進みます。非終端が入力を一部消費してから失敗した場合も同様です。
- ただし、枝の中でアクションを実行するとその枝はコミット済みになります。その後の失敗では別の枝を試さず、失敗を呼び出し元へ伝播します。
- `~`（カット）は明示的にコミットします。
- `&Factor` / `!Factor` の中ではアクションは実行されません（構文の判定だけを行います）。
- アクションだけの規則（`Statement = </ ParseStatement(); /> ;` など）は、生成される後処理で `ErrorFlg` が 0 に戻るため、常に成功します。失敗を返したい場合は C ヘルパ側で状態を別に持ち、次のアクションで判定するか `ErrorStop` を使います。
- `{ ... }` は入力位置が進まないまま成功が続くと `endless loop occured` で停止します。ループの先頭に `NOT("...")` などの条件を置いてください。
- 左再帰は規則本体先頭の直接的な自己参照を生成時に検出してエラーにします。間接左再帰も規則先行集合から通常生成時（`--check` でも）に検出してエラーにします（nullable な規則呼び出しをまたぐ経路は近似のため見逃す場合があり、実行時は `too deep nesting` になります）。

### 4.6 組み込み字句

| 名前 | 意味 |
|------|------|
| `ID` | 識別子（`[A-Za-z_][A-Za-z0-9_]*`） |
| `WRD` | 英数字列（`[A-Za-z0-9_]+`） |
| `NUM` | 整数（`[0-9]+`） |
| `FNUM` | 小数・指数付き数値（`1.5`, `1e5`, `.5`, `1.` など）。`.` や `1e+` は失敗 |
| `HEXNUM` | 16 進数（`0x1F`, `0x1F_a` など）。内容を `TOKEN` に格納 |
| `BINNUM` | 2 進数（`0b1010`, `0b1010_01` など）。内容を `TOKEN` に格納 |
| `STRINGS` | クォート文字列（`'...'` または `"..."`）。内容を `TOKEN` に格納（エスケープは解釈しない） |
| `CSTRINGS` | C の文字列・文字リテラル。`\n`, `\t`, `\xHH` などのエスケープを解釈して `TOKEN` に格納 |
| `ANY` | 英数字列（0 文字でも成功）。空白は読み飛ばさない |
| `A` / `AN` / `N` / `SPACE` | 英字または `_` / 英数字または `_` / 数字 / 空白の 1 文字 |
| `CR` | 行内の空白を消費し、改行または EOF で成功。空白以外の文字があればその文字を戻して失敗 |
| `C` | 1 文字読み込み（`Char` に格納） |
| `Eof` | 残りが空白とコメントのみなら成功 |
| `NotEof` | 空白・コメント以外の文字が残っていれば成功 |

`ID` / `WRD` / `NUM` / `FNUM` / `STRINGS` / `CSTRINGS` / `HEXNUM` / `BINNUM` は先頭の空白とコメントを読み飛ばします。`J` と `JA` はヘッダに宣言されていますが未実装です。

---

## 5. 機能リファレンス

以下の例では、とくに断らない限り `$NWCC_ROOT` は nwcc2 リポジトリのパスを指します。各例の文法は `g.n` に保存し、次のようにビルドした実行ファイル `p` を使います。

```sh
$NWCC_ROOT/nwcc2 g.n
cc -std=c99 -I "$NWCC_ROOT" -o p g.c "$NWCC_ROOT/nwcclex.c"
```

### 5.1 字句ディレクティブ

```c
Target C;
Comment "#";
BlockComment "(*" "*)";
Keywords "if", "then";
Space " \t\r\n";
Suffix in;
Syntax Main;
Main = ( ID </ fprintf(pr, "ID:%s\n", TOKEN); /> | "if" </ fprintf(pr, "KW:if\n"); /> ) Eof ;
```

実行:

```sh
printf '# c\n(* c *) if' | ./p -
```

```text
KW:if
```

```sh
printf 'foo' | ./p -
```

```text
ID:foo
```

- `Comment "..."` は追加の行コメント記号を登録します（最大 8 個、各 15 文字まで）。
- `BlockComment "開始" "終了"` はカスタムのブロックコメントを追加します（最大 4 組、各デリミタ 15 文字まで、非ネスト）。既定の `//` と `/* */` は常に有効です。
- `Space "..."` は空白として扱う文字を C 文字列のエスケープで指定します。
- `Keywords "if", "then";` に登録した語は `ID` が失敗するようになり、リテラル照合へフォールバックします。これにより `ID` を先に書いてもキーワードを識別子として消費しません。
- キーワード照合自体は大文字小文字を区別します。大小無視が必要な場合は 5.10 節の `NwccKeyword` を使ってください。

### 5.2 文字列と数値の字句

`CSTRINGS` は C のエスケープを解釈します。

```c
Target C;
Suffix in;
Syntax Main;
Main = CSTRINGS </ fprintf(pr, "[%s]\n", TOKEN); /> Eof ;
```

```sh
printf '%s' '"a\x41\tb"' | ./p -
```

```text
[aA	b]
```

（`a` と `b` の間はタブです。`CSTRINGS` が `\x41` と `\t` を解釈しています。）

`HEXNUM` と `BINNUM`:

```c
Target C;
Suffix in;
Syntax Main;
Main = ( HEXNUM </ fprintf(pr, "H:%s\n", TOKEN); /> | BINNUM </ fprintf(pr, "B:%s\n", TOKEN); /> ) Eof ;
```

```sh
printf '%s' '0x1F_a' | ./p -
printf '%s' '0b1010_01' | ./p -
```

```text
H:0x1F_a
B:0b1010_01
```

### 5.3 先読み・意味述語・カット

```c
Target C;
Suffix in, out;
Syntax Main;
Main = &( "a" "b" ) !("x") "a" ?{ 1 == 1 } "b" </ fprintf(pr, "ok\n"); /> Eof ;
```

成功例:

```sh
printf '%s' 'a b' > good.in
./p good.in && cat good.out
```

```text
ok
```

失敗例（入力 `x a b`）:

```text
# 1:1 : error... "a" is missing [rule: Main]
    x a b
    ^
```

カット `~` は、その枝の途中で失敗したときに後続の選択肢へ戻らないようにします。

```c
Target C;
Suffix in, out;
Syntax Main;
Main = ( "a" ~ "b" | "a" "c" ) </ fprintf(pr, "cut-example\n"); /> Eof ;
```

入力 `a c` の実行結果:

```text
# 1:3 : error... "b" is missing [rule: Main]
    a c
      ^
```

`~` がなければ `"a" "b"` の失敗後に `"a" "c"` を試して成功します。アクションを実行した枝も自動的にコミットされる点に注意してください。

### 5.4 型付き規則とラベル捕捉

`Rule : 型 = ... ;` と書くと規則が値を返します。関数内では `_nwcc_result` に値を設定し、呼び出し側は `名前:Rule` で戻り値を捕捉できます。

```c
Target C;
Suffix in;
Syntax Main;
Num : long = NUM </ _nwcc_result = atol(TOKEN); /> ;
Main = n:Num </ fprintf(pr, "%ld\n", n * 2); /> Eof ;
```

```sh
printf '%s' '21' | ./p -
```

```text
42
```

注意点:

- 型付き規則は使用前に定義してください（後方定義の型は解決されません）。
- ラベル捕捉 `n:Rule` は型付き規則の呼び出しに使えます。ラベル名はそのまま C のローカル変数名になります。
- 型付き規則のプロトタイプは先頭アクションの後（ユーザの型定義の後）に出力されます。先頭アクション内で型付き規則を呼ぶ場合は自分で宣言してください。
- 失敗時はゼロ値 `(型)0` を返します。
- 字句のスナップショットが必要な場合は `NwccSlice NwccSliceFromToken(void)` と `NwccSliceFree(&s)` を使います。

### 5.5 Context / Static / Target C

```c
Context;
Static;
Target C;
Suffix in;
Syntax Main;
Helper = "b" </ _ctx->user = (void*)((long)_ctx->user + 1); /> ;
Main = </ _ctx->user = (void*)41; /> "a" Helper </ fprintf(pr, "%ld\n", (long)_ctx->user); /> Eof ;
```

```sh
printf '%s' 'a b' | ./p -
```

```text
42
```

生成コードの確認:

```sh
grep -n 'static int Main' g.c
```

```text
8:static int Main(NwccCtx* _ctx);
48:static int Main(NwccCtx* _ctx)
```

- `Context;` は全規則関数に `NwccCtx* _ctx` を渡します。ルートの `_ctx` は `NwccGetCtx()` が返す既定コンテキストで、`_ctx->user` を自由に使えます。`NwccSetCtx()` / `NwccNewCtx()` で差し替えも可能です。
- `Static;` は規則関数とプロトタイプを `static` にします。複数の生成パーサを 1 つのプログラムにリンクするときに名前衝突を避けられます。
- `Target C;` は C99 コンパイラでビルドできるコードを出力します。`nwcclex.c` も C コンパイラでビルドできます。

### 5.6 Include による文法の分割

`grammar/parts.n`:

```c
Part = "a" </ fprintf(pr, "INC\n"); /> ;
```

`grammar/main.n`:

```c
Target C;
Suffix in;
Syntax Main;
Include "parts.n";
Main = Part Eof ;
```

```sh
cd grammar
$NWCC_ROOT/nwcc2 main.n
cc -std=c99 -I "$NWCC_ROOT" -o p main.c "$NWCC_ROOT/nwcclex.c"
printf '%s' 'a' | ./p -
```

```text
INC
```

`Include "file.n";` は行頭の単独行をテキストとして展開します。相対パスはインクルード元ファイルのディレクトリ基準です。アクション内に同じ形式の行があると展開対象になり得るので注意してください。

### 5.7 生成パーサのコマンドラインと出力先

生成パーサの `main` は生成コード側にあります（`Syntax` 宣言がある場合）。

```text
parser <source> [-o <output>] [--trace] [--trace-tokens] [--trace-backtrack] [--coverage] [--check]
```

| 指定 | 動作 |
|------|------|
| `<source>` | 入力ファイル。拡張子は `Suffix` の入力拡張子に合わせる |
| `-o <output>` | 出力ファイルを明示。`-o -` なら標準出力 |
| `-` | 標準入力を読む（一時ファイル経由で先読み可能） |
| `--trace` | 規則の入退場を標準エラーへ `> Rule` / `< Rule` で出力 |
| `--trace-tokens` | 成功したトークンを `tok ID abc @1:1` の形式で出力 |
| `--trace-backtrack` | バックトラックによる位置復元を `backtrack alt @1:1` の形式で出力 |
| `--coverage` | 解析後に規則ごとの実行回数と未実行規則一覧を出力 |
| `--check` | 出力ファイルを作らずに解析のみ行う（生成パーサでは文法検査は行わず、nwcc2 自身では文法検査モードになる） |
| 引数なし | `OutputSuffix` が空なら REPL モード。`RdFp = stdin`, `pr = stdout`, `NwccIsRepl = 1` |

出力ファイル名は、`Suffix in, out;` の場合、入力 `foo.in` に対して `foo.out` になります。入力と出力の拡張子が同じ場合は `input/output suffix error` になります。`-o` を指定すると入力拡張子のチェックを回避できます。入力拡張子のチェックは、`-o` 未指定・入力が `-` 以外・`OutputSuffix` が空でない場合にのみ行われます（`OutputSuffix` が空なら拡張子は検査されません）。生成途中の出力ファイルはエラー時に削除されます。

### 5.8 nwcc2 自身を CLI として使う

```sh
$NWCC_ROOT/nwcc2 grammar.n                    # grammar.n -> grammar.c
$NWCC_ROOT/nwcc2 -o out.c custom.grammar      # 出力名と文法ファイル名を自由に指定
$NWCC_ROOT/nwcc2 --check grammar.n            # 文法検査のみ（出力なし）
$NWCC_ROOT/nwcc2 grammar.n --trace            # 文法の解析をトレース
$NWCC_ROOT/nwcc2 new mini                     # basic 雛形を生成
$NWCC_ROOT/nwcc2 new calcapp --template calc  # 式・変数・REPL 付き電卓言語を生成
$NWCC_ROOT/nwcc2 fmt -i --col 40 grammar.n    # 単一行アクションの列を揃える（--col は 16〜1000）
$NWCC_ROOT/nwcc2 test grammar.n tests         # golden test を実行
$NWCC_ROOT/nwcc2 --runtime-dir                # nwcclex.c のあるディレクトリ
$NWCC_ROOT/nwcc2 --cflags                     # -I<runtime-dir>
```

- `-o` を指定すれば文法ファイルの拡張子は `.n` でなくても構いません。
- 相対パスの文法ファイルを指定した場合、出力は文法ファイルの隣（カレントディレクトリではない）に生成されるので、必要なら `-o` で明示してください。
- `--trace` は文法ファイル自体の解析にも使えます。

### 5.9 実行時 API

生成コードから呼べる主な関数です。

| 関数 | 意味 |
|------|------|
| `FilePointSave()` | 現在の入力位置を返す |
| `FilePointResume(pos)` | 入力位置を復元する |
| `COMP(s)` | 空白・コメントを読み飛ばしてから `s` をマッチ。成功 0 / 失敗 -1。単語境界を検査し、失敗時は位置を戻す |
| `NotSkipSpCOMP(s)` | 空白を読み飛ばさずに `s` をマッチする |
| `CHECK(s)` | `COMP(s)` と同等だが位置を戻す（先読み） |
| `NOT(s)` | `COMP(s)` の否定（位置を戻す） |
| `SkipSpace()` | 空白とコメントを読み飛ばす |
| `GetChar()` / `UnGetChar(c)` / `PutChar(c)` | 1 文字読み込み / 戻す / 出力する |
| `UNTIL(s)` / `SKIP(s)` | 区切りまでコピー / 破棄する。区切りが見つからず EOF なら `ErrorStop` |
| `LineNumber()` | 現在位置の行番号 |
| `ErrorStop(fmt, ...)` | 書式付きエラーを表示して `exit(1)`（メッセージは最大 1023 バイト） |
| `ErrorStopMsg(msg)` | 書式解釈なしでエラーを表示して `exit(1)` |
| `NwccCommit()` | 現在の枝をコミット済みにする（`~` が生成） |
| `NwccNoteError(msg)` / `NwccOverrideError(msg)` | 最遠失敗位置のメッセージを記録 / 上書きする |
| `NwccGetErrorMsg()` / `NwccResetErrors()` | 記録した最遠エラーメッセージを取得 / エラー記録・コミットカウンタ・`NwccErrorCount` を初期化 |
| `NwccResetLexerConfig()` / `NwccAddLineComment(s)` / `NwccAddBlockComment(s, e)` / `NwccAddKeyword(s)` / `NwccSetSpaceChars(s)` | 字句設定を初期化 / 追加する（生成コードの `NwccMain` がディレクティブから自動設定） |
| `NwccDepthEnter()` / `NwccDepthLeave()` / `NwccTraceEnter(name)` / `NwccTraceLeave(name)` | 再帰の深さ監視と `--trace` 表示。生成規則が自動で呼ぶ |
| `NwccGetCtx()` / `NwccSetCtx(ctx)` / `NwccNewCtx(user)` | `Context;` 用のコンテキスト管理 |
| `NwccSliceFromToken()` / `NwccSliceFree(&s)` | `TOKEN` のスナップショット取得 / 解放 |
| `NwccIsRepl` | 引数なし・出力サフィックス空で起動された REPL 実行かどうか（1 = REPL） |
| `OutputFileName` | 実行時に開いている出力ファイル名（エラー時削除に使用） |
| `NwccTokPos` / `NwccTokLine` / `NwccTokCol` | 直前トークンの開始オフセット・行・列（1 起点） |
| `NwccPosLineCol(pos, &line, &col)` | 任意オフセットを行・列へ変換する |
| `NwccRuleName()` / `NwccRuleLine()` / `NwccRuleCol()` | 実行中の規則名と、その規則で最初に読んだトークンの行・列 |
| `NwccErrorCount` | `RECOVER` が回収したエラー数（`NwccResetErrors()` で 0 に戻る） |
| `NwccRecoverReport()` / `NwccRecoverSkipTo(sync, ..., NULL)` | 現在のエラーを終了せず表示する / 同期文字列まで読み飛ばす |
| `ErrorStopBest(msg)` | 最遠失敗位置の行・列・キャレットでエラー表示して終了する（`NwccMain` が使用） |

### 5.10 共通言語部品 `nwcclex.n`

`nwcclex.n` から生成される `nwcclex.c` には、言語作成で繰り返し使う部品が含まれています。生成パーサは `nwcclex.o` をリンクするだけで、これらを EBNF とアクションから使えます。

#### キーワード・演算子・入出力

- `NwccKeyword("if")` / `NwccKeywordPeek("if")`
  - 空白を読み飛ばし、大小文字を無視してキーワードを照合します。成功 0 / 失敗 -1。
  - `NwccKeyword` は消費して `TOKEN` にキーワードを入れ、`NwccKeywordPeek` は位置も `TOKEN` も変えません。
- `NwccOpMatch(ops)` / `NwccOpPeek(ops)`
  - `NULL` 終端の演算子文字列配列から最長一致を探します。`NwccOpMatch` は消費して一致した演算子を `TOKEN` に入れます。
- `NwccReadAll(fp, &len)`
  - ストリーム全体を読み込んだ `malloc` 済みバッファを返します。
- `NwccSourceHooks` / `NwccRunSource(&hooks)`
  - ファイル実行と REPL を共通化するドライバです。
  - `hooks.init` は開始時に 1 回、`hooks.need_more(buf, len, ud)` は継続行の判定、`hooks.run(buf, len, ud)` はバッファの解析・実行を担当します。
  - `hooks.banner` / `hooks.prompt` で REPL の表示を指定できます。
  - `RdFp != stdin` のときは `NwccReadAll` で全体を読み、`RdFp` を閉じて `run` を呼びます。`RdFp == stdin` のときは行を蓄積して REPL を実行します。
- 端末・乱数補助: `NwccTermRaw()` / `NwccTermRestore()` / `NwccInkey()` / `NwccSleep(sec)` / `NwccRandom()` / `NwccClrScreen()`。

#### 式文法 `NwccExpr`

利用側の文法に `expr = NwccExpr ;` と書くと、次の優先順位付きの式を解析できます。

- 優先順位（低い順）: `||`/`or` → `&&`/`and` → 比較（`<=`, `>=`, `!=`, `==`, `<>`, `<`, `>`, `=`）→ `+ -` → `* / % div mod` → 単項 `+ - ! not` → 括弧
- 数値（`FNUM`/`NUM`）、識別子（変数）、`true`/`false` に対応します。
- 式木は `NwccExprRoot()`、評価値は `NwccExprEvalRoot(&err)` / `NwccExprValue(node, &err)` で取得します。
- 変数は `NwccExprVarSet(name, v)` / `NwccExprVarGet(name, &v)` / `NwccExprVarsClear()` で管理します。
- `NwccExprReset()` は式ビルダの状態を初期化し、前回の式木を解放します。同じ文法で複数回 `NwccExpr` を使う場合は、各回の前に呼び出してください。評価の再帰深さは 4096 までで、それを超える式は `err` を 1 にしてエラーになります（テンプレートの `sc_run` は `Program()` の後に `NwccExprReset()` を呼んで最後の式木も解放します）。
- `%`/`mod` は整数剰余、`&&`/`||` は両辺を評価します（短絡評価なし）。
- 数値式専用です。文字列や言語固有の組み込み関数が必要な場合は、自前の式規則を書くか `NwccExprPrimary` を参考に拡張してください。

次は「`IF` を大小無視で読み、変数 `ans` を含む式を評価する」例です。

```c
</
static int IfKeyword(void) { return NwccKeyword("if"); }
static int InitVar(void) { NwccExprVarSet("ans", 2.0); return 0; }
/>
Target C;
Suffix ex;
Syntax Main;
Main = InitVar IfKeyword NwccExpr </
    int err = 0; double v = NwccExprEvalRoot(&err);
    if (err) ErrorStop("evaluation failed");
    fprintf(pr, "ans * 3 + 1 = %g\n", v);
/> Eof ;
```

`sample.n` として保存して実行:

```sh
$NWCC_ROOT/nwcc2 sample.n
cc -std=c99 -I "$NWCC_ROOT" -o sample sample.c "$NWCC_ROOT/nwcclex.c"
printf 'IF ans * 3 + 1' > x.ex
./sample x.ex
```

```text
ans * 3 + 1 = 7
```

### 5.11 再利用ヘッダ `nwcc_rt.h`

`nwcc_rt.h` はヘッダオンリーの再利用ライブラリです。nwcc2 が生成するコードから独立して使うことも、生成パーサのランタイムから使うこともできます。

- アリーナ: `NwccArena`, `NwccArenaInit`, `NwccArenaAlloc`, `NwccArenaStrdup`, `NwccArenaFree`
- AST: `NwccNode`, `NwccNodeNew`, `NwccNodeInt`, `NwccNodeNum`, `NwccNodeStr`, `NwccNodeSym`, `NwccNodeOp`, `NwccNodeListNew`, `NwccNodeAdd`
- 動的値: `NwccValue`, `NwccValNil`, `NwccValBool`, `NwccValNum`, `NwccValStr`, `NwccValNode`
- REPL 継続判定: `NwccReplNeedMore(buf, "(", ")")`
- 優先順位付き数式評価: `NwccOpInfo` の表とトークンコールバックを `NwccExprConfig` に渡し、`NwccExprEval(&cfg, &err)` を呼びます。

最小の利用例:

```c
#include <stdio.h>
#include "nwcc_rt.h"

typedef struct { int i; } Ud;
static NwccExprToken toks[] = {
    {1, NULL, 1}, {2, "+", 0}, {1, NULL, 2}, {2, "*", 0}, {1, NULL, 3}, {0, NULL, 0}
};
static int nexttok(void* ud, NwccExprToken* out) {
    Ud* u = (Ud*)ud;
    if (toks[u->i].kind == 0) return 0;
    *out = toks[u->i++];
    return out->kind;
}
static double bin(void* ud, const char* op, double a, double b) {
    (void)ud; return op[0] == '+' ? a + b : a * b;
}
int main(void) {
    NwccOpInfo ops[] = { {"+", 1, 0, 0}, {"*", 2, 0, 0} };
    Ud u = {0};
    NwccExprConfig cfg;
    int err = 0;
    cfg.ops = ops; cfg.nops = 2; cfg.next = nexttok; cfg.ud = &u;
    cfg.apply_bin = bin; cfg.apply_unary = NULL;
    printf("%g\n", NwccExprEval(&cfg, &err));
    return err;
}
```

```sh
cc -std=c99 -I "$NWCC_ROOT" -o rt rt.c
./rt
```

```text
7
```

---

### 5.12 nwcc2 の追加機能（チェック・診断・位置・RECOVER・ツール）

詳細は `nwcc2仕様書.md` の 12 章を参照してください。ここでは使い方の要点だけを示します。

#### 文法チェック `--check`

```sh
$NWCC_ROOT/nwcc2 --check grammar.n
```

- 間接左再帰はエラー（出力なし、終了コード 1）。`indirect left recursion at line N: P -> Q -> P` と表示します。
- 未参照規則、未定義の規則/C ヘルパー、未定義のエントリ規則を警告します。
- 空になり得るループ本体は通常の生成時にも警告します。

#### 診断メッセージと位置情報

- エラーは最遠失敗位置の行・列とキャレットで表示され、`"b" is missing (expected one of: "b", "c") [rule: Main]` のように期待トークンと規則スタックを含みます。
- アクションから `NwccTokLine` / `NwccTokCol`（直前トークンの位置）、`NwccRuleName()` / `NwccRuleLine()`（実行中の規則と最初のトークン位置）、`NwccPosLineCol(pos, &line, &col)` を使えます。

#### 複数エラー回収 `RECOVER`

```text
Main = { stmt } Eof ;
stmt = RECOVER(good, ";") ;
good = "ok" ";" ;
```

`RECOVER(Term, "同期1", ...)` は `Term` が失敗すると診断を出力して同期文字列まで（文字列リテラル内は無視して）読み飛ばし、解析を続けます。入力末尾では回収せず失敗を返すので `{ ... }` の終了条件になります。同期文字列は 1 つ以上（最大 32 個、各 1〜255 バイト）必要で、入れ子の `RECOVER` や同期文字列のない `RECOVER(Term)` は生成時にエラーになります。回収したエラー数は `NwccErrorCount` に入り、`NwccMain()` は 1 を返します（ファイル/stdin 入力時はそのまま終了コードになります）。

#### `Operators` と `NoActionCommit`

```text
Operators "<=", "<", "=", "+", "and";
Suffix in, out;
Syntax Main;
Main = { OP } Eof ;
```

- `Operators` で登録した演算子は組み込み字句 `OP` が最長一致（英数字で終わる語は単語境界つき）で読み、`TOKEN` に格納します。`Suffix` の前か `Syntax ...;` の後に書きます。
- `NoActionCommit;` を置くと、アクション実行による枝のコミットを無効化します（副作用後にバックトラックしたい場合）。

#### トレースとカバレッジ

```sh
./parser --trace-tokens input.in
./parser --trace-backtrack input.in
./parser --coverage input.in
```

#### テンプレート・整形・テストランナ

```sh
$NWCC_ROOT/nwcc2 new calcapp --template calc   # _rt.h / _rt.c 付きの動く電卓言語
$NWCC_ROOT/nwcc2 fmt -i --col 40 grammar.n    # 単一行アクションの列を揃える
$NWCC_ROOT/nwcc2 test grammar.n tests         # golden test
```

`nwcc2 test` は `tests/` の `<base>.<入力拡張子>` を `parser -` で実行し、`<base>.expected`（標準出力一致）または `<base>.err`（標準エラーに含まれる文字列）で判定します。文法ファイルと同じベース名の `<grammar-base>_rt.c` は自動で追加リンクします。

## 6. 言語を実際に作る手順（組み合わせ編）

ここでは「機能をどう組み合わせて言語にするか」を、実際に動く電卓言語 `calc` を完成させながら説明します。

### 6.1 設計のチェックリスト

言語を作る前に、次の項目を決めておきます。

| 決めること | 選択肢 | 使う機能 |
|------------|--------|----------|
| コンパイラかインタプリタか | 直接 C コード生成 / AST 実行 / 式ルール再利用 | `pr` + `fprintf` / ランタイム C / `NwccExpr` |
| 入力と出力の拡張子 | `.src` → `.c`、`.bas` など | `Suffix in, out;` または `Suffix in;` |
| 字句 | 空白、コメント、キーワード、文字列、数値 | `Space`, `Comment`, `BlockComment`, `Keywords`, 組み込み字句 |
| 文法 | 文の種類、式の優先順位、制御構文 | 規則定義 `Name = ... ;`、`[ ]`、`{ }`、`\|` |
| 意味処理 | コード出力 / AST 構築 / 直接評価 | アクション、型付き規則、`NwccExpr`、ランタイム C |
| 対話実行 | ファイルのみ / REPL | 出力サフィックスを空にする、`NwccRunSource` |
| エラー処理 | 最遠失敗、メッセージ上書き、エラー時アクション | `NwccNoteError`, `ErrorStop`, `! "..."`, `</! ... />` |
| 複数ファイル化 | 文法の分割、複数パーサのリンク | `Include`, `Static`, `Context` |

### 6.2 機能の組み合わせ早見表

| 実現したいこと | 使う機能 | 注意点 |
|----------------|----------|--------|
| キーワードを識別子と分ける | `Keywords "let", "if";` | 登録語は `ID` から外れる。大文字小文字は区別される |
| 大小無視のキーワード | `NwccKeyword` / `NwccKeywordPeek` | `COMP` は大小文字を区別する |
| 演算子の最長一致 | `NwccOpMatch` / `NwccOpPeek` | 配列は `NULL` 終端にする |
| 式の優先順位 | EBNF の階層規則、または `NwccExpr` | `NwccExpr` は数値式専用。複数回使うなら `NwccExprReset()` |
| 値を返す規則 | 型付き規則 `Rule : Type = ... ;` とラベル `x:Rule` | 型付き規則は使用前に定義する |
| 字句を保存する | `NwccSliceFromToken()` / `NwccSliceFree` | `TOKEN` は入れ子の解析で上書きされる |
| 実行時処理を分離する | ランタイム `.c` / `.h` を作り、先頭アクションで include | Makefile でランタイムもコンパイルする |
| ランタイムから生成規則を呼ぶ | ランタイムヘッダに `int Program(void);` を宣言 | 生成規則名はそのまま使う |
| ファイル実行と REPL を両立する | `Suffix in;` + `NwccRunSource`、または `RdFp == stdin` 判定 | REPL では `ErrorStop` がプロセスを終了することに注意 |
| エラーを利用者向けにする | `ErrorFlg` / `MESG` / `NwccGetErrorMsg` / `ErrorStop` | `ErrorStop` は出力ファイルを削除して終了する |
| 文法を分割する | `Include "file.n";` | 単独行のテキスト展開。相対パスはインクルード元基準 |
| 複数言語を 1 バイナリにまとめる | `Static;` / `Include` | 規則関数名の衝突を避ける |
| C99 でビルドする | `Target C;` | `nwcclex.c` も C コンパイラでビルドする |

### 6.3 実践: 電卓言語 `calc` を完成させる

#### 6.3.1 仕様

- 入力ファイル拡張子は `.calc`。出力ファイルは作らない（`Suffix calc;`）。
- 引数なしで起動すると REPL。引数にファイルを渡すと一括実行。
- 文は `let 名前 = 式 ;` と `print 式 ;`。
- `#` から行末までコメント。
- 式は `NwccExpr` をそのまま利用する（`+ - * / %`、比較、論理、括弧、変数）。
- 変数はグローバルに保持し、REPL では行をまたいで残る。
- 構文エラー・評価エラーは表示して REPL を継続する。

#### 6.3.2 ファイル構成

```text
calc/
├── calc.n        # 文法とアクション
├── calc_rt.h     # ランタイムの宣言と生成規則 Program の宣言
├── calc_rt.c     # ファイル/REPL ドライバ、変数保存、評価結果の出力
└── Makefile
```

#### 6.3.3 文法 `calc.n`

```c
</
#include "calc_rt.h"
/>
Target C;
Comment "#";
Keywords "let", "print";
Suffix calc;
Syntax Run;

Run = </ CalcRunSource(); /> ;
Program = { stmt } Eof ;
stmt = "let" ID </ CalcLetName(); /> "=" expr ";" </ CalcLetStore(); />
     | "print" expr ";" </ CalcPrintValue(); />
     ;
expr = </ NwccExprReset(); /> NwccExpr ;
```

ここで重要なのは次の点です。

- `Keywords "let", "print";`: `ID` が `let` / `print` を識別子として消費しないようにします。
- `Syntax Run;` と `Run = </ CalcRunSource(); /> ;`: エントリ規則は `Run` にし、実際の解析はランタイムから `Program()` を呼びます。こうすると、生成されたパーサ自身の `main` に REPL/ファイルのループを任せつつ、解析単位をランタイム側で制御できます。
- `ID </ CalcLetName(); />`: `TOKEN` は直後の `expr` 解析で上書きされるので、変数名はここで `CalcLetName()` にコピーさせます。
- `expr = </ NwccExprReset(); /> NwccExpr ;`: 文ごとに式ビルダを初期化してから `NwccExpr` を呼びます。

#### 6.3.4 `calc_rt.h`

```c
#ifndef CALC_RT_H
#define CALC_RT_H

#include <stddef.h>
#include "nwcc.h"
#include "nwcclex.h"

int Program(void);
void CalcRunSource(void);
void CalcLetName(void);
void CalcLetStore(void);
void CalcPrintValue(void);

#endif
```

`Program` は生成された規則関数です。ランタイム（別の翻訳単位）から呼ぶため、ここでプロトタイプ宣言します。

#### 6.3.5 `calc_rt.c`

```c
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "calc_rt.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static NwccSlice calc_name;
static int calc_have_name = 0;

static void calc_init(void* ud)
{
    (void)ud;
    NwccExprVarsClear();
    NwccExprReset();
}

static void calc_run(char* buf, size_t len, void* ud)
{
    FILE* f;
    FILE* save;
    (void)ud;

    f = fmemopen(buf, len, "r");
    if (f == NULL) {
        fprintf(stderr, "calc: cannot open input buffer\n");
        return;
    }
    save = RdFp;
    RdFp = f;
    ErrorFlg = 0;
    MESG = NULL;
    NwccResetErrors();
    Program();
    if (ErrorFlg)
        fprintf(stderr, "calc: syntax error: %s\n",
                NwccGetErrorMsg() ? NwccGetErrorMsg() : "parse error");
    RdFp = save;
    fclose(f);
}

static int calc_more(const char* buf, size_t len, void* ud)
{
    size_t i = len, j = 0;
    (void)ud;

    while (i > 0 && (buf[i - 1] == ' ' || buf[i - 1] == '\t' ||
                     buf[i - 1] == '\r' || buf[i - 1] == '\n'))
        i--;
    if (i == 0) return 0;
    while (j < len && (buf[j] == ' ' || buf[j] == '\t')) j++;
    if (j < len && buf[j] == '#') return 0;
    return buf[i - 1] != ';';
}

void CalcRunSource(void)
{
    NwccSourceHooks h;
    memset(&h, 0, sizeof(h));
    h.init = calc_init;
    h.need_more = calc_more;
    h.run = calc_run;
    h.banner = "calc  (Ctrl-D で終了)\n";
    h.prompt = "calc> ";
    NwccRunSource(&h);
}

void CalcLetName(void)
{
    if (calc_have_name) NwccSliceFree(&calc_name);
    calc_name = NwccSliceFromToken();
    calc_have_name = 1;
}

void CalcLetStore(void)
{
    int err = 0;
    double v = NwccExprEvalRoot(&err);

    if (err) {
        fprintf(stderr, "calc: cannot evaluate expression\n");
    } else if (calc_have_name) {
        NwccExprVarSet(calc_name.ptr ? calc_name.ptr : "", v);
    }
    if (calc_have_name) {
        NwccSliceFree(&calc_name);
        calc_have_name = 0;
    }
}

void CalcPrintValue(void)
{
    int err = 0;
    double v = NwccExprEvalRoot(&err);

    if (err) {
        fprintf(stderr, "calc: cannot evaluate expression\n");
        return;
    }
    printf("%g\n", v);
}
```

補足:

- `NwccRunSource` はファイル実行時、`RdFp` を読み終えて閉じたうえで `run` を呼びます。`calc_run` はバッファを `fmemopen` して一時的に `RdFp` に設定し、解析後に元へ戻します。
- glibc で `-std=c99` を使うと `fmemopen` の宣言が見えないため、`_GNU_SOURCE` を先頭で定義しています。
- REPL の継続判定 `calc_more` は、末尾が `;` で終わっていなければ次の行を読む簡易な実装です。コメントだけの行・空行は即実行します。
- 構文エラーは `Program()` の後に `ErrorFlg` と `NwccGetErrorMsg()` を見て表示し、REPL を終了させません。

#### 6.3.6 `Makefile`

```make
NWCC ?= $(NWCC_ROOT)/nwcc2
RUNTIME ?= $(NWCC_ROOT)/nwcclex.c
INCLUDES = -I$(NWCC_ROOT)
CC ?= cc

calc: calc.o nwcclex.o calc_rt.o
	$(CC) -o calc calc.o nwcclex.o calc_rt.o

calc.c: calc.n
	$(NWCC) calc.n

calc.o: calc.c calc_rt.h
	$(CC) $(INCLUDES) -std=c99 -c calc.c -o calc.o

calc_rt.o: calc_rt.c calc_rt.h
	$(CC) $(INCLUDES) -std=c99 -c calc_rt.c -o calc_rt.o

nwcclex.o: $(RUNTIME)
	$(CC) $(INCLUDES) -std=c99 -c $(RUNTIME) -o nwcclex.o

test: calc
	printf 'let x = 2 + 3 * 4;\nprint x;\n' > t.calc
	./calc t.calc

clean:
	rm -f calc calc.c calc.o calc_rt.o nwcclex.o t.calc
```

#### 6.3.7 ビルドと実行

`calc/` ディレクトリで、`NWCC_ROOT` を環境変数として渡してビルドします。

```sh
export NWCC_ROOT=/path/to/nwcc2/nwcc2
cd calc
make
```

`make` の出力例（`$NWCC_ROOT` は実際の絶対パスに展開されます）:

```text
$NWCC_ROOT/nwcc2 calc.n
cc -I$NWCC_ROOT -std=c99 -c calc.c -o calc.o
cc -I$NWCC_ROOT -std=c99 -c $NWCC_ROOT/nwcclex.c -o nwcclex.o
cc -I$NWCC_ROOT -std=c99 -c calc_rt.c -o calc_rt.o
cc -o calc calc.o nwcclex.o calc_rt.o
```

ファイル実行:

```sh
printf 'let x = 2 + 3 * 4;\nprint x;\nprint x / 7;\n' > t.calc
./calc t.calc
```

```text
14
2
```

REPL:

```text
$ ./calc
calc  (Ctrl-D で終了)
calc> let x = 2 + 3 * 4;
calc> print x;
14
calc> print nope;
calc: cannot evaluate expression
calc> print x / 7;
2
calc>
```

（入力の最後で Ctrl-D を押すと終了します。）

テスト:

```sh
make test
```

#### 6.3.8 この例で組み合わせている機能

| 実現していること | 使っている機能 |
|------------------|----------------|
| C99 でビルド | `Target C;` + `cc -std=c99` |
| `#` コメント | `Comment "#";` |
| 予約語 `let` / `print` を識別子から切り離す | `Keywords "let", "print";` |
| `.calc` ファイル実行と REPL | `Suffix calc;`（出力サフィックスなし）＋ `NwccRunSource` |
| 文の繰り返し | `Program = { stmt } Eof ;` |
| 文の選択 | `stmt = ... \| ... ;` |
| 変数名を式解析前に保存 | `ID </ CalcLetName(); />` と `NwccSliceFromToken` |
| 式の解析と評価 | `NwccExpr` + `NwccExprReset` + `NwccExprEvalRoot` |
| 変数表 | `NwccExprVarSet` / `NwccExprVarsClear` |
| ランタイムとの分離 | 先頭アクションで `#include "calc_rt.h"`、別ファイルをオブジェクトとしてリンク |
| ランタイムから生成規則を呼ぶ | `calc_rt.h` の `int Program(void);` |
| ファイル実行と REPL の共通化 | `NwccRunSource`（`init` / `need_more` / `run` / `banner` / `prompt`） |
| 構文エラー表示と継続 | `ErrorFlg` + `NwccGetErrorMsg()`（`ErrorStop` を呼ばない） |

#### 6.3.9 拡張のしかた

たとえば `if` 文や `while` 文を足す場合は、次の順で追加します。

1. `Keywords` に `"if"`, `"then"`, `"while"`, `"do"`, `"end"` などを追加する。
2. `stmt` に `if_stmt` / `while_stmt` の選択肢を追加し、対応する EBNF 規則を書く。
3. 条件式の評価結果をランタイム側の変数・フラグに渡すアクションを追加する。条件式には `NwccExpr` を再利用できる。
4. `if` / `while` の実行を C ランタイム側で行うか、AST ノードを作って実行する場合はノード型と実行ルーチンを追加する。
5. テストを追加し、`make test` で確認する。

値を返す複雑な規則が必要になったら型付き規則とラベル捕捉（5.4 節）を使い、複数の言語を 1 つの実行ファイルにまとめる場合は `Static;` と `Context;`（5.5 節）を検討してください。

### 6.4 コード生成器を作る場合

コード生成器では、`Suffix 入力, 出力;` とし、アクションで `pr` に変換先のコードを書きます。生成コードには標準ヘッダが自動で入らないため、必要な `#include` や `main` の骨組みもアクションで出力します。

次は `print "文字列";` を C に変換する最小例です。

```c
Target C;
Suffix src, c;
Syntax Main;
Main = </ fprintf(pr, "#include <stdio.h>\nint main(void)\n{\n"); />
       { "print" CSTRINGS ";" </ fprintf(pr, "  printf(\"%%s\\n\", \"%s\");\n", TOKEN); /> }
       Eof
       </ fprintf(pr, "  return 0;\n}\n"); /> ;
```

この文法を `mg.n` として保存します。

入力 `hello.src`:

```c
print "hello";
```

実行と生成結果:

```sh
$NWCC_ROOT/nwcc2 mg.n
cc -std=c99 -I "$NWCC_ROOT" -o mg mg.c "$NWCC_ROOT/nwcclex.c"
printf 'print "hello";\n' > hello.src
./mg hello.src
cat hello.c
```

```c
#include <stdio.h>
int main(void)
{
  printf("%s\n", "hello");
  return 0;
}
```

```sh
cc -o hello hello.c
./hello
```

```text
hello
```

ポイント:

- 出力ファイル名は `Suffix src, c;` により `hello.src` → `hello.c` になります。標準出力へリダイレクトするのではなく、生成ファイルを開いて `pr` に書く点に注意してください。
- `fprintf(pr, ...)` の書式文字列の中で `%` を出したいときは `%%`、バックスラッシュを出したいときは二重に書きます。
- `CSTRINGS` の `TOKEN` をそのまま生成 C の文字列に埋め込むとエスケープが崩れることがあります。実用的なコンパイラでは、文字列リテラルを C 用に再エスケープするヘルパを用意してください（`example/tiny-pascal/` の `ParsePascalString()` が例です）。
- 複数の文を出力する場合も、`Main` の先頭・末尾のアクションでヘッダと `main` の外枠を出すと構成しやすくなります。より本格的な例は `docs/tiny-pascal作成手引き書.md` を参照してください。

### 6.5 AST インタプリタを作る場合

AST インタプリタでは、アクションでノードを組み立て、ランタイムが木を走査して実行します。

1. ランタイム側にノード型と評価関数を定義する（`runtime.h` / `runtime.c`）。
2. 先頭アクションで `#include "runtime.h"` し、ランタイムから呼ぶ生成規則のプロトタイプを宣言する。
3. 各文法規則のアクションで、現在のリストにノードを追加する（`TfNode` / `BkNode` などの方式）。
4. `Main` はランタイムのドライバを呼び出し、ドライバが `Program()` などの生成規則を呼んで AST を作り、評価する。
5. REPL が必要なら、`RdFp == stdin` を判定するか `NwccRunSource` を使う。

実装時の注意:

- アクションは実行した時点でコミットされます。バックトラックで別の枝を試す可能性がある場所では、アクションを検証の後ろに置くか、先読み `&` / `!` を使います。
- アクションだけの規則は常に成功扱いです。ループの終了判定には、失敗を返す C ヘルパ（例: `TsItemStart`）を先頭に置きます。
- 入れ子の解析を呼ぶ前に `TOKEN` の値をコピーします。
- 式の左辺・演算子・単項演算子などの一時状態は、入れ子の呼び出しで上書きされないよう保存・復元スタックを持ちます。
- 文字列やベクタなど言語固有の値まで扱う場合は、`NwccExpr` ではなく自前の式規則を書きます。

具体的な実装は `example/tiny-basic/`、`example/tiny-forth/`、`example/tiny-scheme/`、`example/macro-scheme/` を参照してください。
既存の評価器にマクロのような構文を追加する例は、7.1 節の `macro-scheme` を参照してください。

### 6.6 REPL とファイル実行を両立させる

生成パーサの `main` は次のように動作します。

- `OutputSuffix` が空で引数なし → `RdFp = stdin`, `pr = stdout`, `NwccIsRepl = 1` で `NwccMain()` を呼ぶ。
- 入力ファイルあり → `OutputSuffix` がある場合は入力拡張子を確認して `RdFp` を開き、`OutputSuffix` があれば対応する出力ファイルを開いて `NwccMain()` を呼ぶ（`OutputSuffix` が空なら拡張子チェックはせず `pr = stdout`）。
- `-` → 標準入力を一時ファイルへ読み込んで `RdFp` に設定する。
- `--trace` → `NwccTrace = 1` にして規則の入退場を標準エラーへ出す。

インタプリタ側では、次のどちらかで REPL を扱います。

1. `RdFp == stdin`（または `NwccIsRepl`）を判定し、REPL ループを自分で書く。
2. `NwccRunSource(&hooks)` を使い、ファイル実行と REPL の行蓄積を共通化する。

REPL では、1 行の解析に失敗してもプロセスを終了させたくないので、アクション内で `ErrorStop` を呼ぶ代わりに `ErrorFlg` / `MESG` / `NwccGetErrorMsg()` を確認してメッセージを出す方法が便利です（6.3 節の `calc` がこの形です）。`ErrorStop` は出力ファイルを削除して `exit(1)` するため、ファイル実行専用のエラー処理に向いています。

---

## 7. 実装パターンと同梱サンプル

`example/` には 5 つの言語実装があります。文法の書き方とランタイムの分け方を学ぶ材料として使えます。

| ディレクトリ | 方式 | 主なファイル | 特徴 |
|--------------|------|--------------|------|
| `example/tiny-basic/` | AST インタプリタ + REPL | `tiny-basic.n`, `basic_runtime.c`, `basic_runtime.h` | 動的型、配列、行単位エラー復帰。旧 BASIC→C コンパイラ版は `tiny-basic-compiler.n` |
| `example/tiny-forth/` | AST インタプリタ + REPL | `tiny-forth.n`, `tf_runtime.c`, `tf_runtime.h` | スタック型、`[ ]` 中置式、単語定義 |
| `example/tiny-pascal/` | 直接コード生成（Pascal → C） | `tiny-pascal.n`, `hello.pas` | 先頭アクションに C ヘルパ、配列・文字列・ランタイム出力 |
| `example/tiny-scheme/` | AST インタプリタ + REPL | `tiny-scheme.n`, `ts_parser.c`, `ts_runtime.c` | S 式、`Val*` 評価器、`ts_parser.c` がトークン処理と AST 構築を担当 |
| `example/macro-scheme/` | AST インタプリタ + REPL | `macro-scheme.n`, `ts_parser.c`, `ts_runtime.c` | tiny-scheme に Common Lisp 風マクロ (`defmacro` / `macrolet`) を追加 |

各 example の基本的な使い方（リポジトリのルートから実行）:

```sh
(cd example/tiny-basic && make && ./tiny-basic tests/hello.bas && make test)
(cd example/tiny-forth && make && ./tiny-forth hello.4th && make test)
(cd example/tiny-pascal && make && ./tiny-pascal hello.pas && g++ -o hello hello.c && ./hello && make test)
(cd example/tiny-scheme && make && ./tiny-scheme hello.scm && make test)
(cd example/macro-scheme && make && ./macro-scheme testmacro.scm && make test)
```

各 example の `README.md` / 使用手引書 / 仕様書に、対応する言語サブセットとテストの詳細があります。ゲーム類は `example/*/games/` にあり、`shooter.md` に操作方法と実装メモがあります。

### 7.1 macro-scheme のマクロ拡張

`example/macro-scheme/` は `example/tiny-scheme/` を複製し、文法ファイルを `macro-scheme.n`、実行ファイルを `macro-scheme` に名前を変えたうえで、ランタイム `ts_runtime.c` に Common Lisp 風のマクロ機能を追加したサンプルです。`nwcc2` の文法自体は `Main = </ TsMain(); /> ;` のままで、Scheme の式は `ts_parser.c` のトークンマッチャが `Val*` として読み、`ts_runtime.c` の評価器が評価します。既存の AST インタプリタに言語機能を追加する例として使えます。

追加されている構文と手続き:

- `defmacro` / `define-macro`: `(defmacro 名前 ラムダリスト 本体...)`。Common Lisp 風のラムダリスト (`&optional` / `&rest` / `&body` / `&key` / `&aux` / `&whole` / `&environment`、分割代入、ドキュメント文字列) を使えます。
- `macrolet`: レキシカルスコープのローカルマクロ。
- `macroexpand` / `macroexpand-1` / `macro-expand`: マクロ展開の確認用。`macro-expand` は `macroexpand` の別名。
- `gensym`: `(gensym)` または `(gensym "prefix")` で一意なシンボルを生成。

実装の要点:

- マクロは `V_PROC` に `is_macro` フラグを立てた値として表現し、`#<macro 名前>` と表示します。
- `ts_eval()` は特殊形式を判定した後、関数適用の前に対象演算子がマクロなら `macro_apply()` で未評価の引数フォームを束縛して本体を評価し、得られた展開結果を `expr` に入れて同じ `continue` ループで評価します。このため展開後も末尾位置が保たれます。
- マクロのパラメータ束縛は Common Lisp のラムダリスト用 `cl_bind_lambda_list()` が行い、通常の Scheme クロージャ用 `bind_params()` とは分離されています。
- マクロ本体は展開時に評価されます。本体から補助関数を呼ぶ場合は、その関数をマクロ使用前に定義しておきます。
- 一括展開フェーズはなく、関数本体にあるマクロ呼び出しはその関数が呼ばれるたびに再展開されます。

簡単な例:

```scheme
(defmacro my-when (test &body body)
  `(if ,test (begin ,@body)))

(my-when #t (display "yes") (newline))
```

ビルドとテスト:

```sh
cd example/macro-scheme
make
./macro-scheme testmacro.scm
make test          # hello / feats / inkey / tco / gc / testmacro / macro-examples
```

`make test` は `testmacro.scm` でマクロ機能を確認し、ルートの `make test` では `example: macro-scheme` として同じテストが実行されます。`testall.scm` の出力は `tiny-scheme` と一致します。`macro-examples.scm` には macro-scheme ならではの例題 11 本（`my-or`、`defrecord`、`macrolet`、`aif`、`while` など）を収録しています。

制限: 衛生マクロ (`define-syntax` / `syntax-rules`) は未対応です。特殊形式と同名のマクロは定義できません（評価器が特殊形式を先に判定します）。`&environment` は `nil` を束縛するプレースホルダで、`&key` の未知キーワードは無視されます。

詳細は `example/macro-scheme/README.md` と `example/macro-scheme/macro-scheme使用手引書.md` を参照してください。

---

## 8. エラーとトラブルシューティング

### 8.1 文法のコンパイル時エラー

エラーは `# 行:列 : error... メッセージ` と該当行・キャレットで表示され、未完成の出力ファイルは削除されます。

左再帰（`Main = Main "x" ;`）:

```text
# 3:12 : error... left recursion in rule Main
    Main = Main "x" ;
               ^
```

型付き規則を定義より前に使用した場合:

```text
# 5:55 : error... typed rule must be defined before use: Later
    Later : long = NUM </ _nwcc_result = atol(TOKEN); /> ;
                                                          ^
```

`Include` 先が見つからない場合:

```text
# 6:1 : error... cannot open include file: missing.n
```

重複規則（`Target C; Suffix in; Syntax Main; Main = A ; A = "b" ;` の後に `A = "c" ;` を続けた場合）:

```text
# 5:4 : error... duplicate rule: A
    A = "c" ;
       ^
```

### 8.2 生成パーサの実行時エラー

```c
Target C;
Suffix in, out;
Syntax Main;
Main = "a" Eof ;
```

入力 `zzz`:

```text
# 1:1 : error... "a" is missing [rule: Main]
    zzz
    ^
```

- 終了コードは 1 です。
- 出力ファイル（例: `bad.out`）はエラー時に削除され、途中までの出力は残りません。
- `! "メッセージ"` を Factor の直後に付けると、その因子の失敗メッセージを上書きできます（例: `Main = "a" ! "a が必要です" ;`）。
- 最も遠い失敗位置のメッセージが表示されます（バックトラック中に試した枝の失敗は、より深い位置のものを優先）。
- `</! ... />` を Factor の直後に付けると、その Factor が失敗したときに実行されるアクションを書けます。

### 8.3 よくあるビルド・実行エラー

| 症状 | 原因と対処 |
|------|-----------|
| `nwcc.h: No such file or directory` | `cc` に `-I "$NWCC_ROOT"` を渡していない |
| `undefined reference to NwccMain` / `main` 関連 | 生成 `.c` と一緒に `$NWCC_ROOT/nwcclex.c` をリンクしていない |
| `input file must be *.in : ...` | `OutputSuffix` があるときに入力拡張子が `Suffix` の入力拡張子と不一致（`-` を使うか拡張子を合わせる。`-o` または `OutputSuffix` を空にして回避可） |
| `input/output suffix error a == a` | `Suffix in, in;` のように入力と出力の拡張子が同じ。異なる値にする |
| `"x" is missing` が入力の途中で出る | 文法の順序・空白・リテラル境界（`"if"` は `if1` にマッチしない）を確認する |
| C コンパイルで C++ のエラーが出る | `Target C;` を付けて生成し直す。または `g++` でビルドする |
| 生成パーサが `stdin` からの入力を読めない | `./parser -` を使う。ファイル指定時は拡張子を `Suffix` に合わせる |
| `implicit declaration of function 'fmemopen'` 警告 | glibc で `-std=c99` を使う場合、`_GNU_SOURCE` を定義するか `-D_GNU_SOURCE` を付ける |
| 実行時エラーで REPL が終了してしまう | アクション内の `ErrorStop` をやめ、`ErrorFlg` / `NwccGetErrorMsg()` を確認して表示する |

### 8.4 デバッグの進め方

1. まず最小の文法で `nwcc2` → コンパイル → 実行を通す。
2. 規則を 1 つ追加するごとに生成・コンパイルし、`--trace` でどの規則まで進んだか確認する。
3. アクション内で値を確認したい場合は、`fprintf(stderr, ...)` で `TOKEN` や `ErrorFlg` を出す。
4. バックトラックが絡む問題は、アクションをコメントアウトして構文だけを試す。アクションはコミットを起こすため、構文の失敗と副作用の失敗を切り分ける。
5. 生成された `.c` を読み、期待した関数・プロトタイプ・エラー処理が出ているか確認する。

---

## 9. 既知の制限と注意点

- バックトラックは選択・省略・繰り返しで機能しますが、枝の中でアクションを実行するとその枝はコミット扱いになり後戻りしません。副作用を避けたい先読みには `&` / `!` を使ってください（先読み内のアクションは生成時に省略されます）。
- 左再帰は規則先頭の直接的な自己参照を生成時に検出します。間接左再帰は `--check` と通常生成時に規則先行グラフの循環としてエラーにしますが、nullable な規則呼び出しをまたぐ経路などは近似のため見逃す場合があります（実行時は `too deep nesting`）。
- 型付き規則は使用前に定義する必要があります。ラベル捕捉 `x:Rule` は型付き規則の呼び出し専用です。
- `Include "file.n";` は行頭単独行のテキスト展開です。アクション内に同じ形式の行があると展開対象になり得ます。
- `BlockComment` は設定したデリミタの非ネストのみです（`/* */` は従来どおりネスト対応）。
- `Keywords` に登録した語は `ID` で消費されなくなります（キーワードを識別子としても使いたい言語では別の字句を用意してください）。
- `J`, `JA` は未実装です。
- `TOKEN` は共有バッファです。入れ子の解析で上書きされるため、値が必要な場合は `NwccSliceFromToken()` でコピーするか、アクション内で退避してください。
- `Char` は `nwcclex.c` の内部変数で、ヘッダに宣言がありません。
- `STRINGS` はエスケープシーケンスを処理しません。C 文字列・文字リテラルのエスケープを扱う場合は `CSTRINGS` を使ってください。
- 生成パーサの再帰が深すぎる場合は `too deep nesting` で停止します。
- 文法ファイルの入力拡張子は既定で `Suffix` に一致する必要があります（`-o` を使えば任意拡張子の文法ファイルを扱えます）。
- `NwccExpr` は数値式専用で、`&&`/`||` は短絡評価しません。
- アクションだけの規則は常に成功します。失敗を返したい場合は C ヘルパ側で状態を持つか `ErrorStop` を使ってください。
- `ErrorStop` は出力ファイルを閉じて削除し、プロセスを終了します。REPL で継続したい場合は呼ばないでください。複数エラーを報告したい場合は `RECOVER(...)` を使います（実行済みアクションの副作用は戻りません）。

---

## 10. テストの実行

リポジトリ全体のテスト:

```sh
make test
```

出力の末尾:

```text
ok   nwcc2 new --template calc scaffolds a runnable interpreter
ok   NwccExpr evaluator rejects overly deep expression trees without crashing
ok   nwcc2 fmt aligns actions without changing generated C
ok   RECOVER reports multiple errors, skips to sync tokens and finishes
ok   nwcc2 test runs golden cases and detects mismatches
ok   nwcc2 fmt clamps or rejects --col values safely
ok   nwcc2 fmt -i replaces the grammar atomically without following a temp symlink
ok   nwcc2 test removes its temporary directory on generation failure
ok   RECOVER rejects missing/too-long/too-many sync strings and nesting at generation
ok   rule context survives nesting deeper than the 512-frame rule stack
ok   --runtime-dir resolves the executable found via PATH
ok   linter handles a 50000-rule left-recursion chain without stack overflow
-----
72 passed, 0 failed
```

`make test` は自己ホストの固定点一致（`nwcc.c` / `nwcclex.c` が再生成結果とバイト一致）、5 つの example（tiny-basic / tiny-forth / tiny-pascal / tiny-scheme / macro-scheme）、バックトラック・先読み・型付き規則・字句ディレクティブ・Include・scaffold、共通言語部品（`NwccExpr` 式文法・キーワード/演算子照合・`NwccRunSource`）、nwcc2 の追加機能（`--check` リンタ、診断・位置情報、トレース/カバレッジ、`Operators`、`NoActionCommit`、`RECOVER`、`fmt`、`test`、calc テンプレート）などの回帰テスト（全 72 項目）を含みます。

個別の example をテストする場合:

```sh
make -C example/tiny-basic test
make -C example/tiny-forth test
make -C example/tiny-pascal test
make -C example/tiny-scheme test
make -C example/macro-scheme test
```

`tiny-basic` の `make test` は `tiny-basic-compiler`（BASIC→C コンパイラ）経由のテストを実行します。インタプリタ本体のテストは `./tiny-basic tests/hello.bas` などで個別に実行できます。`tiny-scheme` は `hello.scm` / `feats.scm` / `inkey.scm` を実行します。`macro-scheme` は `testmacro.scm` でマクロ機能を検証し、`macro-examples.scm` は例題集です。詳しくは各 example の README を参照してください。

---

## 11. ファイル構成

```text
nwcc2/
├── nwcc.n              # nwcc2 自身の文法（生成器）
├── nwcclex.n           # 字句解析・実行時ライブラリ + 共通言語部品 (NwccExpr など) の生成元
├── nwcc.c / nwcclex.c  # 生成済みコード（自己ホスト。nwcclex.c は C99 互換）
├── nwcc.h / nwcclex.h  # 実行時ヘッダ
├── nwcc_rt.h           # 再利用ランタイム（アリーナ・AST・式評価など）
├── LICENSE
├── NOTICE
├── Makefile
├── README.md
├── bin/
│   └── nwcc2            # make でコピーされる実行ファイル
├── docs/
│   ├── nwcc2仕様書.md
│   ├── nwcc2使用手引書.md   # この文書
│   └── tiny-pascal作成手引き書.md
├── tests/
│   ├── Makefile
│   └── run_tests.sh
└── example/
    ├── macro-scheme/
    ├── tiny-basic/
    ├── tiny-forth/
    ├── tiny-pascal/
    └── tiny-scheme/
```

各 example は `nwcclex.c` / `nwcclex.h` / `nwcc.h` / `nwcc_rt.h` のコピーを持ち、それぞれの `Makefile` で生成・ビルドされます。

---

## 12. 関連資料

- `docs/nwcc2仕様書.md`: 文法、組み込み字句、実行時 API、生成コード構造の完全な仕様
- `docs/tiny-pascal作成手引き書.md`: コード生成方式の実装チュートリアル
- `README.md`: ビルド方法と概要
- `example/tiny-*/README.md`, `example/tiny-*/tiny-*仕様書.md`, `example/tiny-*/tiny-*使用手引書.md`: 実装例
- `example/macro-scheme/README.md`, `example/macro-scheme/macro-scheme使用手引書.md`: マクロ拡張の実装例
- `example/tiny-*/games/shooter.md`: ゲーム実装のメモ
- `nwcc_rt.h`: 再利用ランタイムの API 定義（コメント参照）
- `tests/run_tests.sh`: 機能仕様の実例集（正規の回帰テスト）
