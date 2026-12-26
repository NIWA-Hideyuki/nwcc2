;; gc.scm - garbage collector regression test

(define (check ok msg)
  (if (not ok)
      (begin (display msg) (newline) (exit 1))))

(define squares (map (lambda (x) (* x x)) '(1 2 3 4 5 6 7 8 9 10)))
(gc)
(check (= (apply + squares) 385) "gc live list failed")

(define cyc (vector 0))
(vector-set! cyc 0 cyc)
(gc)
(check (vector? (vector-ref cyc 0)) "gc cyclic live object failed")
(check (= (vector-length cyc) 1) "gc vector length failed")

(define clos (map (lambda (x) (lambda (y) (+ x y))) '(10 20 30)))
(gc)
(check (= (apply + (map (lambda (f) (f 5)) clos)) 75) "gc closures failed")

(define s (string-append "abc" "def"))
(gc)
(check (string=? s "abcdef") "gc string failed")

(define (churn n)
  (if (= n 0) 2000
      (begin
        (let ((z (vector 0)))
          (vector-set! z 0 z))
        (letrec ((f (lambda (x) (if (= x 0) 0 (f (- x 1))))))
          (f 3))
        (if (= 0 (modulo n 100)) (gc))
        (churn (- n 1)))))
(check (= (churn 2000) 2000) "gc unreachable cycle loop failed")

(display "gc ok")
(newline)
