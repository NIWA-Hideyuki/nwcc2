# shooter.scm — macro-scheme シューティングゲーム

`games/shooter.scm` は tiny-basic の `games/shooter.bas` を macro-scheme 向けに
移植したシューティングゲームです。tiny-basic 版と同じく、`inkey` による
非ブロック入力で自機を操作し、敵を撃ち落として残機が尽きるまで遊びます。

## 起動方法

`example/macro-scheme` ディレクトリで実行します。

```sh
make                       # インタプリタをビルド（未ビルドの場合）
make -C games shoot        # ゲームを実行（残機 0 で自動終了）
```

`games/` ディレクトリに入っている場合は直接実行できます。

```sh
cd games
../macro-scheme shooter.scm
printf 'dddz' | ../macro-scheme shooter.scm   # キー入力をパイプで渡す例
```

ゲーム本体はファイル引数として読まれるため、標準入力は `inkey` に使えます。
`make shoot` はタイムアウトをかけません。ゲームはフレーム数の上限なしで動き、
残機が 0 になった時点でゲームオーバーを表示して正常終了します。

画面は 80 列 x 22 行の端末を想定しています。ANSI エスケープでカーソルを
直接移動させるため、リダイレクトした出力にも描画内容がそのまま残ります。

## 操作

| キー | 動作 |
|---|---|
| `a` / `A` / 左矢印 (`ESC [ D`) | 自機を左へ移動 |
| `d` / `D` / 右矢印 (`ESC [ C`) | 自機を右へ移動 |
| `space` / `z` | 弾を発射 |

自機は行 20、初期列 40 にあり、列 2〜78 の範囲で動きます。
矢印キーは 3 バイト (`27`, `91`, `67`/`68`) を 1 フレーム内で続けて読み、
`[` に相当する 2 バイト目を読み飛ばして 3 バイト目で方向を判定します。

端末のキーエコーはランタイムが実行中ずっと raw モード (`ICANON`/`ECHO` オフ) にして抑えています。終了時 (通常終了・Ctrl-C) には元の端末設定へ戻すため、矢印キーで画面に文字が出ることはありません。

## ルール

- 敵 `V` が 8 体、上から 1 行ずつ降ってきます。初期位置と再出現位置はランダムです。
- 自機 `A` は列を動かすだけです。弾 `|` は行 19 から 1 行ずつ上へ飛びます。
- 弾と敵の列が一致し、行の差が ±1 以内なら命中です。命中すると 10 点入り、
  敵は上へ戻って再出現します。
- 敵が下端（行 21）に達しても残機は減らず、上へ戻って再出現します。
- 敵が自機と同じ行（行 20）で、同じ列または左右隣の列を通ると残機が 1 つ減り、
  その敵は上へ戻ります。2 列以上離れていれば当たりません。
  初期残機は 3 で、1 フレームに失う残機は最大 1 です。
- 被弾すると自機の爆発エフェクトを表示し、3 秒間ゲームを止めます。その後自機を
  中央（列 40）へ再配置して再開します。残機 0 の被弾では爆発の後にゲームオーバーです。
- 射撃は連射防止のため 6 フレームのクールダウンがあり、同時に出せる弾は最大 6 発です。
- フレーム数の上限はありません。残機が 0 になるまで延々と続きます。

表示は上部 1 行目に `SCORE=` と `LIVES=`、22 行目にゲームオーバー時のスコアが出ます。

## 実装のポイント

- **乱数と整数座標**: `(define (irand n) (floor (* (rnd) n)))` で `rnd` の
  `[0,1)` の値を整数化します。BASIC 版の `for z = 0 to rnd*N step 1` による
  整数化と同じ結果になります。すべての座標は整数値（倍精度の整数値）です。
- **状態**: 敵・弾の列/行/生存フラグはベクタ `ex/ey/ea` と `bx/by/ba` に保持します。
  爆発のオフセットも `oy/ox`、爆発文字は `ec` ベクタです。
