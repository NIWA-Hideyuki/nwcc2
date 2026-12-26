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

入力ファイルの拡張子は `Suffix` 宣言の第 1 引数と一致している必要があります（`-o` 指定時、入力が `-` のとき、または出力拡張子を省略して `OutputSuffix` が空のときは検査されません）。出力ファイル名は拡張子を第 2 引数に置換した名前になります。第 2 引数を省略 (`Suffix scm;`) した場合は出力ファイルは作成されず、`pr` は標準出力になります。

生成されたパーサのコンパイル例:

```sh
g++ -c -g grammar.c
g++ -c -g nwcclex.c -o nwcclex.o
g++ -o grammar grammar.o nwcclex.o
./grammar input.n
```

## nwcc と nwcc2 の違い

nwcc2 は、nwcc の文法と生成方式（`.n` から再帰下降 C/C++ パーサを生成、自己ホスト、`nwcc.n` / `nwcclex.n`、`nwcc.h` / `nwcclex.h`）をそのまま引き継ぎ、言語を作る際の使い勝手を改善した派生版です。実行ファイルとコマンド名が `nwcc2` になっただけでなく、診断・終了コード・ランタイム API に変更があります。既存の `.n` 文法は原則そのまま使えますが、`OP` を規則名に使っている場合は改名が必要です（`RECOVER` は `(` を伴わない呼び出しなら規則名に使えますが、`RECOVER(...)` 構文と紛らわしいので避けるのが安全です）。

### ユーザから見た主な違い

| 観点 | nwcc | nwcc2 |
|------|------|-------|
| 実行ファイル / CLI | `nwcc` | `nwcc2`（`nwcc2 new`、`nwcc2 fmt`、`nwcc2 test` など） |
| 文法チェック | 生成しながら重複規則・直接左再帰を検査 | 間接左再帰は通常生成時もエラー。加えて `--check` で未参照規則、未定義規則/C ヘルパー、未定義エントリ規則、空になり得るループを警告（空ループは通常生成時も警告） |
| エラー表示 | 最遠失敗メッセージのみ。位置は現在位置 | 最遠失敗位置の行・列とキャレット、`expected one of: ...`、`[rule: ...]` を表示 |
| 位置情報 | なし（`LineNumber()` が毎回先頭から再走査） | `NwccTokLine/Col`、`NwccRuleName/Line/Col`、`NwccPosLineCol()`（行開始表＋二分探索） |
| 複数エラー報告 | 最初のエラーで `ErrorStop` | `RECOVER(Term, ";", ...)` でエラーを報告して同期トークンまで読み飛ばし、解析を継続。`NwccErrorCount` が増え、生成パーサは終了コード 1 |
| 演算子の字句 | リテラルを並べる順序管理、またはアクションから `NwccOpMatch` を呼ぶ | `Operators "<=", "<", "+";` 宣言と組み込み `OP` の最長一致（英数字終端は単語境界つき） |
| アクションのコミット | 先頭アクションに `/* NWCC_NO_ACTION_COMMIT */` | 文法ディレクティブ `NoActionCommit;` も使用可能 |
| トレース | `--trace`（規則の入退場） | `--trace` に加え `--trace-tokens`、`--trace-backtrack`、`--coverage` |
| 雛形生成 | `nwcc new <name>`（print 文のみ） | `basic` に加え `--template calc`（式・変数・REPL 付き電卓言語と `_rt.h` / `_rt.c` を生成） |
| 開発ツール | なし | `fmt`（単一行アクションの列揃え）、`test`（golden test ランナ）、`--runtime-dir`、`--cflags` |
| ビルド | `make` / `make test` | 加えて `make check-fixed-point` / `make bootstrap`。バイナリが無い初回は同梱ソースから stage0 を自動生成 |

### メリット

