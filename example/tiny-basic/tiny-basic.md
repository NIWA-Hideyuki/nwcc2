# tiny-basic 文法 (EBNF)

## 1. 概要

`tiny-basic` は nwcc2 で生成される BASIC 系の小規模言語です。`example/tiny-basic/` に配置され、`tiny-forth` と同じ方式で nwcc2 の `.n` 文法ファイル（`tiny-basic.n`）から再帰下降パーサを生成します。各 EBNF 規則の `</ ... />` アクションが実行ノード (AST) を組み立て、`basic_runtime.c` が解釈実行します。ファイル実行と REPL の両方に対応しています。

この文書は `tiny-basic.n` の EBNF 規則から導いた構文を記述したものです。ビルド・実行手順は `README.md` を参照してください。旧コンパイラ版（BASIC → C 変換）の文法は `tiny-basic-compiler.n` に保存されています。

### 1.1 REPL

引数なしで起動すると REPL になります。`if ... end if` / `while ... wend` / `for ... next` は入力が完成するまで継続して読み込み、完了時にまとめて解析・実行します。

```text
$ ./tiny-basic
tiny-basic  (REPL: 終わるには EOF / Ctrl-D)
> let a = 2
> print a + 3
5
> for i = 1 to 2
> print i
> next i
1
2
```

`Suffix bas;`（出力サフィックスなし）のため出力ファイルは作られません。生成コードのドライバが引数なしのとき `RdFp = stdin` / `pr = stdout` / `NwccIsRepl = 1` を設定し、`basic_runtime.c` の `BkMain()` が行入力と継続判定を担います。

## 2. 表記法

- `=` は定義、`|` は選択、`{ ... }` は 0 回以上の繰り返し、`[ ... ]` は省略可能、`( ... )` はグループ化を表す。
- 引用符で囲んだ文字列はリテラル（予約語・記号）。キーワードは大文字・小文字を区別せず、この文書では小文字で表記する。
- `EOF` は入力の終端。`EOL` は改行。
- 空白・改行はトークン間の区切りとして任意の位置に置ける（字句規則は §3）。
- キーワード・記号は `basic_runtime.c` のトークナイザが切り出し、マッチャが照合する（英字の予約語はトークン種別 `TK_KW`、照合は大小文字非依存）。単語境界の判定はトークン分割時に行われるため、`let` は `lettuce` の一部として一致しない。

## 3. 字句規則

```
identifier      = ( letter | "_" ) { letter | digit | "_" } ;
variable        = identifier [ "$" ] ;

digits          = digit { digit } ;
sign            = "+" | "-" ;
exponent        = ( "e" | "E" ) [ sign ] digits ;
number          = digits [ "." [ digits ] ] [ exponent ]
                | "." digits [ exponent ] ;

string-literal  = "'" { string-char } "'"
                | "\"" { string-char } "\"" ;
string-char     = 任意の文字
                | 引用符の 2 連続（ "''" または "\"\"" ）;  // 引用符 1 文字に展開
```

- `identifier` は `ID()`（= `A { AN }`）に相当し、先頭は英字または `_`、後続は英数字または `_`。
- `variable` の末尾 `$` は文字列変数を表す。`$` は識別子の一部としてではなく、`identifier` の直後に置かれる。
- `number` は `FNUM()` に相当する。小数点は 1 つまで、指数部 `e`/`E` の後には必ず数字が 1 つ以上必要。符号は `factor` 側の単項 `+`/`-` で扱う。
- `string-literal` は `'` または `"` で囲む。引用符の 2 連続が引用符 1 文字のエスケープ（例: `"It''s"` → `It's`）。エスケープは `\n` `\t` `\r`（改行・タブ・復帰）と `\e`（ESC / 0x1b）を解釈し、それ以外の `\x` は `x` 1 文字になる。

## 4. 全体文法

```
program         = { statement } EOF ;
```

プログラムは文の列。`ParseStatement()` が `EOF` まで順に呼び出される。文は改行で区切って書くが、構文上は空白類として読み飛ばされ、`if` / `print` などの予約語や行末によって文の境界が決まる。

### 4.1 文

