# tiny-pascal 作成手引き書

`example/tiny-pascal/` の tiny-pascal（Pascal サブセット → C コンパイラ）を題材に、nwcc2 で「小さな言語処理系」をどう設計し、どう書くかを順を追って説明します。文法そのものの完全なリファレンスは `docs/nwcc2仕様書.md`、nwcc2 の基本操作は `docs/nwcc2使用手引書.md` を参照してください。

---

## 目次

- [1. tiny-pascal は何をするものか](#1-tiny-pascal-は何をするものか)
- [2. 全体設計](#2-全体設計)
- [3. ファイル構成とビルド](#3-ファイル構成とビルド)
- [4. 段階的な作り方](#4-段階的な作り方)
- [5. 各パートの詳解](#5-各パートの詳解)
- [6. 配列サポートの作り方](#6-配列サポートの作り方)
- [7. 生成 C コードに埋め込むランタイム](#7-生成-c-コードに埋め込むランタイム)
- [8. 動かして確認する](#8-動かして確認する)
- [9. nwcc2 でつまずきやすい点と対処](#9-nwcc-でつまずきやすい点と対処)
- [10. 新しい nwcc2 機能を使った書き換えのヒント](#10-新しい-nwcc-機能を使った書き換えのヒント)
- [11. 拡張のヒント](#11-拡張のヒント)
- [12. 関連ファイル](#12-関連ファイル)

---

## 1. tiny-pascal は何をするものか

tiny-pascal は、`.pas` ファイル（Pascal サブセット）を入力に取り、C のソースファイル（`.c`）を出力するコンパイラです。

```text
input.pas --(tiny-pascal)--> input.c --(g++ / cc)--> 実行ファイル
```

- 構文解析と C コードの生成は、nwcc2 が `tiny-pascal.n` から生成したパーサが行います。
- 生成されるパーサは `tiny-pascal.c` で、`g++` でコンパイルして `tiny-pascal` 実行ファイルを作ります。
- 入力の Pascal を直接 C の文へ変換します。AST は作りません（direct codegen）。
- 生成する C は `stdio.h` などの標準ヘッダと、乱数・sleep・端末入力用の小さなサポート関数を含みます。

対応する Pascal の範囲:

- `program name; ... end.`
- `var` 宣言（`integer` / `boolean`、複数名、1 次元配列 `array[lo..hi] of integer`）
- 代入 `:=`、`begin ... end`、`if ... then ... else ...`、`while ... do ...`
- `write` / `writeln`（整数・小数・単一引用符文字列。`''` エスケープ対応）
- 式（`+ - * div mod`、比較、`and or not`、`true/false`、括弧、単項 `+/-`）
- 小数リテラル、`rnd`、`inkey`、`clr`、`sleep`、`flush`、文字列中の `\e`（ESC）

---

## 2. 全体設計

### 2.1 2 層のハイブリッド構成

tiny-pascal は次の 2 つの層を組み合わせています。

1. **EBNF 規則による骨格**（`tiny-pascal.n` の後半）
   - `Program`, `Block`, `Compound`, `IfStmt`, `WhileStmt`, `Expr`, `SimpleExpr`, `Term`, `Factor` など
   - 規則の間に `</ fprintf(pr, ...); />` アクションを置き、C の骨格（`int main`, `if (...) {`, `} else {`, 演算子など）を出力する。
2. **先頭アクションの C ヘルパ関数**（`tiny-pascal.n` の 1〜320 行目）
   - 先頭アクション `</ ... />` は生成パーサのファイルスコープに展開される。
   - 複雑な字句・構文（宣言、代入先の先読み、Pascal 文字列、配列、文のディスパッチ）を C 関数として実装する。
   - 生成される規則関数（`int Compound(void)` など）を C 側から呼び出すためのプロトタイプもここに書く。

nwcc2 の文法だけで書ける部分は文法に書き、C の知識が必要な部分（Pascal 独自の文字列エスケープ、配列の添字変換、キーワード先読み）は C ヘルパに寄せると、見通しと保守性が良くなります。

### 2.2 なぜ AST を作らず直接 C を出すのか

- tiny-pascal は「Pascal の文を C の文に置き換える」変換が中心で、式の評価順序や型情報の本格的な解析は行いません。
- `fprintf(pr, ...)` で直接出力するため、メモリ管理やノード定義が不要で、小さな実装にできます。
- 式の部分（`Expr` 〜 `Factor`）は再帰的な EBNF 構造により、括弧の入れ子や演算子の優先順位を自然に扱えます。
- 逆に、式の AST が必要になったり、複数回の最適化パスを入れたい場合は、アクションで AST ノードを組んでから出力する方式に変更します（tiny-basic / tiny-forth はその方式の例です）。

### 2.3 処理の流れ

```text
tiny-pascal.n
   │  nwcc2 が解析
   ▼
tiny-pascal.c      （パーサ本体 + 先頭アクションの C ヘルパ）
   │  g++ でコンパイル・リンク（nwcclex.c と一緒に）
   ▼
tiny-pascal
   │  input.pas を解析しながら fprintf(pr, ...) で C を出力
   ▼
input.c            （Pascal プログラムの C 表現）
```

---

## 3. ファイル構成とビルド

`example/tiny-pascal/` の主なファイル:

```text
tiny-pascal.n        # 文法定義 + 先頭アクション（C ヘルパ）
tiny-pascal.c        # nwcc2 が生成（ビルド時に生成される）
nwcclex.c / .h       # nwcc2 実行時ライブラリのコピー
nwcc.h               # 実行時ヘッダのコピー
nwcc_rt.h            # 再利用ランタイムのコピー
hello.pas            # 最小サンプル
Makefile
README.md
games/               # 生成コンパイラでコンパイルするデモプログラム
```

`Makefile` の実質的な部分:

```make
NWCC = ../../nwcc2
RUNTIME = nwcclex.c

tiny-pascal: tiny-pascal.o nwcclex.o
	g++ -o tiny-pascal tiny-pascal.o nwcclex.o

tiny-pascal.c: tiny-pascal.n
	$(NWCC) tiny-pascal.n

tiny-pascal.o: tiny-pascal.c nwcc.h nwcclex.h
	g++ -c -g tiny-pascal.c -o tiny-pascal.o

nwcclex.o: $(RUNTIME) nwcclex.h
	g++ -c -g $(RUNTIME) -o nwcclex.o

clean:
	rm -f tiny-pascal tiny-pascal.o nwcclex.o tiny-pascal.c

test: tiny-pascal
	./tiny-pascal hello.pas
	g++ -o hello hello.c
	./hello
```

`make` の流れ:

```sh
../../nwcc2 tiny-pascal.n
g++ -c -g tiny-pascal.c -o tiny-pascal.o
g++ -c -g nwcclex.c -o nwcclex.o
g++ -o tiny-pascal tiny-pascal.o nwcclex.o
```

生成コードは C ですが、この example では既存の Makefile に合わせて `g++` でビルドしています（`Target C;` を付ければ `cc` でもビルドできます）。

---

## 4. 段階的な作り方

新しい言語を nwcc2 で作るときは、tiny-pascal を次の順序で組み立てると理解しやすいです。

### Step 1: 最小の骨格

まず `.pas` → `.c` の骨格だけを出力します。

```text
Suffix pas, c;
Syntax Program;

Program = "program" ID ";"
          </ fprintf(pr, "#include <stdio.h>\nint main(void)\n{\n"); />
          Block
          "." </ fprintf(pr, "  return 0;\n}\n"); />
        ;

Block = Declarations Compound ;
```

この段階で `program hello; begin end.` を読ませると、次のような C が出る構造になります。

- `Suffix pas, c;`: 入力拡張子 `.pas`、出力拡張子 `.c`。
- `Syntax Program;`: エントリ規則は `Program`。
- `Program` の最初のアクションで出力 C のヘッダと `main` の開始を書き、最後の `.` で `return 0; }` を書く。
- `ID` は `program` の後のプログラム名を読むだけで、生成 C では使っていません。

### Step 2: 宣言・複文・文のディスパッチ

```text
Block = Declarations
        Compound
      ;

Declarations = [ "var" </ ParseDeclarations(); /> ] ;

Compound = "begin" </ fprintf(pr, "  {\n"); />
           Statement { ";" Statement }
           "end" </ fprintf(pr, "  }\n"); />
         ;

Statement = </ ParseStatement(); /> ;
```

- `"var"` の後は C ヘルパ `ParseDeclarations()` が宣言を読み、`int x;` や `int a[10];` を出力します。
- `Compound` は `{` を出し、`;` 区切りの `Statement` を並べ、`end` で `}` を出します。
- `Statement` は action-only 規則で、C ヘルパ `ParseStatement()` に振り分けを任せます。action-only 規則は常に成功扱いになるため、文として成立しない入力でも `;` を出すだけになります。厳密なエラーにしたい場合は `ParseStatement()` 側で `ErrorStop` してください。

### Step 3: 文の種類を実装する

`ParseStatement()` が先頭を見て、どの文かを判定します。

```c
void ParseStatement(void) {
  SkipSpace();
  if (PeekKeyword("begin")) { Compound(); return; }
  if (PeekKeyword("if")) { IfStmt(); return; }
  if (PeekKeyword("while")) { WhileStmt(); return; }
  ...
  if (IsAssignStart()) { Assignment(); return; }
  fprintf(pr, "  ;\n");
}
```

各判定は入力を消費せずに先読みします:

```c
int PeekKeyword(const char* kw) {
  long save = FilePointSave();
  SkipSpace();
  int r = (COMP(kw) == 0);
  FilePointResume(save);
  return r;
}
```

代入文は「識別子 + 任意の添字 `[...]` + `:=`」で判定します。添字の中の `[` / `]` をネストも含めて数え、`:=` まで見えたら `Assignment` 規則へ進めます。`IsAssignStart()` は `FilePointSave()` / `FilePointResume()` で位置を必ず戻します。

### Step 4: 式の階層を作る

Pascal の演算子優先順位をそのまま規則の階層にします。

```text
Expr       = SimpleExpr [ 比較演算子 SimpleExpr ] ;
SimpleExpr = [ "+" | "-" ] Term { ( "+" | "-" | "or" ) Term } ;
Term       = Factor { ( "*" | "div" | "mod" | "and" ) Factor } ;
Factor     = "not" Factor | "true" | "false" | "rnd" | "inkey"
           | VarRef | PNum | NUM | "(" Expr ")" ;
```

規則のアクションで Pascal の演算子を C の演算子へ変換します（詳細は 5.5 節）。

### Step 5: 変数参照と配列

- `VarRef` は識別子を読み、直後が `[` なら添字を `Expr()` で解析して `a[(式) - (下限)]` を出力します。
- `ParseDeclarations` は配列の添字範囲を `g_pas_arrays` に記録し、`int a[hi-lo+1];` を出力します。
- 代入先と式の中の変数参照の両方で `VarRef` を使うことで、変換ロジックを一箇所にまとめます。

### Step 6: 文字列・入出力・実行時サポート

- Pascal の文字列リテラルは `''` のエスケープや `\e` を含むため、C ヘルパ `ParsePascalString` で自前解析します。
- `write` / `writeln` は文字列か式かを先読みして出力を切り替えます。
- `Program` の先頭アクションで `_bk_rnd` / `_bk_sleep` / `_bk_inkey` などの C ランタイムを出力 C に埋め込みます。

### Step 7: テストとサンプル

- `hello.pas` で最小動作を確認する。
- 配列・条件分岐・小数・文字列エスケープを使うサンプルで出力を比べる。
- `games/` のデモ（`make -C games run` など）で実用的なコード生成を確認する。

---

## 5. 各パートの詳解

以下は `tiny-pascal.n` の実際の構造に沿った説明です。

### 5.1 先頭アクション（`tiny-pascal.n:1-320`）

先頭アクションは生成される `tiny-pascal.c` のファイルスコープに展開されます。ここに置くもの:

1. **生成規則を呼ぶためのプロトタイプ**

```c
int Compound(void);
int IfStmt(void);
int WhileStmt(void);
int WriteStmt(void);
int WritelnStmt(void);
int Assignment(void);
int Expr(void);
```

`ParseStatement()` などの C 関数から、nwcc2 が生成する規則関数（`Compound()` 等）を呼ぶために必要です。現在の nwcc2 は非終端のプロトタイプを先頭アクションの前に自動出力しますが、明示的に書いておいても問題ありません。

2. **補助関数のプロトタイプ**

```c
int IsVarStart(void);
void ParseStatement(void);
void ParsePascalString(char* buf, int bufsz);
void ParseWriteStmt(int nl);
int PNum(void);
int VarRef(void);
int IsAssignStart(void);
int PaBound(long* out);
```

3. **配列情報テーブル**

```c
typedef struct {
  char name[256];
  long lo;
  long hi;
} PasArray;

static PasArray g_pas_arrays[256];
static int g_pas_narrays = 0;
```

名前から下限 `lo` を引くために使います。配列宣言時に `PaAdd(name, lo, hi)` で登録し、`VarRef` で `PaFind(name)` により下限を取得します。

### 5.2 `Program` 規則（`tiny-pascal.n:324-393`）

```text
Program = "program" ID ";"
          </ fprintf(pr, "#include <stdio.h>\n ... ランタイム ... \nint main(void)\n{\n  _bk_rng ^= (uint64_t)time(NULL);\n"); />
          Block
          "." </ fprintf(pr, "  return 0;\n}\n"); />
        ;
```

ここで重要なのは次の点です。

- `fprintf` の書式文字列に C のコードを書いているため、出力したい C に `%` を含める場合は `%%` と書く必要があります。実際の先頭アクションでは `ts.tv_nsec = ... (ns %% 1000000000LL);` のように書かれており、生成 C では `%` になります。
- 文字列リテラル内の `\n` はアクションの C 文字列として解釈され、生成 C では実際の改行になります。
- 出力 C の `main` の引数は `void`。プログラム名 `ID` は読み飛ばすだけで出力しません。
- `Program` の先頭で `_bk_rng` の初期化（`time(NULL)` を混ぜる）を行い、`_bk_rnd()` が毎回同じ列にならないようにしています。

### 5.3 `Block` / `Declarations` / `Compound` / `Statement`（`tiny-pascal.n:395-406`）

```text
Block = Declarations
        Compound
      ;

Declarations = [ "var" </ ParseDeclarations(); /> ] ;

Compound = "begin" </ fprintf(pr, "  {\n"); />
           Statement { ";" Statement }
           "end" </ fprintf(pr, "  }\n"); />
         ;

Statement = </ ParseStatement(); /> ;
```

- `Declarations` は `var` がある場合だけ `ParseDeclarations()` を呼びます。
- `Compound` は `begin` と `end` を C の `{` / `}` に変換します。`Statement` を `";"` 区切りで繰り返すため、`begin a := 1; b := 2 end` のような並びを扱えます。
- `Statement` は action-only 規則です。nwcc2 の action-only 規則は `ErrorFlg` を 0 に戻すため、成功・失敗の判定をしたい場合は C ヘルパ側で `ErrorStop` を呼ぶか、失敗を表すフラグを別に持たせます。

### 5.4 文の種類

#### 代入 (`Assignment`)

```text
Assignment = VarRef ":=" </ fprintf(pr, " = "); />
            Expr
            </ fprintf(pr, ";\n"); /> ;
```

左辺と右辺の両方で `VarRef` が使われ、`a[i] := expr` は `a[(expr) - lo] = ...` になります。

#### `if` / `while`

```text
IfStmt = "if" </ fprintf(pr, "  if ("); />
         Expr
         "then" </ fprintf(pr, ") {\n"); />
         Statement
         [ "else" </ fprintf(pr, "  } else {\n"); /> Statement ]
         </ fprintf(pr, "  }\n"); /> ;

WhileStmt = "while" </ fprintf(pr, "  while ("); />
            Expr
            "do" </ fprintf(pr, ") {\n"); />
            Statement
            </ fprintf(pr, "  }\n"); /> ;
```

文法規則のアクションだけで C の制御構造を組み立てられる好例です。`if` の `else` は `[ ... ]` で省略可能にしています。

#### `write` / `writeln` と文字列

`ParseStatement` からは C ヘルパ `ParseWriteStmt(nl)` を呼びます。文字列か式かを先読みし、文字列なら `ParsePascalString()`、式なら `Expr()` を挟んで `printf("%g", (double)(...))` を出力します。

`WriteStmt` / `WritelnStmt` という文法規則も定義されていますが、Pascal 独自の文字列エスケープを扱うために、実際の文ディスパッチでは C ヘルパ経由の `ParseWriteStmt` を使っています。

`ParsePascalString()` が行う変換:

| Pascal の入力 | 生成 C の文字列内 |
|---------------|-------------------|
| `''`（単一引用符のエスケープ） | `\'` |
| `\e` | `\033`（ESC） |
| その他の `\x` | `\\` + `x`（バックスラッシュを C 用に二重化） |
| `"` | `\"` |
| 通常文字 | そのまま |

これにより生成 C で `printf("%s\n", "...")` として安全に使えます。

#### その他の文

- `clr`: `printf("\033[2J\033[H"); fflush(stdout);` を出力
- `sleep expr`: `_bk_sleep(式);` を出力
- `flush`: `fflush(stdout);` を出力

これらは `ParseStatement()` の `PeekKeyword` で判定し、`COMP("...")` でキーワードを消費してから C を出力します。

### 5.5 式と演算子の変換（`tiny-pascal.n:443-486`）

規則の階層:

```text
Expr       = SimpleExpr [ ( "=" | "<>" | "<=" | ">=" | "<" | ">" ) SimpleExpr ] ;
SimpleExpr = [ "+" | "-" ] Term { ( "+" | "-" | "or" ) Term } ;
Term       = Factor { ( "*" | "div" | "mod" | "and" ) Factor } ;
Factor     = "not" Factor | "true" | "false" | "rnd" | "inkey"
           | VarRef | PNum | NUM | "(" Expr ")" ;
```

Pascal → C の対応:

| Pascal | 生成する C |
|--------|------------|
| `=` | ` == ` |
| `<>` | ` != ` |
| `<=` / `>=` / `<` / `>` | ` <= ` / ` >= ` / ` < ` / ` > ` |
| `+` / `-` / `*` | ` + ` / ` - ` / ` * ` |
| `div` | ` / ` |
| `mod` | ` % `（アクション内では `%%` と書く） |
| `and` / `or` | ` && ` / ` \|\| ` |
| `not` | `!(` ... `)` |
| `true` / `false` | `1` / `0` |
| `rnd` | `_bk_rnd()` |
| `inkey` | `_bk_inkey()` |

ポイント:

- 二項演算子の前後に空白を入れています（`1+2` のような生成 C でも問題になりにくく、読みやすくするため）。
- 数値は `PNum`（`FNUM()` を呼ぶ C ヘルパ）と `NUM` の 2 系統で読み、`TOKEN` をそのまま C の数値リテラルとして出力します。
- `PNum` は小数・指数付き数値、`NUM` は整数を担当します。`Factor` の選択肢の順序は `PNum` を `NUM` より先に置く必要があります（`1.5` を `NUM` が `1` として途中で止めないように）。
- `rnd` / `inkey` はキーワードではなく Factor の先頭リテラルとして処理しています。
- 単項 `+` / `-` は `SimpleExpr` の先頭の `[ "+" | "-" ]` でアクションがそのまま `+` / `-` を出力します。

### 5.6 `VarRef` と `TOKEN` の上書き（`tiny-pascal.n:61-83`）

```c
int VarRef(void) {
  char name[256];
  long save;
  PasArray* a;
  if (ID() != 0) return -1;
  strncpy(name, TOKEN, 255);
  name[255] = '\0';
  SkipSpace();
  save = FilePointSave();
  if (COMP("[") == 0) {
    a = PaFind(name);
    fprintf(pr, "%s[(", name);
    Expr();
    fprintf(pr, ") - (%ld)]", a ? a->lo : 0);
    SkipSpace();
    if (COMP("]") != 0) ErrorStop("']' expected");
    return 0;
  }
  FilePointResume(save);
  fprintf(pr, "%s", name);
  return 0;
}
```

ここで `name` に識別子をコピーしているのは、`Expr()` が添字の中を解析するときにグローバルの `TOKEN` を書き換えるからです。`TOKEN` を直接参照したまま `Expr()` を呼ぶと、配列名が壊れます。nwcc2 で入れ子の式を C ヘルパから呼ぶときの典型的な注意点です。

- `PaFind(name)` が NULL の場合は下限を 0 として扱います。
- 代入先と右辺の両方で同じ `VarRef` を使うため、`a[i]` の変換が一箇所で済みます。

### 5.7 宣言の解析（`ParseDeclarations`, `IsVarStart`）

`IsVarStart()` は「識別子（`,` 区切りの識別子リスト）の後ろに `:` が来るか」を先読みします。`var` の直後と、宣言の繰り返しの終了判定に使います。

`ParseDeclarations()` の流れ:

1. `IsVarStart()` が偽なら終了。
2. `ID` をカンマ区切りで集める（`a, b: integer;` の `a`, `b`）。
3. `:` の後に型名（`integer` / `boolean` / `array` など）を読む。型名は C の `int` 固定。
4. `array` の場合は `array[lo..hi] of <type>;` を読み、`PaBound()` で符号付き整数境界を取得（`-2` なども可）。
5. 各名前に `PaAdd(name, lo, hi)` を登録し、`int name[hi-lo+1];` を出力。
6. 通常変数なら `int name;` を出力。
7. `;` を確認して次の宣言へ。

`PaBound()`:

```c
int PaBound(long* out) {
  long save;
  int sign = 1;
  SkipSpace();
  save = FilePointSave();
  if (COMP("-") == 0) sign = -1;
  else FilePointResume(save);
  SkipSpace();
  if (NUM() != 0) ErrorStop("array bound must be an integer");
  *out = sign * atol(TOKEN);
  return 0;
}
```

---

## 6. 配列サポートの作り方

配列は tiny-pascal の中でも「nwcc2 の文法だけでは書きにくい部分を C ヘルパで補う」代表例です。

### 6.1 宣言側

```text
var
  a: array[1..5] of integer;
  b, c: array[-2..2] of integer;
```

に対して、生成 C は:

```c
  int a[5];
  int b[5];
  int c[5];
```

下限を 0 に変換するため、`a[i]` は `a[(i) - (1)]`、`b[i]` は `b[(i) - (-2)]` になります。Pascal の添字がそのまま使えるようにするための工夫です。

### 6.2 参照側

`VarRef` が `[` を見つけたら `Expr()` で添字式を読み、`a[(式) - (lo)]` の形で出力します。`Expr()` を再帰的に呼ぶため、`a[idx[i]]` のような入れ子の添字も扱えます。

### 6.3 注意点

- 配列の下限・上限は整数定数のみ（式は不可）。
- 未知の配列名は下限 0 として扱われる（宣言順や未宣言の検出はしない）。
- 添字の型チェックはしない（生成 C の配列は `int` 要素）。
- `VarRef` は `ID()` の後に `TOKEN` を退避してから `Expr()` を呼ぶこと（前述）。

---

## 7. 生成 C コードに埋め込むランタイム

`tiny-pascal` の `Program` アクションは、単に `main` の骨格を出すだけでなく、生成 C が依存する小さなランタイム関数も一緒に出力します。

出力される C の先頭部分（実際の `hello.c` より）:

```c
#include <stdio.h>
#include <stdint.h>
#include <time.h>
#include <errno.h>
#include <unistd.h>
#include <sys/select.h>
#include <sys/time.h>
#include <termios.h>
#include <stdlib.h>
#include <signal.h>
static uint64_t _bk_rng = 0x9e3779b97f4a7c15ULL;
static double _bk_rnd(void) {
  uint64_t z = (_bk_rng += 0x9e3779b97f4a7c15ULL);
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
  z = z ^ (z >> 31);
  return (double)(z >> 11) * (1.0 / 9007199254740992.0);
}
static void _bk_sleep(double sec) {
  struct timespec ts;
  long long ns;
  if (!(sec > 0)) return;
  ns = (long long)(sec * 1000000000.0);
  if (ns < 0) ns = 0;
  ts.tv_sec = (time_t)(ns / 1000000000LL);
  ts.tv_nsec = (long)(ns % 1000000000LL);
  while (nanosleep(&ts, &ts) != 0 && errno == EINTR) { }
}
...
int main(void)
{
  _bk_rng ^= (uint64_t)time(NULL);
  {
  printf("%s\n", "Hello, World!");
  ;
  }
  return 0;
}
```

役割:

- `_bk_rnd()`: SplitMix64 系の疑似乱数で `[0,1)` の double を返す（Pascal の `rnd`）。
- `_bk_sleep(sec)`: `nanosleep` を使い、シグナルで中断された場合 (`EINTR`) は再試行する（`sleep`）。
- `_bk_term_raw()` / `_bk_term_restore()` / `_bk_term_sigint()`: `inkey` の初回呼び出しで端末を raw モード（`ICANON`, `ECHO` 解除、`VMIN=0`, `VTIME=0`）にし、実行中はそのまま維持して `atexit` / SIGINT で復元する。
- `_bk_inkey()`: `select` で非ブロッキングに 1 文字読み、キーがあれば ASCII コード、なければ `-1.0` を返す。
- `_bk_rng` は `main` の先頭で `time(NULL)` と混ぜて初期化される。

生成 C に埋め込むときの nwcc2 アクション上の注意:

1. `fprintf` の書式文字列として C コードを書くので、`%` は `%%` と書く。
2. `\n` や `\"` はアクション文字列のエスケープとして扱われる。生成 C にバックスラッシュを出したい場合は `\\` と書く。
3. `#include` や関数定義は `int main(void) {` の前（`Program` の最初のアクション）に出力する。
4. 生成 C に `return 0; }` を出すタイミングを `Program` の最後の `.` に合わせる。

---

## 8. 動かして確認する

### 8.1 ビルド

```sh
cd example/tiny-pascal
make
```

ビルド後、`tiny-pascal`（生成コンパイラ）ができます。

### 8.2 hello.pas

```pascal
program hello;
begin
  writeln('Hello, World!');
end.
```

```sh
./tiny-pascal hello.pas
g++ -o hello hello.c
./hello
```

```text
Hello, World!
```

`make test` はこの一連の流れを実行します:

```sh
make test
```

```text
./tiny-pascal hello.pas
g++ -o hello hello.c
./hello
Hello, World!
```

### 8.3 配列と制御構文の例

```pascal
program arrays;
var
  a: array[1..5] of integer;
  i: integer;
begin
  i := 1;
  while i <= 5 do
  begin
    a[i] := i * i;
    i := i + 1;
  end;
  writeln(a[3]);
  writeln(a[5] - a[1])
end.
```

```sh
./tiny-pascal arrays.pas
g++ -o arrays arrays.c
./arrays
```

```text
9
24
```

### 8.4 条件分岐・小数・文字列エスケープ・負の境界

```pascal
program demo;
var
  i, s: integer;
  b: array[-2..2] of integer;
begin
  s := 0;
  i := -2;
  while i <= 2 do
  begin
    b[i] := i * 2;
    s := s + b[i];
    i := i + 1;
  end;
  if s = 0 then writeln('sum is zero') else writeln(s);
  writeln(1.5);
  writeln('it''s ok');
end.
```

```sh
./tiny-pascal demo.pas
g++ -o demo demo.c
./demo
```

```text
sum is zero
1.5
it's ok
```

生成 C の該当箇所:

```c
  int i;
  int s;
  int b[5];
  {
s = 0;
i = -2;
  while (i <= 2) {
  {
b[(i) - (-2)] = i * 2;
s = s + b[(i) - (-2)];
i = i + 1;
  ;
  }
  }
  if (s == 0) {
  printf("%s\n", "sum is zero");
  } else {
  printf("%g\n", (double)(s));
  }
  printf("%g\n", (double)(1.5));
  printf("%s\n", "it\'s ok");
  ;
  }
```

### 8.5 games

`games/` のデモは `tiny-pascal` でコンパイルして実行できます（`games/Makefile`）。

```sh
make -C games run     # digital rain
make -C games star    # starfield
make -C games fire    # fireworks
make -C games shoot   # shooter
```

---

## 9. nwcc2 でつまずきやすい点と対処

tiny-pascal を実際に作るときに出てくる典型的な落とし穴です。

### 9.1 `TOKEN` は共有バッファ

`ID` や `NUM` などを読むと globals の `TOKEN` が更新されます。C ヘルパの中から別の規則（`Expr()` など）を呼ぶと、呼び出し前に `TOKEN` に入っていた値は上書きされます。

- 対処: 必要な識別子や数値はローカル配列へコピーしてから再帰呼び出しする（`VarRef` の `name` がその例）。
- 型付き規則・ラベル捕捉を使う新しい書き方では、値を戻り値や `NwccSliceFromToken()` で保持できます。

### 9.2 `%` とバックスラッシュの二重エスケープ

アクションの C コードは `fprintf(pr, "...")` の書式文字列として出力先へ渡されます。

| 出力したいもの | アクション内の書き方 |
|----------------|----------------------|
| 生成 C の `%g` | `%%g` |
| 生成 C の `%` 演算子 | `%%` |
| 生成 C の改行 | `\n` |
| 生成 C の `\"` | `\\\"` |

例: `Term` の `mod` アクションは `fprintf(pr, " %% ");` で、生成 C には `%` が出力されます。

### 9.3 先読みは位置を戻す

`PeekKeyword` / `IsAssignStart` / `PaBound` などは `FilePointSave()` と `FilePointResume()` で入力を戻します。戻し忘れると、後続の解析が途中から始まってしまいます。

### 9.4 選択肢の順序

- `Factor` では `PNum` を `NUM` より先に置く（`1.5` を `NUM` が `1` で消費しないように）。
- `ParseStatement` では `writeln` を `write` より先に判定する（`COMP` は単語境界を見るが、先に長いキーワードを確認するのが安全）。
- 古い nwcc2 では「連接の 2 番目以降の要素の失敗は即エラー」だったため、first-factor にキーワードや `IsAssignStart()` を置く設計になっています。現在の nwcc2 はバックトラックしますが、先読みヘルパを使う設計はそのまま有効です。

### 9.5 action-only 規則は常に成功する

`Statement = </ ParseStatement(); /> ;` のようにアクションだけの規則は、nwcc2 が `ErrorFlg` を 0 に戻すため失敗を返せません。エラーにしたい場合はヘルパ内で `ErrorStop()` を呼びます。

### 9.6 生成規則と C ヘルパの相互呼び出し

- 生成規則の関数は `int Name(void)` として定義されます。
- 先頭アクションの C 関数から生成規則を呼ぶにはプロトタイプが必要です（`tiny-pascal.n` の先頭に列挙されています）。現在の nwcc2 は非終端のプロトタイプを自動出力するので、新規に書く場合は手動宣言を省けます。
- C ヘルパを文法の Factor として使う場合（`VarRef` や `PNum`）、nwcc2 は呼び出し用の `extern int Name();` を生成します。ヘルパは 0 で成功、非 0 で失敗を返す約束にしてください。

### 9.7 Pascal 文字列は `STRINGS` では足りない

nwcc2 の `STRINGS` はクォート文字列を読めますが、Pascal の `''` エスケープや `\e` は解釈しません。tiny-pascal では `ParsePascalString()` を自前で書き、`GetChar()` と `FilePointSave()` / `FilePointResume()` で 1 文字ずつ処理しています。

### 9.8 生成 C のコンパイル

- 生成 C は `#include <stdio.h>` などを `Program` の最初のアクションで出力しているため、別途ヘッダを足す必要はありません。
- `g++` でビルドしていますが、C としても通るコードを出力しています。新しい nwcc2 で `Target C;` を付けると `cc` ビルドを明示できます。
- `nwcclex.c` を一緒にリンクしないと `NwccMain` などが未定義になります。

---

## 10. 新しい nwcc2 機能を使った書き換えのヒント

tiny-pascal は古典的な「先頭アクション + `fprintf` 直接生成」の作例ですが、現在の nwcc2 の機能を使うとさらに簡潔に書けます。

- **`Target C;`**: 生成コードを C99 コンパイラでビルド可能にし、`nwcclex.c` も C コンパイラでビルドできます。
- **型付き規則とラベル捕捉**: `Expr : int = ...` のように式の値を返す規則を定義し、`e:Expr` で受け取って AST やコード断片を組み立てられます。
- **`Context;`**: シンボルテーブルや出力先を `_ctx->user` に持たせ、C ヘルパへ引数で渡す設計にできます。
- **`Comment` / `BlockComment` / `Keywords`**: Pascal のコメント `{ ... }`, `(* ... *)`, `//` やキーワードをディレクティブで宣言できます（現状の tiny-pascal はコメントやキーワード専用字句を持っていません）。
- **`Static;`**: 生成規則関数を `static` にし、複数文法をリンクするときの衝突を避けられます。
- **`--trace`**: 生成パーサの `--trace` オプションで、どの規則まで解析が進んだかを確認できます。

ただし、tiny-pascal のような「文をそのまま C に置き換える」スタイルでは、`fprintf(pr, ...)` による直接出力の方が短く書ける場面も多いです。用途に応じて使い分けてください。

---

## 11. 拡張のヒント

tiny-pascal をベースに言語を広げるときの作業単位:

1. **新しい文を足す**
   - `ParseStatement` にキーワード判定を追加し、対応する文法規則または C ヘルパを追加する。
   - 例: `for` 文、`repeat ... until`、`readln`。
2. **新しい型を足す**
   - `ParseDeclarations` の型解析で型名を見て、C の宣言を変える。
   - 現在は `integer` / `boolean` をすべて `int` にしている。
3. **式の演算子を足す**
   - `Expr` / `SimpleExpr` / `Term` のどの階層に属するかを決め、比較・加算・乗算の対応表に追加する。
4. **手続き・関数を足す**
   - 名前と引数の表を持ち、呼び出しを C の関数呼び出しに変換する。C ヘルパから `ParseStatement` を再帰呼び出しする形になる。
5. **エラーを厳しくする**
   - `ParseStatement` で未知の文に `ErrorStop("unknown statement")` を呼ぶ。
   - 未宣言変数の検出にはシンボルテーブル（名前→型/配列情報）を追加する。

その際は、`example/tiny-pascal/Makefile` の `test` にサンプルを追加し、生成 C のコンパイルと実行結果を照合するようにしてください。詳細な仕様は `example/tiny-pascal/README.md` に、nwcc2 自体の機能は `docs/nwcc2使用手引書.md` と `docs/nwcc2仕様書.md` にまとまっています。

---

## 12. 関連ファイル

- `example/tiny-pascal/tiny-pascal.n`: 文法定義と C ヘルパ（この手引きの題材）
- `example/tiny-pascal/Makefile`: ビルドと最小テスト
- `example/tiny-pascal/README.md`: 対応 Pascal サブセットと使い方
- `example/tiny-pascal/hello.pas`: 最小サンプル
- `example/tiny-pascal/games/`: 生成コンパイラで動かすデモと `shooter.md`
- `docs/nwcc2使用手引書.md`: nwcc2 の基本的な使い方
- `docs/nwcc2仕様書.md`: 文法・実行時 API・生成コードの完全仕様
- `nwcc_rt.h`: 共通ランタイム（新しい言語実装で再利用可能）
