# nwcc2

nwcc2 は、`.n` ファイルに記述した構文規則から C/C++ の再帰下降パーサを生成するコンパイラコンパイラです。nwcc2 自身も `nwcc.n` と `nwcclex.n` から生成されており、自己ホスト構成です。

## ビルド

```sh
make clean
make
```

生成された実行ファイルは `nwcc2` で、`bin/nwcc2` にコピーされます。リポジトリ全体のテストは `make test` で実行できます。`make check-fixed-point` で再生成結果がリポジトリの `nwcc.c`/`nwcclex.c` と一致するか確認でき、`make bootstrap` で 2 パスのブートストラップと固定点確認をまとめて実行できます。

## 使い方

```sh
./nwcc2 grammar.n
```

入力ファイルの拡張子は `Suffix` 宣言の第 1 引数と一致している必要があります。出力ファイル名は拡張子を第 2 引数に置換した名前になります。第 2 引数を省略 (`Suffix scm;`) した場合は出力ファイルは作成されず、`pr` は標準出力になります。

生成されたパーサのコンパイル例:

```sh
g++ -c -g grammar.c
g++ -c -g nwcclex.c -o nwcclex.o
g++ -o grammar grammar.o nwcclex.o
./grammar input.n
```

## 文法定義 (.n) の概要

```text
Comment "#";          // 追加の行コメント記号（任意・複数可）
</ ... C/C++ コード ... />
Suffix n, c;
Syntax Entry;
Entry = ... ;
```

- 先頭アクションは省略できます（必要な場合は先頭に `</ ... />` を置きます）。
- コメントは `//` と `/* ... */` が使用できます。`Comment "#";` で言語固有の行コメント記号を追加できます。
- 選択: `|`（失敗した枝は入力位置を復元して次の枝を試します）
- 連接: 空白区切り
- グループ: `( ... )`
- 省略: `[ ... ]`（失敗時は位置を復元して成功扱い）
- 繰り返し: `{ ... }`（失敗時は位置を復元して終了。先頭に `NOT("...")` で負の先読み可）
- リテラル: `"..."` / `'...'`
- 組み込み字句: `ID`, `WRD`, `NUM`, `FNUM`, `STRINGS`, `CSTRINGS`, `ANY`, `A`, `AN`, `N`, `SPACE`, `CR`, `C`, `Eof`, `NotEof` など
- 入出力制御: `UNTIL("...")`, `SKIP("...")`, `CHECK("...")`
- 先読み: `&Factor`（肯定）, `!Factor`（否定、`!("...")` と括弧で書く）
- 意味述語: `?{ C の条件式 }`（偽ならその枝を失敗させる）
- カット: `~`（以降はバックトラックしない）
- エラー処理: `! "メッセージ"` (エラーメッセージ), `</! ... />` (エラー時アクション)

- アクションは実行されるとその枝をコミット扱いにするため、実行後の失敗では他の枝を試しません。
  文法全体で自動コミットを無効にしたい場合は先頭アクションに `/* NWCC_NO_ACTION_COMMIT */` を書きます。
- 生成されるパーサのコマンドライン: `parser <source> [-o <output>] [--trace] [--trace-tokens] [--trace-backtrack] [--coverage] [--check]`。
  `-` を入力にすると標準入力から読み、`--trace` で規則の入退場、`--trace-tokens` でトークン、`--trace-backtrack` でバックトラックを標準エラーへ表示します。`--coverage` は規則ごとの実行回数と未実行規則を出力します。
  `OutputSuffix` が空で引数なしの場合は標準入力から REPL として動作します。
- 診断は最遠失敗位置の行・列とキャレットを表示し、`"a" is missing (expected one of: ...) [rule: ...]` のように期待トークン集合と規則スタックを含めます。
- 各非終端のプロトタイプは生成コードの先頭に自動出力されるため、先頭アクションの C 関数から後方の規則を呼べます。
- 型付き規則: `Expr : Node* = ... ;` のように戻り値型を書けます。関数内では `_nwcc_result` に値を設定し、呼び出し側では `e:Expr` でラベル捕捉できます（型付き規則は使用前に定義してください）。
- ディレクティブ: `Comment "#";`, `BlockComment "(*" "*)";`, `Space " \t\r\n";`, `Keywords "if", "then";`, `Operators "<=" "<" "+";`, `Target C;`, `Static;`, `Context;`, `NoActionCommit;`, `Include "file.n";`。
  `Target C;` で C99 コンパイラ向けコードを出力し、`Static;` で規則関数を static 化、`Context;` で全規則に `NwccCtx* _ctx` を渡します。`NoActionCommit;` はアクション実行による枝のコミットを無効化します。`Operators` で登録した演算子は組み込み字句 `OP` が最長一致（単語境界つき）で読みます。