- 文法の間違いを生成前に見つけやすい（生成時の間接左再帰エラー、`--check` の未参照規則・未定義参照の警告）。
- エラーが読みやすい（最遠失敗位置、期待トークン集合、規則スタック）。生成する言語のエラー報告にも位置 API をそのまま使える。
- デバッグしやすい（トークン・バックトラックのトレース、規則カバレッジ）。
- nwcc で手作業だった定型処理を宣言的に書ける（`Operators`、`NoActionCommit`）。
- 言語プロジェクトの立ち上げから回帰テストまでが短い（calc テンプレート、`nwcc2 test`、`nwcc2 fmt`）。
- 生成コードのヘッダ構成（`nwcc.h` / `nwcclex.h`）とランタイムリンク方式は従来どおりで、既存プロジェクトに取り込みやすい。

### デメリット・注意点

- 生成パーサとランタイムはセットで更新が必要です。nwcc2 が生成する `.c` は新しい `nwcclex.c` / `nwcclex.h` の関数（`NwccSetTokPos`、`ErrorStopBest`、`NwccTraceBacktrackStep`、`NwccCoverRegister` など）を参照するため、古い `nwcclex.c` と混ぜるとリンクエラーになります。既存プロジェクトでは `nwcclex.c` / `nwcclex.h`（必要なら `nwcc.h` / `nwcc_rt.h`）を差し替えてください。
- エラーメッセージと終了コードの既定が変わりました。診断に `(expected one of: ...)` や `[rule: ...]` が付き、位置が最遠失敗点を指します。また `RECOVER` で回収したエラーがある場合、生成パーサの `main` は終了コード 1 を返します。stderr の完全一致や終了コード 0 を前提にした既存テスト・スクリプトは調整が必要です。
- 間接左再帰は生成時にエラーになります。以前は生成が通り実行時に `too deep nesting` などになっていた文法も、先に修正が必要です。検出は近似のため、nullable な規則呼び出しをまたぐ左再帰は見逃す場合があります。
- `RECOVER` の入れ子は生成時にエラーになります。同期文字列は 1 つ以上指定し（最大 32 個、各 1〜255 バイト）、`RECOVER(Term)` のように同期文字列のない形も生成時にエラーになります。回収時に実行済みアクションの副作用は戻らず、同期語の選び方によっては外側の文法構造を壊すことがあります（外側が消費する区切り語を同期語にしない）。
- `OP` は組み込み字句（`nwcclex.c` の `OP()`）と衝突するため、`OP` という名前の規則は使えません。`RECOVER` は `RECOVER(...)` 構文と紛らわしいので規則名には使わないのが安全です（`RECOVER` 単独の規則参照は生成できます）。ディレクティブ名（`Operators`、`NoActionCommit`）と同じ名前の規則も避けるのが安全です。また `nwcc2 fmt` は単一行アクションの開始列を揃えるだけで、EBNF の折り返しや並べ替えはしません。`nwcc2 test` の `.err` は標準エラーに文字列が含まれるかだけを見て、終了コードは問いません。
- 位置追跡の実行時コストが増えています。初回トークン時にファイル全体を行開始表へ走査し、トークンごとに位置計算と規則スタックの記録を行います。巨大な入力やトークン数が多い用途ではわずかなオーバーヘッドがあります（`--coverage` の集計は指定時のみ）。
- 本家 nwcc の更新は自動では入りません（手動で取り込む派生版です）。

### nwcc から nwcc2 へ移行する手順

1. nwcc2 をビルドし、`./nwcc2 --check grammar.n` で文法を確認する。
2. プロジェクト内の `nwcclex.c` / `nwcclex.h`（と必要なら `nwcc.h` / `nwcc_rt.h`）を nwcc2 のものへ更新する。
3. `./nwcc2 grammar.n` でパーサを再生成し、再ビルドする。エラー表示や終了コードに依存したテストを調整する。
4. 必要に応じて `Operators`、`RECOVER`、位置情報 API、`nwcc2 test` を導入する。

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
- 非型付き非終端のプロトタイプは生成コードの先頭に自動出力されるため、先頭アクションの C 関数から後方の規則を呼べます（型付き規則のプロトタイプは先頭アクションの後）。
- 型付き規則: `Expr : Node* = ... ;` のように戻り値型を書けます。関数内では `_nwcc_result` に値を設定し、呼び出し側では `e:Expr` でラベル捕捉できます（型付き規則は使用前に定義してください）。
- ディレクティブ: `Comment "#";`, `BlockComment "(*" "*)";`, `Space " \t\r\n";`, `Keywords "if", "then";`, `Operators "<=" "<" "+";`, `Target C;`, `Static;`, `Context;`, `NoActionCommit;`, `Include "file.n";`。
  `Target C;` で C99 コンパイラ向けコードを出力し、`Static;` で規則関数を static 化、`Context;` で全規則に `NwccCtx* _ctx` を渡します。`NoActionCommit;` はアクション実行による枝のコミットを無効化します。`Operators` で登録した演算子は組み込み字句 `OP` が最長一致（単語境界つき）で読みます。
