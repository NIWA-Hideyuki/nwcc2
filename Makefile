# 初回ビルド (nwcc2 バイナリが無い場合) は同梱の nwcc.c/nwcclex.c から stage0 を作る。
STAGE0 = if [ ! -x ./nwcc2 ]; then g++ -o nwcc2 -g nwcc.c nwcclex.c && cp nwcc2 bin/.; fi

all	: nwcc2

nwcc2	: nwcc.o nwcclex.o
	g++ -o nwcc2 -g  nwcc.o  nwcclex.o
	cp nwcc2 bin/.

nwcc.o	:	nwcc.c nwcc.h nwcclex.h
	@$(STAGE0)
	./nwcc2 nwcc.n
	#indent nwcc.c
	g++ -c -g   nwcc.c

nwcclex.o	:	nwcclex.c nwcclex.h nwcc.h
	g++ -c -g   nwcclex.c

nwcc.c		:	nwcc.n
	@$(STAGE0)
	./nwcc2 nwcc.n
	#indent nwcc.c

nwcclex.c		:	nwcclex.n
	@$(STAGE0)
	./nwcc2 nwcclex.n
	#indent nwcclex.c

.PHONY: test clean bootstrap check-fixed-point

test	: nwcc2
	$(MAKE) -C tests test

# 2 パスのブートストラップ: stage0 (カレントの nwcc2) で nwcc.c/nwcclex.c を
# 生成し、それをコンパイルした stage1 で再生成して固定点を確認する。
bootstrap	: nwcc2
	mkdir -p .bootstrap
	cp nwcc.n nwcclex.n .bootstrap/
	cd .bootstrap && ../nwcc2 nwcc.n && ../nwcc2 nwcclex.n
	cp .bootstrap/nwcc.c nwcc.c
	cp .bootstrap/nwcclex.c nwcclex.c
	g++ -g -o nwcc2.stage1 nwcc.c nwcclex.c
	mv nwcc2.stage1 nwcc2
	cp nwcc2 bin/.
	cd .bootstrap && ../nwcc2 nwcc.n && ../nwcc2 nwcclex.n
	cmp .bootstrap/nwcc.c nwcc.c
	cmp .bootstrap/nwcclex.c nwcclex.c
	@echo "bootstrap fixed point OK"

# 再生成結果がリポジトリの nwcc.c/nwcclex.c と一致するかだけを確認する。
check-fixed-point	: nwcc2
	mkdir -p .bootstrap
	cp nwcc.n nwcclex.n .bootstrap/
	cd .bootstrap && ../nwcc2 nwcc.n && ../nwcc2 nwcclex.n
	cmp .bootstrap/nwcc.c nwcc.c
	cmp .bootstrap/nwcclex.c nwcclex.c
	@echo "fixed point OK"

clean	:
	rm -f nwcc.o
	rm -f nwcclex.o
	rm -f *~
	rm -f '#'*
	rm -rf .bootstrap
