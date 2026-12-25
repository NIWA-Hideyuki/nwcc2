# Tiny Scheme 使用手引書

`tiny-scheme` は nwcc2 で生成された小さな Scheme インタプリタです。単一の `.scm` ファイルを読み込むか、引数なしで REPL を起動し、式を順に評価して標準出力に結果を出力します。

## 1. ビルド

```sh
make
```

生成物: `tiny-scheme` 実行ファイル。クリーンアップは `make clean`。

## 2. 実行方法

```sh
./tiny-scheme input.scm   # スクリプトファイルを実行
./tiny-scheme             # 対話型 REPL を起動（Ctrl-D で終了）
```

- 通常の引数は 0 個（REPL）または 1 個（`.scm` ファイル）です。生成パーサ共通の `-o` / `-` / `--trace` も利用できます。
- 評価結果の `display`/`write` 出力は標準出力へ出力されます。
- `Suffix scm;`（出力サフィックスなし）のため、入力ファイルと同じ名前の出力ファイルは作成されません。
- ファイル実行時、カレントディレクトリに `init.scm` があれば起動時に自動ロードします。
- エラー発生時はメッセージを表示し、その行の残りを読み飛ばして続行します。

## 3. 言語の基本

### 3.1 データ型

- 数値: 倍精度浮動小数点（`number?`, `integer?`, `real?`）
- 真偽値: `#t`, `#f`（`#T`/`#F` も可）
- 文字: `#\a`, `#\space`, `#\newline`, `#\tab`, `#\return`, `#\x41`（16 進）
- 文字列: `"..."`（エスケープ `\n \t \r \\ \" \0 \xHH`）
- シンボル: `foo`, `+`, `-` など
- リスト/対: `' (a b c)`, ドット対 `(a . b)`
- ベクタ: `#(1 2 3)`
- 手続き: プリミティブおよびクロージャ
- ポート: 入力/出力ポート
- 空リスト: `'()` または `nil`
- EOF オブジェクト

### 3.2 コメント

- 行コメント: `;` から行末まで
- ブロックコメント: `#| ... |#`（ネスト可）

### 3.3 読み取り表記

| 表記 | 意味 |
|------|------|
| `'x` | `(quote x)` |
| `` `x `` | `(quasiquote x)` |
| `,x` | `(unquote x)` |
| `,@x` | `(unquote-splicing x)` |
| `#(a b)` | ベクタ |

### 3.4 真偽値の扱い

`#f` と空リストのみ偽。その他は真（`0` や `""` も真）。

## 4. 特殊形式

- `quote`, `quasiquote`, `unquote`, `unquote-splicing`
- `if`: `(if test then else)`
- `define`: `(define x v)` / `(define (f params...) body...)`
- `set!`: `(set! x v)`
- `lambda`: `(lambda (params...) body...)`
- `begin`: 順次評価
- `let`, `let*`, `letrec`, 名前付き `let`
- `cond`: `(cond (test body...) ... (else body...))`、`=>` サポート
- `and`, `or`
- `when`, `unless`
- `case`: `(case key ((a b) body...) (else body...))`
- `delay`: `(delay expr)`（thunk として `lambda` に変換）
- `do`: `(do ((var init step) ...) (test result...) body...)`

## 5. 組み込み手続き

### 5.1 算術

`+`, `-`, `*`, `/`, `remainder`, `modulo`, `quotient`, `abs`, `min`, `max`, `floor`, `ceiling`, `trunc`, `round`, `sqrt`, `expt`, `exp`, `log`, `sin`, `cos`, `tan`, `asin`, `acos`, `atan`, `gcd`, `lcm`

### 5.2 比較

`=`, `<`, `>`, `<=`, `>=`, `zero?`, `positive?`, `negative?`, `odd?`, `even?`, `exact?`, `inexact?`

注: `exact?` は常に `#t`、`inexact?` は常に `#f` を返します（数値はすべて倍精度）。

### 5.3 型述語

`null?`, `pair?`, `list?`, `number?`, `integer?`, `real?`, `string?`, `symbol?`, `char?`, `boolean?`, `port?`, `procedure?`, `vector?`, `eof-object?`, `environment?`, `atom?` / `atom`

### 5.4 リスト

`cons`, `car`, `cdr`, `caar`, `cadr`, `cdar`, `cddr`, `not`, `list`, `length`, `append`, `reverse`, `last-pair`, `list-tail`, `list-ref`, `member`, `memq`, `memv`, `assoc`, `assq`, `assv`

### 5.5 等価