- 組み込み字句に `HEXNUM`（0x...）、`BINNUM`（0b...）、`OP`（`Operators` 登録演算子）を追加。
- 位置情報: `NwccTokPos` / `NwccTokLine` / `NwccTokCol`（直前トークンの位置）、`NwccPosLineCol(pos, &line, &col)`、`NwccRuleName()` / `NwccRuleLine()` / `NwccRuleCol()`（実行中規則と最初のトークン位置）。
- `RECOVER(Term, ";", ...)`: 内部の `Term` が失敗したらエラーを報告して同期トークンまで読み飛ばし、解析を継続します（複数エラー報告用）。同期文字列は 1 つ以上（最大 32 個、各 1〜255 バイト）。入れ子は生成時にエラー。`NwccErrorCount` に回収したエラー数が入り、`NwccMain()` は 1 を返します。
- `nwcc2 --check grammar.n`: 出力を生成せず文法を検査します。間接左再帰は通常生成時もエラー、`--check` では加えて未参照規則、未定義規則/C ヘルパー、未定義エントリ規則、空になり得るループ本体を警告します。
- `nwcc2 new <name>` で `.n`・Makefile・README の雛形を生成します。`--template calc`（`interpreter` も可）で式・変数・REPL 付きの電卓言語（`<name>_rt.h` / `<name>_rt.c` を含む）を生成します。`nwcc2 -o out.c grammar.grammar` のように任意拡張子の文法ファイルを扱えます。
- `nwcc2 fmt [-i] [--col N] grammar.n`: 単一行アクションの開始列を揃えます（アクション内容は不変）。`--col` は 16〜1000 に丸め、数値でない値はエラー。`-i` は同じディレクトリの一時ファイルに書いてから置換します。
- `nwcc2 test grammar.n [cases-dir]`: 生成・コンパイルし、`<base>.<入力拡張子>` の入力に対する `<base>.expected`（標準出力一致）または `<base>.err`（標準エラーに含まれる文字列）で golden test を実行します。文法ファイルと同じベース名の `<grammar-base>_rt.c` は自動で追加リンクします。
- `nwcc2 --runtime-dir` / `nwcc2 --cflags`: ランタイムの場所と `-I` フラグを表示します。
- 再利用ヘッダ `nwcc_rt.h` にアリーナ、AST ノード、動的値、REPL 継続判定、演算子優先順位付き数式評価器を同梱しています。
- 実行時ライブラリ `nwcclex.n` に共通言語部品を同梱しています: 呼び出すだけで優先順位付きの式を読める EBNF 規則 `NwccExpr`、大小無視キーワード照合 `NwccKeyword`、最長一致の演算子照合 `NwccOpMatch`、ファイル/REPL 共通ドライバ `NwccRunSource`、端末・乱数補助 (`NwccTermRaw` / `NwccTermRestore` / `NwccInkey` / `NwccSleep` / `NwccRandom` / `NwccClrScreen`)。

詳細は `docs/nwcc2仕様書.md` と `docs/nwcc2使用手引書.md` を参照してください。

## 例

`example/` に 5 つの例があります。各ディレクトリで `make` を実行するとビルドできます。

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

### Macro Scheme interpreter (`example/macro-scheme/`)

tiny-scheme に Common Lisp 風の `defmacro` / `macrolet` を追加した Scheme インタプリタです。マクロは評価時に未評価の引数を受け取って展開されます。

```sh
cd example/macro-scheme
make
./macro-scheme testmacro.scm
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