```
statement       = rem-statement
                | dim-statement
                | if-statement
                | while-statement
                | for-statement
                | print-statement
                | input-statement
                | clr-statement
                | sleep-statement
                | end-statement
                | assignment ;

rem-statement   = "rem" { any-char } EOL ;
end-statement   = "end" ;   // ブロック内や "end if" は対象外
clr-statement   = "clr" ;
sleep-statement = "sleep" numeric-expression ;
```

- `rem` は行末までをコメントとして読み飛ばす。
- `end` はトップレベルでは 1 つの文として消費されるだけで、実行を停止しません（`end` の後に続く文も実行されます）。`end if` は `if` の終端、ブロック内の `end` 単独は使用できません。
- `clr` は画面消去 (ANSI `ESC [ 2 J` + `ESC [ H`) を出力する。
- `sleep` は指定秒数だけ停止する。小数秒 (例: `sleep 0.25`) も可能。0 以下は即座に戻る。

### 4.2 代入・配列

```
assignment      = [ "let" ] variable
                  [ "(" expression { "," expression } ")" ]
                  "=" expression ;
```

- `let` は省略可。
- `variable` が配列要素の場合、添字は `(` `)` 内をカンマ区切りで複数次元にできる（例: `a(1, 2) = 3`）。
- 文字列変数（`...$`）への代入は `strdup` でコピーされる。数値は倍精度（`double`）。

### 4.3 dim

```
dim-statement   = "dim" dim-entry { "," dim-entry } ;
dim-entry       = variable "(" expression { "," expression } ")" ;
```

- 多次元配列をカンマ区切りで宣言する（例: `dim a(10, 20)`）。
- `dim` 内のかっこ内のカンマは次元の区切り、`) ... ,` のカンマは次の配列宣言の区切り。
- サイズ式には実装上 `+1` が加算される（指定値が添字の上限として扱われる）。

### 4.4 print

```
print-statement = "print" [ print-item { print-separator print-item } ] ;
print-separator = "," | ";" ;
print-item      = expression ;
```

- `,` 区切りは項目間に空白を 1 つ出力し、`;` 区切りは空白を出力しない。
- 出力リストは次の予約語または行末で終了する: `rem`, `end`, `wend`, `next`, `else`, `endif`, `to`, `step`, `if`, `let`, `dim`, `for`, `while`, `input`。
- 各文の末尾に改行が出力される。

### 4.5 input

```
input-statement = "input" variable ;
```

- 数値変数は `scanf("%lf", ...)`、文字列変数は `fgets` で読み込む。
- 配列要素（`variable "(" ... ")"`）への入力は構文エラー。

## 5. 制御構文

```
block           = { statement } ;   // else / end / wend / next / endif / EOF で終了

if-statement    = "if" expression "then" block
                  [ "else" block ]
                  ( "end" [ "if" ] | "endif" ) ;

while-statement = "while" expression block "wend" ;

for-statement   = "for" identifier "=" expression "to" expression
                  [ "step" expression ] block
                  [ "next" [ identifier ] ] ;
```

- ブロックは `else` / `end` / `wend` / `next` / `endif` / `EOF` に達するまで文を並べる。
- `if` の終端は `end if`（`if` は省略可）または `endif`。
- `while` は `wend` で閉じる。
- `for` の制御変数は数値でなければならない（`$` 付きはエラー）。`step` 省略時は `1`。`next` の変数名は省略可。
- 条件式・ループ境界式・添字式は数値式でなければならない。

## 6. 式

式の種別は先頭トークンで決まる。引用符、または末尾 `$` の識別子で始まれば文字列式、それ以外は数値式として解析される。

```
expression      = numeric-expression | string-expression ;
```

### 6.1 数値式

優先順位は下の順に高い（`factor` が最も高い）。

```
numeric-expression = simple-expression [ compare-op simple-expression ] ;
compare-op         = "=" | "<>" | "<=" | ">=" | "<" | ">" ;
simple-expression  = term { ( "+" | "-" | "or" ) term } ;
term               = factor { ( "*" | "/" | "and" ) factor } ;
factor             = primary
                   | sign factor
                   | "not" factor ;
primary            = "(" numeric-expression ")"
                   | number
                   | rnd
                   | inkey
                   | variable [ "(" expression { "," expression } ")" ] ;

rnd                = "rnd" [ "(" ")" ] ;
inkey              = "inkey" [ "(" ")" ] ;
```