`equal?`, `eq?`, `eq`, `eqv?`

### 5.6 文字列

`string-length`, `string-ref`, `string-set!`, `substring`, `string-append`, `string-copy`, `string-fill!`, `string->symbol`, `symbol->string`, `string->number`, `number->string`, `string=?`, `string<?`, `string-ci=?`

### 5.7 文字

`char->integer`, `integer->char`, `char=?`, `char<?`

### 5.8 ベクタ

`make-vector`, `vector`, `vector-length`, `vector-ref`, `vector-set!`, `vector->list`, `list->vector`, `vector-fill!`

### 5.9 高階・制御

`apply`, `eval`, `force`, `map`, `for-each`, `foldr`, `load`, `exit`, `quit`

### 5.10 環境・内省

`interaction-environment`, `current-environment`, `defined?`, `gensym`, `oblist`, `macro-expand`, `get-closure-code`, `make-closure`, `put`, `get`

注: `macro-expand` は入力をそのまま返すスタブです。`make-closure` は限定的なサポートです。

### 5.11 入出力・ポート

`display`, `write`, `newline`, `flush`, `write-char`,
`read-char`, `peek-char`, `char-ready?`, `read`, `eof-object?`, `current-input-port`, `current-output-port`, `open-input-file`, `open-output-file`, `open-input-output-file`, `close-input-port`, `close-output-port`, `close-port`, `set-input-port`, `set-output-port`, `input-port?`, `output-port?`, `input-output-port?`, `open-input-string`, `open-output-string`, `get-output-string`

注: 文字列ポート（`open-input-string` 等）はスタブで、十分に機能しません。

`flush` は文字列などを出力してバッファを即座にフラッシュします。
`(flush "abc")` は現在の出力先へ出力、`(flush "abc" port)` は指定ポートへ出力、
`(flush)` は出力せずに現在の出力先だけをフラッシュします。

`(inkey)` は非ブロックでキーを読みます。押されていれば ASCII コード (0〜255)、
押されていなければ `-1` を返します。端末では Enter を押さずに 1 キーを読み取れます。
`(eqv? (inkey) -1)` で「キーなし」を判定できます。

### 5.12 その他

`gc`, `gcverbose`, `tracing`, `new-segment`

`(gc)` は mark-sweep ガベージコレクションを明示的に実行します。Val と Env は自動的にも割り当て量に応じて回収されます。`gcverbose` / `tracing` / `new-segment` は互換用のスタブです。

## 6. 使用例

### 6.1 階乗

```scheme
(define (fact n)
  (if (= n 0) 1 (* n (fact (- n 1)))))
(display (fact 5))   ; 120
(newline)
```

### 6.2 ファイル出力

```scheme
(define op (open-output-file "out.txt"))
(display "hello" op)
(newline op)
(close-output-port op)
```

### 6.3 ファイル入力

```scheme
(define ip (open-input-file "out.txt"))
(display (read ip)) (newline)
(close-input-port ip)
```

### 6.4 高階関数

```scheme
(display (map (lambda (x) (* x x)) '(1 2 3)))   ; (1 4 9)
(newline)
(display (foldr + 0 '(1 2 3)))                    ; 6
(newline)
```

## 7. 制限事項・注意

- 数値はすべて倍精度浮動小数点です。有理数・複素数・正確な整数演算はありません。
- `load` は相対パスでカレントディレクトリ基準です。
- エラー回復は行単位で、評価状態が中途半端に残ることがあります。
- `delay`/`force` は簡易実装です。
- 文字列ポートはスタブです。
- マクロ（`define-macro` / `define-syntax`）はサポートされません。
- 並行処理はサポートされません。末尾呼び出しは最適化されます。Val と Env は mark-sweep GC で管理され、割り当て量に応じて自動的に回収されます（明示的に回収するには `(gc)`）。

## 8. 配布物

- `tiny-scheme.n`: nwcc2 文法ファイル
- `ts_runtime.c` / `ts_runtime.h`: ランタイム（評価器・組み込み手続き含む）
- `ts_parser.c` / `ts_parser.h`: トークンマッチャと AST 構築アクション
- `nwcclex.c`, `nwcc.h`, `nwcclex.h`, `nwcc_rt.h`: nwcc2 生成ランタイム / 再利用ヘッダ
- `Makefile`: ビルドとテスト
- `hello.scm`, `testall.scm`, `feats.scm`, `inkey.scm`, `tco.scm`, `gc.scm`: サンプル / テスト
- `games/`: ゲームと `shooter.md`
