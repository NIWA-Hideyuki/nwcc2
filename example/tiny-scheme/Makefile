# Tiny Scheme interpreter built with nwcc2

NWCC = ../../nwcc2
RUNTIME = nwcclex.c
OBJS = tiny-scheme.o nwcclex.o ts_runtime.o ts_parser.o

tiny-scheme: $(OBJS)
	g++ -o tiny-scheme $(OBJS)

tiny-scheme.c: tiny-scheme.n ts_runtime.h ts_parser.h
	$(NWCC) tiny-scheme.n

tiny-scheme.o: tiny-scheme.c nwcc.h nwcclex.h ts_runtime.h ts_parser.h
	g++ -c -g tiny-scheme.c -o tiny-scheme.o

ts_runtime.o: ts_runtime.c ts_runtime.h nwcc.h nwcclex.h
	g++ -c -g ts_runtime.c -o ts_runtime.o

ts_parser.o: ts_parser.c ts_parser.h ts_runtime.h nwcc.h nwcclex.h
	g++ -c -g ts_parser.c -o ts_parser.o

nwcclex.o: $(RUNTIME) nwcclex.h
	g++ -c -g $(RUNTIME) -o nwcclex.o

clean:
	rm -f tiny-scheme $(OBJS) tiny-scheme.c
	rm -f *.out t[0-9]*.scm tq*.scm tc.scm inc.scm

test: tiny-scheme
	./tiny-scheme hello.scm
	./tiny-scheme feats.scm
	./tiny-scheme inkey.scm
	./tiny-scheme tco.scm
	./tiny-scheme gc.scm
