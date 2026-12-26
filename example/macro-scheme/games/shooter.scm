; games/shooter.scm - シンプルなシューティングゲーム (80 列 x 22 行)
; tiny-basic/games/shooter.bas の tiny-scheme への移植。
; 自機 A を a / d (または左右矢印) で動かし、space (または z) で弾 | を撃つ。
; 敵 V は上から降ってくる。弾が当たると 10 点。敵が自機に当たると残機 -1。
; 被弾時は爆発アニメ (24 フレーム x 0.125 秒 = 3 秒) の間ゲームを止め、
; 自機を中央へ戻して再開する。inkey は非ブロックなので 1 フレームに 1 回読む。

; rnd は [0,1)。floor で整数化する (BASIC の for カウンタによる整数化と同等)。
(define (irand n) (floor (* (rnd) n)))

(define delay 0.06)
(define boomN 24)        ; 爆発アニメのフレーム数
(define boomDelay 0.125)

(define state 0)         ; 0 = プレイ中, 1 = 爆発中
(define boomx 40)        ; 爆発の中心列

; 爆発の上下 / 左右オフセット (中心的 8 方向)
(define oy (vector -1 -1 -1 0 0 1 1 1))
(define ox (vector -1 0 1 -1 1 -1 0 1))
(define ec (vector "*" "+" "x" "*"))

; 敵 8 体 (列 / 行 / 生存), 弾 6 発 (列 / 行 / 生存)
(define ex (make-vector 8 0))
(define ey (make-vector 8 0))
(define ea (make-vector 8 0))
(define bx (make-vector 6 0))
(define by (make-vector 6 0))
(define ba (make-vector 6 0))

(define px 40)
(define score 0)
(define lives 3)
(define cool 0)

; ---- 描画ヘルパ ----------------------------------------------------------
; 数値は number->string で文字列にしてから string-append で連結する。
(define (cursor row col)
  (string-append "\e[" (number->string row) ";" (number->string col) "H"))

(define (draw-hud)
  (display (string-append (cursor 1 1) "\e[97mSCORE="
                          (number->string score) "  LIVES="
                          (number->string lives))))

