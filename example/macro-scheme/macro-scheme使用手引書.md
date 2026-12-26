# Macro Scheme 使用手引書

`macro-scheme` は nwcc2 で生成された小さな Scheme インタプリタです（`tiny-scheme` に Common Lisp 風のマクロ機能を追加したものです）。単一の `.scm` ファイルを読み込むか、引数なしで REPL を起動し、式を順に評価して標準出力に結果を出力します。

## 1. ビルド

```sh
make
```

生成物: `macro-scheme` 実行ファイル。クリーンアップは `make clean`。

## 2. 実行方法

```sh
./macro-scheme input.scm   # スクリプトファイルを実行
./macro-scheme             # 対話型 REPL を起動（Ctrl-D で終了）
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
- マクロ: `defmacro` / `define-macro` / `macrolet` で作られるマクロオブジェクト（`#<macro 名前>` と表示）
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
- `defmacro`, `define-macro`: マクロ定義（第 6 章）
- `macrolet`: ローカルマクロ定義（第 6 章）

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

`interaction-environment`, `current-environment`, `defined?`, `gensym`, `oblist`, `macro-expand`, `macroexpand`, `macroexpand-1`, `get-closure-code`, `make-closure`, `put`, `get`

- `macroexpand-1` は式を 1 段だけ展開します。マクロ呼び出しでなければ式をそのまま返します。
- `macroexpand` は式の先頭がマクロでなくなるまで繰り返し展開します。
- `macro-expand` は `macroexpand` の別名です。
- これらは現在の環境でマクロを解決します。第 2 引数の環境は無視されます。
- `(gensym)` は一意なシンボル `g0`, `g1`, ... を返します。`(gensym "prefix")` または `(gensym 'prefix)` は `prefix0`, `prefix1`, ... を返します。
- `make-closure` は限定的なサポートです。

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

## 6. Common Lisp 風マクロ

### 6.1 定義と展開の仕組み

```scheme
(defmacro 名前 ラムダリスト 本体...)
```

マクロ呼び出し `(名前 引数...)` を評価器が評価するとき、引数は評価されずにそのままマクロのパラメータへ束縛され、マクロ本体がマクロ定義時の環境で評価されます。本体が返した式が呼び出しフォームの代わりに評価されます。

```scheme
(defmacro my-when (test &body body)
  `(if ,test (begin ,@body)))

(my-when #t 1 2 3)   ; => 3
```

- マクロ本体は展開時に評価されるため、本体から呼ぶ補助関数はマクロを使う前に定義しておく必要があります。
- 展開結果は呼び出し側の環境で評価されます。展開結果に `define` や `set!` を含めれば呼び出し側に定義・代入できます。
- 展開は評価器の末尾位置のまま行われるため、マクロが `if` などに展開すれば末尾呼び出し最適化も保たれます。
- 事前のコンパイル／一括展開フェーズはありません。関数本体に含まれるマクロ呼び出しは、その関数が呼ばれるたびに展開されます（意味は同じですが、展開時の副作用も呼び出しごとに繰り返されます）。
- マクロオブジェクトは `#<macro 名前>` と表示されます。`procedure?` は `#t` を返しますが、`apply` などで手続きとして呼ぶと展開ではなくマクロ本体が通常のクロージャとして実行されます。マクロは式の先頭でのみ展開されます。
- `defmacro` の本体先頭が文字列で、かつ続きの式がある場合はドキュメント文字列として捨てられます。

### 6.2 ラムダリスト

`defmacro` のラムダリストは Common Lisp と同様の指定をサポートします。

| 指定 | 意味 |
|------|------|
| `x` | 必須引数。1 個のフォームを束縛 |
| `&optional (x 既定値 指定有無)` | 省略可能引数。指定されたら `指定有無` に `#t`、省略されたら `#f` |
| `&rest r` / `&body r` | 残りの引数フォームをリストとして束縛 |
| `&key x` / `&key (x 既定値 指定有無)` | キーワード引数。キーワード名は `:x` |
| `&key ((:kw 変数) 既定値 指定有無)` | キーワード名と変数名を別にする |
| `&aux (x 式)` | 引数を消費しない補助変数。`式` は展開時に評価 |
| `&whole w` | 呼び出しフォーム全体 `(名前 引数...)` を束縛 |
| `&environment e` | 環境引数。この実装では `nil` を束縛するプレースホルダ |

- `&optional` / `&key` / `&aux` の既定値式は展開時、それより前のパラメータを束縛した環境で評価されます。
- `&key` に未知のキーワードが渡された場合、この実装では無視されます（`&allow-other-keys` も受理されます）。キーワード引数の個数が奇数ならエラーになります。
- パラメータには分割代入が使えます。`(a b)` のようなリストは対応する引数フォームを分解し、`(a . r)` はドット対の残りを `r` に束縛します。

```scheme
(defmacro opt (a &optional (b 10) (c (+ b 1) cp))
  `(list ,a ,b ,c ,cp))