- **描画**: トップレベルの式は評価されても値が表示されないため、`display` と
  `newline` を明示します。文字列と数値は `string-append` と `number->string` で
  連結します。`number->string` は整数値の浮動小数を `"40"` のように出力するので、
  カーソル移動文字列にそのまま使えます。色・カーソルは `\e` を含む文字列で指定し、
  `clr` は `ESC[2J ESC[H` を出力します。
- **入力**: `inkey` は 1 フレームに 1 回だけ呼びます。押されたキーは ASCII コード、
  なければ `-1` です。キーの別名は `(if (= k 65) (set! k 97) #f)` のように
  キー変数へ代入して正規化します。
- **比較**: 1 つの式に比較を 2 つ入れる代わりに `and` で連結します
  （例: `(and (> dx -2) (< dx 2))`）。`if` には必ず `#f` の else 節を付けています。
- **ループ**: メインループは `(do () ((<= lives 0)) ...)` です。このインタプリタの
  `do` は C レベルのループとして実装されているため、再帰によるスタックGrowth が
  なく、フレーム数を制限せずに回せます。爆発ループも `do` です。
- **爆発**: `r = (quotient f 4)` を 3 で頭打ちにし、中心 (行 20, `boomx`) から
  8 方向へ半径 0〜3 に広げます。24 フレーム x 0.125 秒 = 3 秒の間は敵と弾を
  動かさず、描画だけを行います。
- **括弧に注意**: 余分な `)` があるとその時点でトップレベルの読み取りが止まり、
  後続の `display`（ゲームオーバー表示）が実行されません。

## 動作確認

`example/macro-scheme` で以下を実行しました（すべて成功）。

```sh
make                                   # ビルド（変更がなければ Up to date）
make test                              # インタプリタの回帰テスト
./macro-scheme testall.scm              # 組み込み手続きの網羅テスト
make -C games test                     # 全ゲームの出力チェック（shooter を含む）
```

`make -C games test` の結果:

```text
PASS digitalrain.scm (ANSI output present, no errors, rc=124)
PASS starfield.scm (ANSI output present, no errors, rc=124)
PASS fireworks.scm (ANSI output present, no errors, rc=124)
PASS shooter.scm (ANSI output present, no errors, rc=124)
```

（`rc=124` は 3 秒で `timeout` して停止させた想定どおりの終了コードです。）

キー入力をパイプで渡すと移動と射撃を確認できます。

```sh
cd games
printf 'ddddz' | timeout 3 ../macro-scheme shooter.scm > /tmp/shooter_keys.out
# 自機列が 41,42,43,44,45 と移り、45 列から行 18,17,16,... へ弾が上がる
```

残機を 1 に差し替えたコピーを使うと、最後まで素早く確認できます。

```sh
sed -e 's/(define lives 3)/(define lives 1)/' \
    -e 's/(define delay 0.06)/(define delay 0.005)/' \
    -e 's/(define boomN 24)/(define boomN 3)/' \
    -e 's/(define boomDelay 0.125)/(define boomDelay 0.01)/' \
    shooter.scm > /tmp/shooter_test.scm
timeout 25 ../macro-scheme /tmp/shooter_test.scm < /dev/null > /tmp/shooter_over.out 2>/tmp/shooter_over.err
# exit=0, stderr 空, "GAME OVER  SCORE=0" と LIVES=0 と爆発文字が出る
```

無修正の `shooter.scm` を stdin 空で最後まで走らせた場合も、
`LIVES=3 -> 2 -> 1 -> 0`、`GAME OVER  SCORE=0`、爆発の行 17〜22 / 列 37〜43
（半径 0〜3）が観測され、終了コード 0・stderr 空でした。
`printf 'z%.0s' {1..400}` 相当の連射では `SCORE=10` まで加算されました。

## ファイル

- `shooter.scm` — ゲーム本体（このファイル）
- `shooter.md` — この説明
- `Makefile` — `shoot` / `test-shooter` ターゲット
