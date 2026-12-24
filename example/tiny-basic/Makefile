# Tiny BASIC interpreter built with nwcc2
NWCC = ../../nwcc2
RUNTIME = nwcclex.c
OBJS = tiny-basic.o nwcclex.o basic_runtime.o

tiny-basic: $(OBJS)
	g++ -o tiny-basic $(OBJS)

tiny-basic.c: tiny-basic.n basic_runtime.h
	$(NWCC) tiny-basic.n

tiny-basic.o: tiny-basic.c nwcc.h nwcclex.h basic_runtime.h
	g++ -c -g tiny-basic.c -o tiny-basic.o

basic_runtime.o: basic_runtime.c basic_runtime.h nwcc.h nwcclex.h
	g++ -c -g basic_runtime.c -o basic_runtime.o

nwcclex.o: $(RUNTIME) nwcclex.h
	g++ -c -g $(RUNTIME) -o nwcclex.o

test:
	$(MAKE) -C tests test

clean:
	rm -f tiny-basic $(OBJS) tiny-basic.c