- 組み込み字句に `HEXNUM`（0x...）、`BINNUM`（0b...）、`OP`（`Operators` 登録演算子）を追加。
- 位置情報: `NwccTokPos` / `NwccTokLine` / `NwccTokCol`（直前トークンの位置）、`NwccPosLineCol(pos, &line, &col)`、`NwccRuleName()` / `NwccRuleLine()` / `NwccRuleCol()`（実行中規則と最初のトークン位置）。
- `RECOVER(Term, ";", ...)`: 内部の `Term` が失敗したらエラーを報告して同期トークンまで読み飛ばし、解析を継続します（複数エラー報告用）。`NwccErrorCount` に回収したエラー数が入り、`NwccMain()` は 1 を返します。
- `nwcc2 --check grammar.n`: 出力を生成せず文法を検査します。間接左再帰（エラー）、未参照規則、未定義規則/C ヘルパー、空になり得るループ本体を警告します。
- `nwcc2 new <name>` で `.n`・Makefile・README の雛形を生成します。`--template calc`（`interpreter` も可）で式・変数・REPL 付きの電卓言語（`<name>_rt.h` / `<name>_rt.c` を含む）を生成します。`nwcc2 -o out.c grammar.grammar` のように任意拡張子の文法ファイルを扱えます。
- `nwcc2 fmt [-i] [--col N] grammar.n`: 単一行アクションの開始列を揃えます（アクション内容は不変）。
- `nwcc2 test grammar.n [cases-dir]`: 生成・コンパイルし、`<case>.in` 相当の入力に対する `<base>.expected`（標準出力一致）または `<base>.err`（標準エラーに含まれる文字列）で golden test を実行します。`<name>_rt.c` は自動で追加リンクします。
- `nwcc2 --runtime-dir` / `nwcc2 --cflags`: ランタイムの場所と `-I` フラグを表示します。
- 再利用ヘッダ `nwcc_rt.h` にアリーナ、AST ノード、動的値、REPL 継続判定、演算子優先順位付き数式評価器を同梱しています。
- 実行時ライブラリ `nwcclex.n` に共通言語部品を同梱しています: 呼び出すだけで優先順位付きの式を読める EBNF 規則 `NwccExpr`、大小無視キーワード照合 `NwccKeyword`、最長一致の演算子照合 `NwccOpMatch`、ファイル/REPL 共通ドライバ `NwccRunSource`、端末・乱数補助 (`NwccTermRaw` / `NwccTermRestore` / `NwccInkey` / `NwccSleep` / `NwccRandom` / `NwccClrScreen`)。

詳細は `docs/nwcc2仕様書.md` と `docs/nwcc2使用手引書.md` を参照してください。

## 例

`example/` に 4 つの例があります。各ディレクトリで `make` を実行するとビルドできます。

### Tiny Pascal compiler (`example/tiny-pascal/`)

Pascal から C へ変換するコンパイラです。

```sh
cd example/tiny-pascal
make
./tiny-pascal hello.pas
g++ -o hello hello.c
./hello
```

### Tiny BASIC interpreter (`example/tiny-basic/`)

BASIC インタプリタです。`tiny-basic.n` の EBNF 規則から生成したパーサが AST を組み立て、`basic_runtime.c` が解釈実行します。引数なしで起動すると REPL になります。旧コンパイラ版（BASIC → C）の文法は `tiny-basic-compiler.n` に保存してあります。

```sh
cd example/tiny-basic
make
./tiny-basic tests/hello.bas   # ファイル実行
./tiny-basic             # REPL (終了は EOF / Ctrl-D)
```

### Tiny Scheme interpreter (`example/tiny-scheme/`)

Scheme インタプリタです。実行本体は `ts_runtime.c`、トークン処理と AST 構築は `ts_parser.c` にあり、生成されるパーサは薄い文法ファイルのみです。

```sh
cd example/tiny-scheme
make
./tiny-scheme hello.scm
```

### Tiny Forth interpreter (`example/tiny-forth/`)

Forth 系のインタプリタです (tiny-basic と同じく EBNF 規則からパーサを生成し、AST を解釈実行します)。`tf_runtime.c` がスタック・プリミティブ・REPL を提供します。`make test` でテストスイート (`tests/*.4th` と `tests/*.expected` の照合) が走ります。

```sh
cd example/tiny-forth
make
./tiny-forth hello.4th   # ファイル実行
./tiny-forth             # REPL (終了は EOF / Ctrl-D)
make test
```

## ライセンス

Apache License, Version 2.0. 詳細は `LICENSE` および `NOTICE` を参照してください。
