# Test / run targets for the macro-scheme game ports.
# The fixed-length animations (digitalrain/starfield/fireworks) run 120 frames
# and then exit; `make shoot` runs the frame-unbounded shooter game, which
# ends by itself when lives reach 0.  `timeout` stops the animations early so
# a test checks the partial output for ANSI cursor/color escapes and errors.

SCHEME := ../macro-scheme
TIMEOUT := 3
SHELL := /bin/bash

.PHONY: all test test-digitalrain test-starfield test-fireworks test-shooter shoot clean

all: test

test: test-digitalrain test-starfield test-fireworks test-shooter

# Run one game, assert it produced ANSI escapes and reported no interpreter
# error.  Exit 124 is the expected result of stopping the animation early.
define RUN_GAME
	@set +e; \
	timeout $(TIMEOUT) $(SCHEME) $(1).scm > $(1).out 2>&1; rc=$$?; \
	set -e; \
	if [ $$rc -ne 124 ] && [ $$rc -ne 0 ]; then \
	  echo "FAIL $(1).scm: unexpected exit $$rc"; cat -v $(1).out; exit 1; \
	fi; \
	if ! cat -v $(1).out | grep -q '\^\[\['; then \
	  echo "FAIL $(1).scm: no ANSI escape sequences in output"; exit 1; \
	fi; \
	if grep -qiE 'error|unbound|bad syntax|out of range' $(1).out; then \
	  echo "FAIL $(1).scm: interpreter error in output"; cat -v $(1).out; exit 1; \
	fi; \
	echo "PASS $(1).scm (ANSI output present, no errors, rc=$$rc)"
endef

test-digitalrain:
	$(call RUN_GAME,digitalrain)

test-starfield:
	$(call RUN_GAME,starfield)

test-fireworks:
	$(call RUN_GAME,fireworks)

# フレーム上限なしのシューティングゲーム。3 秒で timeout して partial output を検査する。
test-shooter:
	$(call RUN_GAME,shooter)

# 対話実行: 残機が 0 になるまで自動終了するので timeout は不要。
# ゲーム本体はファイルから読まれるため stdin は inkey に使える。
shoot:
	$(SCHEME) shooter.scm

clean:
	rm -f *.out
