; games/starfield.scm - parallax starfield
; Port of tiny-basic/games/starfield.bas to tiny-scheme.
; 120 stars fall top-to-bottom at different speeds (80 cols x 22 rows).
; Faster stars are brighter; the slowest are dim gray.

(define (irand n) (floor (* (rnd) n)))

(define sy (make-vector 120 0))   ; row per star
(define sx (make-vector 120 0))   ; column per star
(define sp (make-vector 120 0))   ; speed per star (1..3)
(define cs (vector "." "*" "+"))

; initialization; mirrors the BASIC for-counter integerization
(do ((i 0 (+ i 1)))
    ((= i 120))
  (vector-set! sy i (irand 21))          ; 0..20
  (vector-set! sx i (irand 79))          ; 0..78
  (vector-set! sp i (+ (irand 3) 1)))    ; 1..3

(do ((frame 1 (+ frame 1)))
    ((> frame 120))
  (clr)
  (do ((i 0 (+ i 1)))
      ((= i 120))
    (let ((row (vector-ref sy i))
          (col (+ (vector-ref sx i) 2))
          (ch (vector-ref cs (irand 3)))
          (speed (vector-ref sp i)))
      (if (> row 0)
          (display (string-append "\e[" (number->string row) ";"
                                  (number->string col) "H\e["
                                  (cond ((= speed 3) "97m")
                                        ((= speed 2) "96m")
                                        (else "90m"))
                                  ch))
          #f)
      (let ((next (+ row speed)))
        (vector-set! sy i (if (> next 22) 0 next)))))
  (sleep 0.05))
