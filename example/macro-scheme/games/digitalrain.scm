; games/digitalrain.scm - Matrix digital rain
; Port of tiny-basic/games/digitalrain.bas to tiny-scheme.
; 80 columns of green falling characters; the leading character is white.

; rnd is [0,1); floor makes it an integer index, like the BASIC
; "for z = 0 to rnd*N step 1 : q = z : next" integerization idiom.
(define (irand n) (floor (* (rnd) n)))

(define y (make-vector 80 0))
(define cs (vector "0" "1" "A" "F" "*"))

; initial column positions 0..19
(do ((i 0 (+ i 1)))
    ((= i 80))
  (vector-set! y i (irand 20)))

(do ((frame 1 (+ frame 1)))
    ((> frame 120))
  (clr)
  (do ((i 0 (+ i 1)))
      ((= i 80))
    (let ((col (+ i 1)))
      (do ((k 0 (+ k 1)))
          ((= k 7))
        (let ((rr (- (vector-ref y i) k)))
          (if (> rr 0)
              (let ((ch (vector-ref cs (irand 5))))
                (display (string-append "\e[" (number->string rr) ";"
                                        (number->string col) "H\e["
                                        (if (= k 0) "97m" "32m")
                                        ch)))
              #f)))
      (let ((next (+ (vector-ref y i) 1)))
        (vector-set! y i (if (> next 20) 0 next)))))
  (sleep 0.05))
