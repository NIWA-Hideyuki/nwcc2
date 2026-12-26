# Macro Scheme interpreter built with nwcc2 (tiny-scheme + Common Lisp style macros)

NWCC = ../../nwcc2
RUNTIME = nwcclex.c
OBJS = macro-scheme.o nwcclex.o ts_runtime.o ts_parser.o

macro-scheme: $(OBJS)
	g++ -o macro-scheme $(OBJS)

macro-scheme.c: macro-scheme.n ts_runtime.h ts_parser.h
	$(NWCC) macro-scheme.n

macro-scheme.o: macro-scheme.c nwcc.h nwcclex.h ts_runtime.h ts_parser.h
	g++ -c -g macro-scheme.c -o macro-scheme.o

ts_runtime.o: ts_runtime.c ts_runtime.h nwcc.h nwcclex.h
	g++ -c -g ts_runtime.c -o ts_runtime.o

ts_parser.o: ts_parser.c ts_parser.h ts_runtime.h nwcc.h nwcclex.h
	g++ -c -g ts_parser.c -o ts_parser.o

nwcclex.o: $(RUNTIME) nwcclex.h
	g++ -c -g $(RUNTIME) -o nwcclex.o

clean:
	rm -f macro-scheme $(OBJS) macro-scheme.c
	rm -f *.out t[0-9]*.scm tq*.scm tc.scm inc.scm

test: macro-scheme
	./macro-scheme hello.scm
	./macro-scheme feats.scm
	./macro-scheme inkey.scm
	./macro-scheme tco.scm
	./macro-scheme gc.scm
	./macro-scheme testmacro.scm
	./macro-scheme macro-examples.scm
