# Tiny Forth interpreter built with nwcc2

NWCC = ../../nwcc2
RUNTIME = nwcclex.c
OBJS = tiny-forth.o nwcclex.o tf_runtime.o

tiny-forth: $(OBJS)
	g++ -o tiny-forth $(OBJS)

tiny-forth.c: tiny-forth.n tf_runtime.h
	$(NWCC) tiny-forth.n

tiny-forth.o: tiny-forth.c nwcc.h nwcclex.h tf_runtime.h
	g++ -c -g tiny-forth.c -o tiny-forth.o

tf_runtime.o: tf_runtime.c tf_runtime.h nwcc.h nwcclex.h
	g++ -c -g tf_runtime.c -o tf_runtime.o

nwcclex.o: $(RUNTIME) nwcclex.h
	g++ -c -g $(RUNTIME) -o nwcclex.o

test: tiny-forth
	./run_tests.sh

clean:
	rm -f tiny-forth $(OBJS) tiny-forth.c
	rm -f hello.c fib.c
	rm -f tests/*.c tests/*.out tests/*.diff tests/*.err tests/*.bin
