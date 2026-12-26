;;; macro-examples.scm — macro-scheme ならではの例題集
;;;
;;; 実行方法:
;;;   ./macro-scheme macro-examples.scm
;;;
;;; 各例題は「問題」「解答」「実行結果」の順で並んでいます。
;;; 実行結果は直後のコメントのとおりになるはずです。

;; ============================================================
;; 例題 1: my-when — &body と quasiquote の基本
;;
;; 問題: (my-when 条件 式...) を (if 条件 (begin 式...) #f) に展開する
;;       マクロを定義せよ。
;; ============================================================

(defmacro my-when (test &body body)
  `(if ,test (begin ,@body) #f))

(display (my-when #t (+ 1 1) (+ 2 3))) (newline)   ; 5
(display (my-when #f 'never)) (newline)            ; #f

;; ============================================================
;; 例題 2: my-or — 再帰展開・短絡評価・gensym
;;
;; 問題: 引数を左から順に評価し、最初の真値を返す my-or を定義せよ。
;;       各引数は高々 1 回しか評価してはならない。
;;       引数がなければ #f を返す。
;; ============================================================

(defmacro my-or (&rest forms)
  (cond ((null? forms) #f)
        ((null? (cdr forms)) (car forms))
        (else
         (let ((tmp (gensym "or")))
           `(let ((,tmp ,(car forms)))
              (if ,tmp ,tmp (my-or ,@(cdr forms))))))))

(define eval-count 0)
(define (tick! v)
  (set! eval-count (+ eval-count 1))
  v)