- 比較演算子は 1 つのみ（連鎖しない）。`<>` は「等しくない」。
- `and` は `term`、`or` は `simple-expression` のレベルで結合するため、`and` の方が優先順位が高い。
- 単項 `+` / `-` と `not` は `factor` レベルで再帰的に適用される。
- `primary` の `variable "(" ... ")"` は配列要素参照（複数次元可）。`variable` は数値変数でなければならない。
- 比較は 1（真）/ 0（偽）を返し、`and` / `or` / `not` は 0 以外を真として評価します。
- `rnd` と `inkey` は 0 引数関数で、空の括弧 (`rnd()` / `inkey()`) を付けても同じです。
- `inkey` は非ブロックのキー読み取りです。押されていれば ASCII コード (0〜255)、押されていなければ `-1` を返します。

### 6.2 文字列式

```
string-expression = string-factor { "+" string-factor } ;
string-factor     = string-literal
                  | variable [ "(" expression { "," expression } ")" ]
                  | "(" string-expression ")" ;
```

- `+` は連結（`strcat`）を表す。
- `variable` は文字列変数（`$` 付き）でなければならない。配列要素参照も可能。
- 文字列式の結果は一時バッファに連結され、値として返される。

## 7. EBNF 規則と実装の対応

`tiny-basic.n` は EBNF 規則そのものがパーサ本体です。各規則の `</ ... />` アクションが `basic_runtime.c` のビルダ／マッチャを呼び、AST を組み立てます。

```
Suffix bas;
Syntax Main;
Main = </ BkMain(); /> ;          /* ランタイムが REPL/ファイルのループを駆動 */
program = { statement } Eof ;
```

| この文書の規則 | `tiny-basic.n` の規則 / `basic_runtime.c` の関数 |
|----------------|--------------------------------------------------|
| `program` / `statement` / `block` | `program` / `statement` / `block` |
| `rem-statement` / `end-statement` | `rem_stmt` / `end_stmt`（`BkRem` / `BkEnd`） |
| `dim-statement` | `dim_stmt` / `dim_entry`（`BkDim`, `BkDimName`, `BkDimClose`） |
| `print-statement` | `print_stmt`（`BkPrintStart`, `BkPrintItem`, `BkPrintSep`） |
| `input-statement` | `input_stmt`（`BkInput`, `BkInputEnd`） |
| `assignment` | `assign_stmt`（`BkAssignTarget`, `BkTargetName`, `BkAssignEnd`） |
| `if-statement` | `if_stmt`（`BkIfBegin`, `BkIfCond`, `BkIfElse`, `BkIfEnd`） |
| `while-statement` | `while_stmt`（`BkWhileBegin`, `BkWhileCond`, `BkWhileEnd`） |
| `for-statement` | `for_stmt`（`BkForBegin`, `BkForStart`, `BkForLimit`, `BkForStep`） |
| `numeric-expression` / `string-expression` | `expr` / `cmp_expr` / `add_expr` / `mul_expr` / `unary` / `primary`（動的型の 1 つの式ツリー） |
| `variable` / `identifier` | `BkIdentAny` / `BkExprName`（`$` 付きは文字列変数） |
| キーワード・記号照合 | `bk_match_kw()` / `bk_match_sym()` と各 `BkXxx()` マッチャ |
| 数値リテラル・文字列リテラル | トークナイザ `bk_read_token()` |

### 補足

- 語彙は `basic_runtime.c` の `bk_read_token()` が `RdFp` から読み、`toks[]` にファイル位置付きで格納する。nwcc2 の `{ ... }` ループは `ftell(RdFp)` で終了判定するため、マッチャは `bk_sync()` でカーソルをトークン位置に同期する。
- 実行時エラーは `bk_error()` が `longjmp` し、`bk_exec_root()` が行単位で復帰する。
- 旧コンパイラ版（BASIC → C）の文法は `tiny-basic-compiler.n` に保存してある。そちらは `Suffix bas, c;` で、先頭アクションに手書きの `ParseStatement()` 群を持つ。