(opt 1)        ; => (1 10 11 #f)
(opt 1 5 9)    ; => (1 5 9 #t)

(defmacro kw (&key a (b 2))
  `(list ,a ,b))
(kw :a 1)      ; => (1 2)

(defmacro nested ((a (b c)) &rest d)
  `(list ,a ,b ,c ',d))
(nested (1 (2 3)) 4 5)   ; => (1 2 3 (4 5))
```

### 6.3 ローカルマクロ

- `macrolet` はレキシカルスコープのローカルマクロを定義します。

```scheme
(macrolet ((twice (x) `(+ ,x ,x)))
  (twice 21))                  ; => 42
```

`macrolet` の本体では、定義したマクロが大域マクロより優先されます。`macrolet` 内のマクロ同士は相互に参照できます。

- `defmacro` を `lambda` などの本体で実行すると、その評価環境にマクロが定義されます（ローカルマクロとして使えます）。

```scheme
(define (add-x x)
  (defmacro addx (y) `(+ ,y ,x))
  (addx 10))
(add-x 5)                      ; => 15
```

- マクロ名と同じ名前の変数が `let` などで束縛されている場合、そのスコープではマクロではなく通常の手続きとして扱われます。

### 6.4 define-macro

Scheme 風の構文も受け付けます。

```scheme
(define-macro (名前 . ラムダリスト) 本体...)
(define-macro 名前 ラムダリスト 本体...)
```

いずれも `defmacro` と同じラムダリスト・展開規則を使います。

### 6.5 gensym による変数捕獲の回避

この実装のマクロは衛生ではありません（Common Lisp と同じ）。展開結果に導入する一時変数は `gensym` で生成したシンボルを使ってください。

```scheme
(defmacro swap! (a b)
  (let ((tmp (gensym "tmp")))
    `(let ((,tmp ,a)) (set! ,a ,b) (set! ,b ,tmp))))
```

### 6.6 macroexpand / macroexpand-1

```scheme
(defmacro inc (x) `(+ ,x 1))
(macroexpand-1 '(inc (inc 5)))   ; => (+ (inc 5) 1)
(macroexpand   '(inc (inc 5)))   ; => (+ (inc 5) 1)
```

どちらも先頭のマクロ呼び出しだけを対象にします。`macroexpand` は展開結果の先頭が再びマクロである間繰り返しますが、`if` など特殊形式の内部までは展開しません。

### 6.7 例題集

`macro-examples.scm` に macro-scheme ならではの例題を 11 個収録しています。`./macro-scheme macro-examples.scm` で実行でき、各例題は問題・解答・実行結果のコメント付きです。

1. `my-when` — `&body` と quasiquote
2. `my-or` — 再帰展開・短絡評価・`gensym`
3. `swap!` / `inc!` — 代入先を操作するマクロ
4. `dolist` — 分割代入・`&body`・ループ生成
5. `defrecord` — マクロが `define` の束を生成する
6. `macrolet` — レキシカルなローカルマクロ
7. `debug-print` — `&key` と `&optional`
8. `def-const-macro` / `def-alias` — マクロがマクロを定義する
9. `aif` — 意図的な変数捕獲（非衛生マクロ）
10. `while` — 制御構造マクロと末尾位置
11. `macroexpand-1` / `macroexpand` による展開の確認

### 6.8 制限

- 衛生マクロ（`define-syntax` / `syntax-rules`）はサポートされません。
- 特殊形式と同名のマクロは定義できません。評価器は特殊形式の名前をマクロより先に判定するため、`if` や `when` などの名前で `defmacro` しても特殊形式が優先されます。
- `&environment` はプレースホルダで、`nil` を束縛するだけです。
- マクロ展開の無限再帰は検出されません（マクロが自分自身を返し続けると停止しません）。
- `&key` の未知キーワードはエラーにせず無視します。

## 7. 使用例

### 7.1 階乗

```scheme
(define (fact n)
  (if (= n 0) 1 (* n (fact (- n 1)))))
(display (fact 5))   ; 120
(newline)
```

### 7.2 ファイル出力

```scheme
(define op (open-output-file "out.txt"))
(display "hello" op)
(newline op)
(close-output-port op)
```

### 7.3 ファイル入力

```scheme
(define ip (open-input-file "out.txt"))
(display (read ip)) (newline)
(close-input-port ip)
```

### 7.4 高階関数

```scheme
(display (map (lambda (x) (* x x)) '(1 2 3)))   ; (1 4 9)
(newline)
(display (foldr + 0 '(1 2 3)))                    ; 6
(newline)
```

### 7.5 マクロで defun を定義する

```scheme
(defmacro defun (name args &body body)
  `(define ,name (lambda ,args ,@body)))
(defun sq (x) (* x x))
(display (sq 7))   ; 49
(newline)
```

## 8. 制限事項・注意

- 数値はすべて倍精度浮動小数点です。有理数・複素数・正確な整数演算はありません。
- `load` は相対パスでカレントディレクトリ基準です。
- エラー回復は行単位で、評価状態が中途半端に残ることがあります。
- `delay`/`force` は簡易実装です。
- 文字列ポートはスタブです。
- マクロは Common Lisp 風の非衛生 `defmacro` のみ対応です。`define-syntax` / `syntax-rules`（衛生マクロ）は未対応です。
- 並行処理はサポートされません。末尾呼び出しは最適化されます。Val と Env は mark-sweep GC で管理され、割り当て量に応じて自動的に回収されます（明示的に回収するには `(gc)`）。

## 9. 配布物

- `macro-scheme.n`: nwcc2 文法ファイル
- `ts_runtime.c` / `ts_runtime.h`: ランタイム（評価器・マクロ展開・組み込み手続き含む）
- `ts_parser.c` / `ts_parser.h`: トークンマッチャと AST 構築アクション
- `nwcclex.c`, `nwcc.h`, `nwcclex.h`, `nwcc_rt.h`: nwcc2 生成ランタイム / 再利用ヘッダ
- `Makefile`: ビルドとテスト
- `hello.scm`, `testall.scm`, `testmacro.scm`, `macro-examples.scm`, `feats.scm`, `inkey.scm`, `tco.scm`, `gc.scm`: サンプル / テスト（`macro-examples.scm` は例題集）
- `games/`: ゲームと `shooter.md`
