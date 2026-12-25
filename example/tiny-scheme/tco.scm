;; tco.scm - tail-call optimization regression test

(define (loop n acc)
  (if (= n 0) acc (loop (- n 1) (+ acc 1))))
(if (not (= (loop 5000 0) 5000))
    (begin (display "tco direct failed") (newline) (exit 1)))

(define (even?t n) (if (= n 0) #t (odd?t (- n 1))))
(define (odd?t n) (if (= n 0) #f (even?t (- n 1))))
(if (not (and (even?t 5000) (odd?t 5001)))
    (begin (display "tco mutual failed") (newline) (exit 1)))

(define (cond-loop n)
  (cond ((= n 0) 5000) (else (cond-loop (- n 1)))))
(if (not (= (cond-loop 5000) 5000))
    (begin (display "tco cond failed") (newline) (exit 1)))

(define (or-loop n) (or (= n 0) (or-loop (- n 1))))
(if (not (or-loop 5000))
    (begin (display "tco or failed") (newline) (exit 1)))

(define (apply-loop n)
  (if (= n 0) 5000 (apply apply-loop (list (- n 1)))))
(if (not (= (apply-loop 5000) 5000))
    (begin (display "tco apply failed") (newline) (exit 1)))

(display "tco ok")
(newline)