(define (draw-enemies)
  (do ((j 0 (+ j 1)))
      ((= j 8))
    (if (= (vector-ref ea j) 1)
        (let ((row (vector-ref ey j)))
          (if (and (> row 0) (< row 22))
              (display (string-append (cursor row (vector-ref ex j)) "\e[91mV"))
              #f))
        #f)))

(define (draw-bullets)
  (do ((b 0 (+ b 1)))
      ((= b 6))
    (if (= (vector-ref ba b) 1)
        (display (string-append (cursor (vector-ref by b) (vector-ref bx b))
                                "\e[93m|"))
        #f)))

; ---- 敵の初期配置 --------------------------------------------------------
(do ((j 0 (+ j 1)))
    ((= j 8))
  (vector-set! ex j (+ (irand 77) 2))   ; 列 2..78
  (vector-set! ey j (irand 12))         ; 行 0..11
  (vector-set! ea j 1))

; ---- メインループ (フレーム数の上限なし。残機 0 で自然に抜ける) ----------
(do () ((<= lives 0))
  (clr)

  ; ---- キー入力 ----
  (let ((k (inkey)))
    ; キーの別名を正規化 (A->a, D->d, z->space)
    (if (= k 65) (set! k 97) #f)
    (if (= k 68) (set! k 100) #f)
    (if (= k 122) (set! k 32) #f)

    (if (= k 97)
        (if (> px 2) (set! px (- px 1)) #f)
        #f)
    (if (= k 100)
        (if (< px 78) (set! px (+ px 1)) #f)
        #f)
    ; 矢印は ESC [ C (67)=右 / ESC [ D (68)=左 の 3 バイトを続けて読む
    (if (= k 27)
        (begin
          (inkey)                       ; '[' を読み飛ばす
          (let ((k3 (inkey)))
            (if (= k3 68)
                (if (> px 2) (set! px (- px 1)) #f)
                #f)
            (if (= k3 67)
                (if (< px 78) (set! px (+ px 1)) #f)
                #f)))
        #f)

    ; ---- 弾の発射 (6 フレームのクールダウン、同時 6 発まで) ----
    (if (> cool 0) (set! cool (- cool 1)) #f)
    (if (and (= k 32) (= cool 0))
        (let ((fired 0))
          (do ((b 0 (+ b 1)))
              ((= b 6))
            (if (and (= (vector-ref ba b) 0) (= fired 0))
                (begin
                  (vector-set! bx b px)
                  (vector-set! by b 19)
                  (vector-set! ba b 1)
                  (set! fired 1)
                  (set! cool 6))
                #f)))
        #f))

  ; ---- 敵を降らせる (下端を過ぎても残機は減らず上へ戻すだけ) ----
  (do ((j 0 (+ j 1)))
      ((= j 8))
    (if (= (vector-ref ea j) 1)
        (begin
          (vector-set! ey j (+ (vector-ref ey j) 1))
          (if (> (vector-ref ey j) 21)
              (begin
                (vector-set! ex j (+ (irand 77) 2))
                (vector-set! ey j 0))
              #f))
        #f))

  ; ---- 自機と敵の衝突 (同じ行 20、列の差 -1..+1。1 フレーム最大 1 機) ----
  (let ((hit 0))
    (do ((j 0 (+ j 1)))
        ((= j 8))
      (if (and (= (vector-ref ea j) 1)
               (= hit 0)
               (= (vector-ref ey j) 20))
          (let ((dx (- (vector-ref ex j) px)))
            (if (and (> dx -2) (< dx 2))
                (begin
                  (set! lives (- lives 1))
                  (set! hit 1)
                  (set! state 1)
                  (set! boomx px)
                  (vector-set! ex j (+ (irand 77) 2))
                  (vector-set! ey j 0))
                #f))
          #f))
    (if (< lives 0) (set! lives 0) #f))

  ; ---- 弾を上へ動かす ----
  (do ((b 0 (+ b 1)))
      ((= b 6))
    (if (= (vector-ref ba b) 1)
        (begin
          (vector-set! by b (- (vector-ref by b) 1))
          (if (< (vector-ref by b) 1) (vector-set! ba b 0) #f))
        #f))

  ; ---- 当たり判定 (列一致、行の差 ±1。命中で 10 点、敵は上へ再出現) ----
  (do ((b 0 (+ b 1)))
      ((= b 6))
    (if (= (vector-ref ba b) 1)
        (do ((j 0 (+ j 1)))
            ((= j 8))
          (if (and (= (vector-ref ea j) 1)
                   (= (vector-ref bx b) (vector-ref ex j)))
              (let ((dy (- (vector-ref by b) (vector-ref ey j))))
                (if (and (> dy -2) (< dy 2))
                    (begin
                      (vector-set! ea j 0)
                      (vector-set! ba b 0)
                      (set! score (+ score 10))
                      (vector-set! ex j (+ (irand 77) 2))
                      (vector-set! ey j 0)
                      (vector-set! ea j 1))
                    #f))
              #f))
        #f))

  ; ---- 描画 ----
  (draw-hud)
  (draw-enemies)
  (draw-bullets)
  (display (string-append (cursor 20 px) "\e[96mA"))
  (sleep delay)

  ; ---- 被弾時: 爆発アニメの間ゲームを止め、自機を中央へ再配置 ----
  (if (= state 1)
      (begin
        (do ((f 1 (+ f 1)))
            ((> f boomN))
          (clr)
          (draw-hud)
          (draw-enemies)                ; 敵と弾は動かさずその場に描く
          (draw-bullets)
          ; 半径 r = floor(f/4) = 0..3 (quotient は正の値で floor と同じ)
          (let ((r (let ((rr (quotient f 4))) (if (> rr 3) 3 rr))))
            (do ((k 0 (+ k 1)))
                ((= k 8))
              (let ((row (+ 20 (* (vector-ref oy k) r)))
                    (col (+ boomx (* (vector-ref ox k) r))))
                (if (and (> row 0) (< row 23) (> col 0) (< col 81))
                    (display (string-append (cursor row col)
                                            (if (< r 2) "\e[93m" "\e[91m")
                                            (vector-ref ec r)))
                    #f))))
          (sleep boomDelay))
        (set! px 40)
        (set! cool 0)
        (set! state 0))
      #f))

(display (string-append (cursor 22 1) "\e[97mGAME OVER  SCORE="
                        (number->string score)))
(newline)
