; Common Lisp 風マクロ (defmacro / macrolet) のテスト。
; 各 display の後ろのコメントが期待する出力。

;; 基本: &body と quasiquote / unquote-splicing
(defmacro my-when (test &body body)
  `(if ,test (begin ,@body)))
(display (my-when #t 1 2 3)) (newline)          ; 3
(display (my-when #f 1 2 3)) (newline)          ; (空行: if の else なしは void)

;; &rest
(defmacro list-of (&rest xs)
  `(list ,@xs))
(display (list-of 1 2 3)) (newline)             ; (1 2 3)

;; 再帰マクロ展開 (my-and は展開結果の中に再び my-and を生成する)
(defmacro my-and (&rest xs)
  (if (null? xs) #t
      (if (null? (cdr xs)) (car xs)
          `(if ,(car xs) (my-and ,@(cdr xs)) #f))))
(display (my-and)) (newline)                    ; #t
(display (my-and 1 2 3)) (newline)              ; 3
(display (my-and 1 #f 3)) (newline)             ; #f

;; マクロが define を生成する
(defmacro defun (name args &body body)
  `(define ,name (lambda ,args ,@body)))
(defun sq (x) (* x x))
(display (sq 7)) (newline)                      ; 49

;; &optional (既定値と supplied-p)
(defmacro opt (a &optional (b 10) (c (+ b 1) cp))
  `(list ,a ,b ,c ,cp))
(display (opt 1)) (newline)                     ; (1 10 11 #f)
(display (opt 1 5)) (newline)                   ; (1 5 6 #f)
(display (opt 1 5 9)) (newline)                 ; (1 5 9 #t)

;; &optional + &rest
(defmacro optrest (a &optional (b 2) &rest r)
  `(list ,a ,b ',r))
(display (optrest 1 3 4 5)) (newline)           ; (1 3 (4 5))

;; &key (既定値、supplied-p、(:keyword var) 指定)
(defmacro kw (&key a (b 2) (c 3 cp) &allow-other-keys)
  `(list ,a ,b ,c ,cp))
(display (kw :a 1 :c 9 :zzz 0)) (newline)       ; (1 2 9 #t)
(display (kw)) (newline)                        ; (() 2 3 #f)
(defmacro kw2 (&key ((:foo x) 5 xp))
  `(list ,x ,xp))
(display (kw2 :foo 7)) (newline)                ; (7 #t)
(display (kw2)) (newline)                       ; (5 #f)

;; 分割代入 (ネストとドット対)
(defmacro nested ((a (b c)) &rest d)
  `(list ,a ,b ,c ',d))
(display (nested (1 (2 3)) 4 5)) (newline)      ; (1 2 3 (4 5))
(defmacro dotted ((a . r))
  `(list ,a ',r))
(display (dotted (1 2 3))) (newline)            ; (1 (2 3))

;; &whole / &aux / &environment
(defmacro whole-test (&whole form x)
  `(list ',form ,x))
(display (whole-test 1)) (newline)              ; ((whole-test 1) 1)
(defmacro aux-test (x &aux (y (+ x 1)))
  `(list ,x ,y))
(display (aux-test 4)) (newline)                ; (4 5)
(defmacro env-test (&environment e x)
  `,x)
(display (env-test 42)) (newline)               ; 42

;; 引数なしマクロ / 既定値が前のパラメータを参照する &optional
(defmacro nothing () 5)
(display (nothing)) (newline)                   ; 5
(defmacro dep-opt (a &optional (b (+ a 1)))
  `(list ,a ,b))
(display (dep-opt 5)) (newline)                 ; (5 6)

;; &rest と &key の併用 (r はキーワード列全体、b は :b の値)
(defmacro rest-key (a &rest r &key b)
  `(list ,a ',r ,b))
(display (rest-key 1 :b 5)) (newline)           ; (1 (:b 5) 5)

;; 関数本体の中で defmacro を使う (ローカルマクロは呼び出し環境を捕捉する)
(define (add-x x)
  (defmacro addx (y) `(+ ,y ,x))
  (addx 10))
(display (add-x 5)) (newline)                   ; 15

;; マクロ名が let 変数で隠されれば通常の手続き呼び出しになる
(display (let ((nothing (lambda () 9))) (nothing))) (newline) ; 9

;; マクロ展開中に GC が走る場合
(defmacro triple (x) `(list ,x ,x ,x))
(define (gc-loop n acc)
  (if (= n 0) acc (gc-loop (- n 1) (triple n))))
(display (car (gc-loop 20000 '()))) (newline)   ; 1
(gc)
(display (triple 7)) (newline)                  ; (7 7 7)

;; マクロ本体から定義済みの関数を呼ぶ (展開時に評価される)
(define (make-add-form x n) `(+ ,x ,n))
(defmacro add3 (x) (make-add-form x 3))
(display (add3 4)) (newline)                    ; 7

;; gensym を使うマクロ
(defmacro swap! (a b)
  (let ((tmp (gensym "tmp")))
    `(let ((,tmp ,a)) (set! ,a ,b) (set! ,b ,tmp))))
(define sx 1)
(define sy 2)
(swap! sx sy)
(display (list sx sy)) (newline)                ; (2 1)

;; macrolet (ローカルマクロとグローバルとのシャドウ)
(defmacro m-val () 1)
(display (m-val)) (newline)                     ; 1
(display (macrolet ((m-val () 2) (twice (x) `(+ ,x ,x)))
           (list (m-val) (twice 21)))) (newline) ; (2 42)
(display (m-val)) (newline)                     ; 1

;; define-macro (Scheme 風の定義構文)
(define-macro (unless2 test &body body)
  `(if ,test #f (begin ,@body)))
(display (unless2 #f 7 8)) (newline)            ; 8

;; マクロがマクロを定義する
(defmacro def-const-macro (name value)
  `(defmacro ,name () ,value))
(def-const-macro ten 10)
(display (ten)) (newline)                       ; 10

;; macroexpand / macroexpand-1
(defmacro inc (x) `(+ ,x 1))
(display (macroexpand-1 '(inc 5))) (newline)    ; (+ 5 1)
(display (macroexpand-1 '(inc (inc 5)))) (newline) ; (+ (inc 5) 1)
(display (macroexpand '(inc (inc 5)))) (newline)   ; (+ (inc 5) 1)
(display (macroexpand '(if #t 1 2))) (newline)     ; (if #t 1 2)
(display (macro-expand '(inc 5))) (newline)        ; (+ 5 1)

;; マクロ展開と末尾呼び出しの併用 (if-not は if に展開される)
(defmacro if-not (c a b) `(if ,c ,b ,a))
(define (countdown n)
  (if-not (= n 0) (countdown (- n 1)) 42))
(display (countdown 100000)) (newline)          ; 42

;; マクロはファーストクラスでない (値として表示すると #<macro name>)
(display inc) (newline)                         ; #<macro inc>
; (display (inc 1))                            ; => 2 (式として使う場合)

;; マクロ定義後に同じ名前を関数で上書きすれば通常の手続きになる
(define (shadowed x) (+ x 100))
(display (shadowed 1)) (newline)                ; 101
