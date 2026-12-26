; games/fireworks.scm - firework particle bursts
; Port of tiny-basic/games/fireworks.bas to tiny-scheme.
; Three shells (80 particles each) open together, hold, then fade to gray.

(define (irand n) (floor (* (rnd) n)))

(define delay 0.12)
(define expandN 5)
(define holdN 17)
(define fadeN 6)          ; unused directly, kept for parity with the BASIC
(define cycleN 28)

(define px (make-vector 240 0))
(define py (make-vector 240 0))
(define vx (make-vector 240 0))
(define vy (make-vector 240 0))
(define col (make-vector 240 0))
(define cx (make-vector 3 0))
(define cy (make-vector 3 0))
(define cs (vector "\e[91m" "\e[93m" "\e[92m"
                   "\e[94m" "\e[95m" "\e[96m"))

; speeds and colors are chosen once and reused
(do ((i 0 (+ i 1)))
    ((= i 240))
  (vector-set! vx i (- (irand 3) 1))
  (vector-set! vy i (- (irand 3) 1))
  (vector-set! col i (irand 6)))

(define phase 0)

(do ((frame 1 (+ frame 1)))
    ((> frame 120))
  (if (= phase 0)
      (begin
        (do ((g 0 (+ g 1)))
            ((= g 3))
          (vector-set! cx g (+ (irand 79) 2))
          (vector-set! cy g (+ (irand 7) 8)))
        (do ((i 0 (+ i 1)))
            ((= i 240))
          (let ((g (cond ((<= i 79) 0)
                         ((<= i 159) 1)
                         (else 2))))
            ; re-seed vy each launch, as the BASIC does, so gravity never accumulates
            (vector-set! vy i (- (irand 3) 1))
            (vector-set! px i (vector-ref cx g))
            (vector-set! py i (vector-ref cy g)))))
      #f)

  (if (<= phase expandN)
      (do ((i 0 (+ i 1)))
          ((= i 240))
        (vector-set! px i (+ (vector-ref px i) (vector-ref vx i)))
        (vector-set! py i (+ (vector-ref py i) (vector-ref vy i))))
      #f)

  (clr)
  (do ((i 0 (+ i 1)))
      ((= i 240))
    (let ((x (vector-ref px i))
          (y (vector-ref py i)))
      (if (and (> x 0) (< x 81) (> y 0) (< y 23))
          (display (string-append "\e[" (number->string y) ";"
                                  (number->string x) "H"
                                  (if (> phase (+ expandN holdN))
                                      "\e[90m"
                                      (vector-ref cs (vector-ref col i)))
                                  "*"))
          #f)))

  (sleep delay)
  (set! phase (+ phase 1))
  (if (> phase cycleN)
      (set! phase 0)
      #f))
