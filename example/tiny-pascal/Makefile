# Tiny Pascal compiler built with nwcc2

NWCC = ../../nwcc2
RUNTIME = nwcclex.c

tiny-pascal: tiny-pascal.o nwcclex.o
	g++ -o tiny-pascal tiny-pascal.o nwcclex.o

tiny-pascal.c: tiny-pascal.n
	$(NWCC) tiny-pascal.n

tiny-pascal.o: tiny-pascal.c nwcc.h nwcclex.h
	g++ -c -g tiny-pascal.c -o tiny-pascal.o

nwcclex.o: $(RUNTIME) nwcclex.h
	g++ -c -g $(RUNTIME) -o nwcclex.o

clean:
	rm -f tiny-pascal tiny-pascal.o nwcclex.o tiny-pascal.c

test: tiny-pascal
	./tiny-pascal hello.pas
	g++ -o hello hello.c
	./hello