(display (my-or #f (tick! 'first) (tick! 'second))) (newline) ; first
(display eval-count) (newline)                                ; 1
(display (my-or)) (newline)                                   ; #f

;; ============================================================
;; 例題 3: swap! / inc! — 代入先を操作するマクロ
;;
;; 問題: (swap! a b) で変数 a と b の値を入れ替えるマクロと、
;;       (inc! place [delta]) で place を delta だけ増やすマクロを定義せよ。
;;       swap! の一時変数は呼び出し側の変数と衝突しないようにせよ。
;; ============================================================

(defmacro swap! (a b)
  (let ((tmp (gensym "swap")))
    `(let ((,tmp ,a))
       (set! ,a ,b)
       (set! ,b ,tmp))))

(defmacro inc! (place &optional (delta 1))
  `(set! ,place (+ ,place ,delta)))

(define x 10)
(define y 20)
(swap! x y)
(display (list x y)) (newline)      ; (20 10)
(inc! x)
(display x) (newline)               ; 21
(inc! x 5)
(display x) (newline)               ; 26

;; ============================================================
;; 例題 4: dolist — 分割代入・&body・ループ生成
;;
;; 問題: (dolist (変数 リスト) 本体...) を named let に展開せよ。
;;       変数にはリストの各要素が順に束縛される。
;;       本体で使う内部変数が呼び出し側と衝突しないようにせよ。
;; ============================================================

(defmacro dolist ((var lst) &body body)
  (let ((walk (gensym "walk"))
        (cur (gensym "cur")))
    `(let ,walk ((,cur ,lst))
       (if (pair? ,cur)
           (let ((,var (car ,cur)))
             ,@body
             (,walk (cdr ,cur)))
           #f))))

(define total 0)
(dolist (n '(1 2 3 4))
  (set! total (+ total n)))
(display total) (newline)           ; 10

(dolist (item '(a b))
  (display item))
(newline)                           ; ab

;; ============================================================
;; 例題 5: defrecord — マクロが define の束を生成する
;;
;; 問題: (defrecord 名前 フィールド...) で次の 3 種類を定義するマクロを書け。
;;       - コンストラクタ (make-名前 フィールド...)
;;       - 述語 (名前? obj)
;;       - 各フィールドのアクセサ (名前-フィールド obj)
;;       レコードは (名前 フィールド1 フィールド2 ...) のリストで表す。
;; ============================================================

(define (sym-join a b)
  (string->symbol (string-append (symbol->string a) (symbol->string b))))

(defmacro defrecord (name &rest fields)
  (let ((ctor (sym-join 'make- name))
        (pred (sym-join name '?)))
    `(begin
       (define (,ctor ,@fields)
         (list ',name ,@fields))
       (define (,pred obj)
         (and (pair? obj) (equal? (car obj) ',name)))
       ,@(let loop ((fs fields) (i 1) (acc '()))
           (if (null? fs)
               (reverse acc)
               (loop (cdr fs)
                     (+ i 1)
                     (cons `(define (,(sym-join name (sym-join '- (car fs))) obj)
                              (list-ref obj ,i))
                           acc)))))))

(defrecord point x y)
(define pt (make-point 3 4))
(display (list (point? pt) (point-x pt) (point-y pt))) (newline) ; (#t 3 4)
(display (point? '(point 0 0))) (newline)                       ; #t
(display (point? 42)) (newline)                                 ; #f

;; ============================================================
;; 例題 6: macrolet — レキシカルなローカルマクロ
;;
;; 問題: 大域マクロ scale を定義し、macrolet の中でだけ別の scale に
;;       差し替えてみよ。macrolet の外では元の scale が有効なことを確認せよ。
;; ============================================================

(defmacro scale (x) `(* ,x 10))

(display (scale 4)) (newline)   ; 40
(display (macrolet ((scale (x) `(* ,x 100)))
           (scale 4))) (newline) ; 400
(display (scale 4)) (newline)   ; 40

;; ============================================================
;; 例題 7: &key と &optional — 展開時のオプション指定
;;
;; 問題: (debug-print expr [:prefix 文字列] [:label 文字列]) を定義せよ。
;;       prefix の既定値は "=> "、label は省略時は表示しない。
;;       式 expr を表示したあと、expr の値を返す。
;; ============================================================

(defmacro debug-print (expr &key (prefix "=> ") (label #f))
  `(begin
     (if ,label
         (begin (display ,label) (display ": ")))
     (display ,prefix)
     (display ,expr)
     (newline)
     ,expr))

(debug-print (+ 1 2))                            ; => 3
(debug-print (* 2 3) :label "calc" :prefix "= ") ; calc: = 6

;; ============================================================
;; 例題 8: マクロがマクロを定義する
;;
;; 問題: (def-const-macro 名前 値) で常に 値 を返す引数なしマクロを定義せよ。
;;       さらに (def-alias new old) で old と同じ展開になるマクロを定義せよ。
;; ============================================================

(defmacro def-const-macro (name value)
  `(defmacro ,name () ,value))

(defmacro def-alias (new old)
  `(defmacro ,new (&rest args) (cons ',old args)))

(def-const-macro answer 42)
(def-alias my-list list)
(def-alias my-plus +)

(display (answer)) (newline)          ; 42
(display (my-list 1 2 3)) (newline)   ; (1 2 3)
(display (my-plus 4 5)) (newline)     ; 9

;; ============================================================
;; 例題 9: aif — 意図的な変数捕獲（非衛生マクロならでは）
;;
;; 問題: (aif 条件 真式 偽式) を定義せよ。
;;       条件の値を 真式 の中で it として参照できるようにせよ。
;;       条件は 1 回しか評価してはならない。
;; ============================================================

(defmacro aif (test then else)
  `(let ((it ,test))
     (if it ,then ,else)))

(display (aif (member 2 '(1 2 3)) (length it) 'none)) (newline) ; 2
(display (aif #f (length it) 'none)) (newline)                  ; none

;; ============================================================
;; 例題 10: while — 制御構造マクロと末尾位置
;;
;; 問題: (while 条件 本体...) を定義せよ。
;;       条件が真の間、本体を繰り返し実行する。
;;       再帰呼び出しが named let で末尾位置になるようにせよ。
;; ============================================================

(defmacro while (test &body body)
  (let ((loop (gensym "while")))
    `(let ,loop ()
       (if ,test
           (begin ,@body (,loop))
           #f))))

(define i 0)
(while (< i 3)
  (display i)
  (set! i (+ i 1)))
(newline)
(display i) (newline)   ; 3

;; ============================================================
;; 例題 11: macroexpand-1 / macroexpand で展開を確認する
;;
;; 問題: unless2 を定義し、その呼び出しが 1 段でどう展開されるか
;;       macroexpand-1 と macroexpand で確認せよ。
;; ============================================================

(defmacro unless2 (test &body body)
  `(if ,test #f (begin ,@body)))

(display (macroexpand-1 '(unless2 #t 1 2))) (newline) ; (if #t #f (begin 1 2))
(display (macroexpand '(unless2 #t 1 2))) (newline)   ; (if #t #f (begin 1 2))
(display (macroexpand-1 '(my-when c 1 2))) (newline)  ; (if c (begin 1 2) #f)
