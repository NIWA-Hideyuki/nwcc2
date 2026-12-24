# Tiny BASIC テストドライバ
# tests/*.bas を BASIC→C コンパイラ (tiny-basic-compiler) で C に変換し、
# cc でバイナリにビルドして `make test` で実行する。
#
#   make          全 .bas をビルドして実行 (既定ターゲット)
#   make test     同上
#   make clean    生成物を削除

BASE    := ..
NWCC    := $(BASE)/../../nwcc2
TBC     := $(BASE)/tiny-basic-compiler
TBC_C   := $(BASE)/tiny-basic-compiler.c
RUNTIME := $(BASE)/nwcclex.c
RUNTIME_H := $(BASE)/nwcclex.h
NWCC_H  := $(BASE)/nwcc.h

BAS  := $(wildcard *.bas)
BINS := $(BAS:.bas=)

.PHONY: test clean

# 既定ターゲット: 全テストをビルドして実行
test: $(BINS)
	@total=0; fail=0; \
	for b in $(BINS); do \
		total=$$((total + 1)); \
		echo "==== $$b ===="; \
		if ./$$b; then :; else echo "FAIL: $$b"; fail=$$((fail + 1)); fi; \
	done; \
	echo "-----"; echo "$$((total - fail))/$$total passed"; \
	[ $$fail -eq 0 ]

# .bas -> .c (BASIC→C コンパイラは入力と同じ dir に .c を出力する)
%.c: %.bas $(TBC)
	$(TBC) $<

# .c -> バイナリ (cc でコンパイル)
%: %.c
	$(CC) -o $@ $<

# コンパイラ本体: grammar から生成してリンク
$(TBC_C): $(BASE)/tiny-basic-compiler.n
	cd $(BASE) && ../../nwcc2 tiny-basic-compiler.n

$(TBC): $(TBC_C) $(RUNTIME) $(RUNTIME_H) $(NWCC_H)
	$(CXX) -o $(TBC) $(TBC_C) $(RUNTIME)

clean:
	rm -f $(BINS) $(BAS:.bas=.c)
	rm -f $(TBC) $(TBC_C)
