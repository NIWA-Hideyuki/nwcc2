#!/bin/sh
# nwcc 全体テスト: 自己ホスト、例題、生成パーサの動作と回帰テスト
set -u

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
NWCC="$ROOT/nwcc2"
CXX=${CXX:-g++}
TMP=$(mktemp -d "${TMPDIR:-/tmp}/nwcc-tests.XXXXXX") || exit 1
trap 'rm -rf "$TMP"' EXIT INT TERM

PASS=0
FAIL=0

pass() { PASS=$((PASS + 1)); printf 'ok   %s\n' "$1"; }
fail() {
    FAIL=$((FAIL + 1))
    printf 'FAIL %s\n' "$1"
    if [ -n "${2:-}" ]; then
        printf '     %s\n' "$2"
    fi
}
detail() {
    if [ -f "$1" ]; then
        tail -n 4 "$1" | tr '\n' ' '
    fi
}

nwcc_in() {
    d=$1
    shift
    (cd "$d" && timeout 10 "$NWCC" "$@")
}

gen_in() {
    (cd "$1" && timeout 10 "$NWCC" "$2")
}

# nwcclex.o を一度だけコンパイルして生成パーサのリンクに使う
if "$CXX" -O0 -I "$ROOT" -c "$ROOT/nwcclex.c" -o "$TMP/nwcclex.o" \
        >"$TMP/nwcclex.log" 2>&1; then
    pass "compile nwcclex.c for generated parsers"
else
    fail "compile nwcclex.c for generated parsers" "$(detail "$TMP/nwcclex.log")"
    printf '-----\n%d passed, %d failed\n' "$PASS" "$FAIL"
    exit 1
fi

compile_parser() {
    d=$1
    timeout 30 "$CXX" -O0 -I "$ROOT" -o "$d/parser" "$d/g.c" "$TMP/nwcclex.o" \
        >"$d/cc.log" 2>&1
}

# ------------------------------------------------------------
# 自己ホスト: 生成結果がリポジトリ内の固定点と一致するか
# ------------------------------------------------------------
mkdir -p "$TMP/selfhost"
cp "$ROOT/nwcc.n" "$ROOT/nwcclex.n" "$TMP/selfhost/"
if nwcc_in "$TMP/selfhost" nwcc.n >"$TMP/selfhost/nw.out" 2>"$TMP/selfhost/nw.err" \
        && nwcc_in "$TMP/selfhost" nwcclex.n >"$TMP/selfhost/lx.out" 2>"$TMP/selfhost/lx.err"; then
    if cmp -s "$TMP/selfhost/nwcc.c" "$ROOT/nwcc.c" \
            && cmp -s "$TMP/selfhost/nwcclex.c" "$ROOT/nwcclex.c"; then
        pass "self-host fixed point (nwcc.c, nwcclex.c)"
    else
        fail "self-host fixed point (nwcc.c, nwcclex.c)" "generated files differ from repository"
    fi
else
    fail "self-host generation" "$(detail "$TMP/selfhost/nw.err") $(detail "$TMP/selfhost/lx.err")"
fi

if "$CXX" -O0 -I "$ROOT" -o "$TMP/selfhost/nwcc_self" \
        "$TMP/selfhost/nwcc.c" "$TMP/selfhost/nwcclex.c" \
        >"$TMP/selfhost/cc.log" 2>&1; then
    pass "self-generated nwcc compiles"
else
    fail "self-generated nwcc compiles" "$(detail "$TMP/selfhost/cc.log")"
fi

# ------------------------------------------------------------
# 例題のビルドとテスト
# ------------------------------------------------------------
for ex in tiny-basic tiny-forth tiny-pascal tiny-scheme macro-scheme; do
    # 入力を /dev/null にして実行する: inkey を使うテストが端末の stdin を
    # 触ると、timeout が作る背面プロセスグループで tcsetattr が SIGTTOU に
    # より停止し、テストがハングする (端末から make test を実行した場合)。
    if (cd "$ROOT/example/$ex" && make >/dev/null && timeout 120 make test </dev/null) \
            >"$TMP/example-$ex.log" 2>&1; then
        pass "example: $ex"
    else
        fail "example: $ex" "$(detail "$TMP/example-$ex.log")"
    fi
done

# ------------------------------------------------------------
# 基本的な生成パーサの動作
# ------------------------------------------------------------
D="$TMP/basic"
mkdir -p "$D"
cat >"$D/g.n" <<'EOF'
Suffix in, out;
Syntax Main;
Main = "a" "b" </ fprintf(pr, "AB\n"); /> ;
EOF
if gen_in "$D" g.n >"$D/nw.log" 2>&1 && compile_parser "$D"; then
    printf 'a b\n' >"$D/input.in"
    if (cd "$D" && timeout 10 ./parser input.in) >"$D/run.log" 2>&1 \
            && printf 'AB\n' | cmp -s - "$D/input.out"; then
        pass "generate and run basic parser"
    else
        fail "generate and run basic parser" "$(detail "$D/run.log")"
    fi
else
    fail "generate and compile basic parser" "$(detail "$D/nw.log") $(detail "$D/cc.log")"
fi

D="$TMP/stdout"
mkdir -p "$D"
cat >"$D/g.n" <<'EOF'
Suffix in;
Syntax Main;
Main = </ fprintf(pr, "TO_STDOUT\n"); /> ;
EOF
if gen_in "$D" g.n >"$D/nw.log" 2>&1 && compile_parser "$D"; then
    : >"$D/x.in"
    if (cd "$D" && timeout 10 ./parser x.in) >"$D/out.txt" 2>"$D/err.txt" \
            && printf 'TO_STDOUT\n' | cmp -s - "$D/out.txt" \
            && [ ! -e "$D/x.out" ] && [ ! -e "$D/x.c" ]; then
        pass "empty OutputSuffix writes to stdout"
    else
        fail "empty OutputSuffix writes to stdout" "$(detail "$D/err.txt")"
    fi
else
    fail "compile stdout parser" "$(detail "$D/nw.log") $(detail "$D/cc.log")"
fi

# ------------------------------------------------------------
# コード生成: エスケープ・コメント保持・アクション内の />
# ------------------------------------------------------------
D="$TMP/escape"
mkdir -p "$D"
cat >"$D/g.n" <<'EOF'
Suffix in, out;
Syntax Main;
Main = 'a"b' 'a\b' "http://x" "a/*b*/c" </ fprintf(pr, "ESC\n"); /> ;
EOF
if gen_in "$D" g.n >"$D/nw.log" 2>&1 && compile_parser "$D"; then
    printf 'a"b a\\b http://x a/*b*/c\n' >"$D/input.in"
    if (cd "$D" && timeout 10 ./parser input.in) >"$D/run.log" 2>&1 \
            && printf 'ESC\n' | cmp -s - "$D/input.out"; then
        pass "literal escaping and comment preservation"
    else
        fail "literal escaping and comment preservation" "$(detail "$D/run.log")"
    fi
else
    fail "compile escape parser" "$(detail "$D/nw.log") $(detail "$D/cc.log")"
fi

D="$TMP/action"
mkdir -p "$D"
cat >"$D/g.n" <<'EOF'
Suffix in, out;
Syntax Main;
Main = </
  printf("x/>y\n");
  /* comment with /> */
  // line comment with />
  fprintf(pr, "ACT\n");
/> ;
EOF
if gen_in "$D" g.n >"$D/nw.log" 2>&1 && compile_parser "$D"; then
    : >"$D/input.in"
    if (cd "$D" && timeout 10 ./parser input.in) >"$D/out.txt" 2>"$D/err.txt" \
            && printf 'x/>y\n' | cmp -s - "$D/out.txt" \
            && printf 'ACT\n' | cmp -s - "$D/input.out"; then
        pass "action preserves strings and comments containing />"
    else
        fail "action preserves strings and comments containing />" "$(detail "$D/err.txt")"
    fi
else
    fail "compile action parser" "$(detail "$D/nw.log") $(detail "$D/cc.log")"
fi

# ------------------------------------------------------------
# エラー処理・入力検証
# ------------------------------------------------------------
D="$TMP/err-comment"
mkdir -p "$D"
printf 'Suffix n, c;\nSyntax Main;\nMain = </ /> ;\n/* never closed\n' >"$D/g.n"
if nwcc_in "$D" g.n >"$D/out.txt" 2>"$D/err.txt"; then
    fail "unterminated block comment is rejected" "unexpected success"
elif grep -q "unterminated comment" "$D/err.txt"; then
    pass "unterminated block comment is rejected"
else
    fail "unterminated block comment is rejected" "$(detail "$D/err.txt")"
fi

D="$TMP/trailing-line"
mkdir -p "$D"
printf 'Suffix n, c;\nSyntax Main;\nMain = </ /> ;\n// eof without newline' >"$D/g.n"
if nwcc_in "$D" g.n >"$D/out.txt" 2>"$D/err.txt"; then
    pass "line comment at EOF without newline"
else
    fail "line comment at EOF without newline" "$(detail "$D/err.txt")"
fi

D="$TMP/trailing-block"
mkdir -p "$D"
printf 'Suffix n, c;\nSyntax Main;\nMain = </ /> ;\n/* trailing */\n' >"$D/g.n"
if nwcc_in "$D" g.n >"$D/out.txt" 2>"$D/err.txt"; then
    pass "trailing block comment"
else
    fail "trailing block comment" "$(detail "$D/err.txt")"
fi

D="$TMP/err-action"
mkdir -p "$D"
printf 'Suffix n, c;\nSyntax Main;\nMain = </ int x;' >"$D/g.n"
if nwcc_in "$D" g.n >"$D/out.txt" 2>"$D/err.txt"; then
    fail "unterminated action is rejected" "unexpected success"
elif grep -q "end of file while looking for" "$D/err.txt"; then
    pass "unterminated action is rejected"
else
    fail "unterminated action is rejected" "$(detail "$D/err.txt")"
fi

D="$TMP/err-string"
mkdir -p "$D"
printf 'Suffix n, c;\nSyntax Main;\nMain = "abc' >"$D/g.n"
if nwcc_in "$D" g.n >"$D/out.txt" 2>"$D/err.txt"; then
    fail "unterminated string is rejected" "unexpected success"
elif grep -q "unterminated string" "$D/err.txt"; then
    pass "unterminated string is rejected"
else
    fail "unterminated string is rejected" "$(detail "$D/err.txt")"
fi

D="$TMP/err-empty"
mkdir -p "$D"
: >"$D/g.n"
if nwcc_in "$D" g.n >"$D/out.txt" 2>"$D/err.txt"; then
    fail "empty grammar is rejected" "unexpected success"
elif grep -q "no grammar rules" "$D/err.txt"; then
    pass "empty grammar is rejected"
else
    fail "empty grammar is rejected" "$(detail "$D/err.txt")"
fi

D="$TMP/err-dir"
mkdir -p "$D/x.n"
if nwcc_in "$D" x.n >"$D/out.txt" 2>"$D/err.txt"; then
    fail "directory input is rejected" "unexpected success"
elif grep -q "can't read input File" "$D/err.txt"; then
    pass "directory input is rejected"
else
    fail "directory input is rejected" "$(detail "$D/err.txt")"
fi

D="$TMP/err-noext"
mkdir -p "$D"
printf 'Suffix n, c;\nSyntax Main;\nMain = </ /> ;\n' >"$D/an"
if (cd "$D" && timeout 10 "$NWCC" an) >"$D/out.txt" 2>"$D/err.txt"; then
    fail "extensionless input is rejected" "unexpected success"
elif grep -q 'input file must be \*\.n' "$D/err.txt" && [ ! -e "$D/ac" ]; then
    pass "extensionless input is rejected"
else
    fail "extensionless input is rejected" "$(detail "$D/err.txt")"
fi

# ------------------------------------------------------------
# エラー書式文字列と長大メッセージ
# ------------------------------------------------------------
D="$TMP/format"
mkdir -p "$D"
cat >"$D/g.n" <<'EOF'
Suffix in, out;
Syntax Main;
Main = "%s%s%s%s" ;
EOF
if gen_in "$D" g.n >"$D/nw.log" 2>&1 && compile_parser "$D"; then
    printf 'zzz' >"$D/in.in"
    (cd "$D" && timeout 10 ./parser in.in) >"$D/out.txt" 2>"$D/err.txt"
    rc=$?
    if [ "$rc" -eq 1 ] && grep -q '%s%s%s%s' "$D/err.txt"; then
        pass "grammar literal containing % is not treated as a format string"
    else
        fail "grammar literal containing % is not treated as a format string" "rc=$rc $(detail "$D/err.txt")"
    fi
else
    fail "compile format-string parser" "$(detail "$D/nw.log") $(detail "$D/cc.log")"
fi

D="$TMP/longlit"
mkdir -p "$D"
awk 'BEGIN { printf "Suffix in, out;\nSyntax Main;\nMain = \047"; for (i = 0; i < 1500; i++) printf "a"; printf "\047;\n"; }' >"$D/g.n"
if gen_in "$D" g.n >"$D/nw.log" 2>&1 && compile_parser "$D"; then
    printf 'zzz' >"$D/in.in"
    (cd "$D" && timeout 10 ./parser in.in) >"$D/out.txt" 2>"$D/err.txt"
    rc=$?
    if [ "$rc" -eq 1 ] && grep -q 'is missing' "$D/err.txt"; then
        pass "long grammar literal error does not overflow"
    else
        fail "long grammar literal error does not overflow" "rc=$rc $(detail "$D/err.txt")"
    fi
else
    fail "compile long-literal parser" "$(detail "$D/nw.log") $(detail "$D/cc.log")"
fi

# ------------------------------------------------------------
# 実行時字句: FNUM / COMP 単語境界 / SKIP の EOF
# ------------------------------------------------------------
D="$TMP/fnum"
mkdir -p "$D"
cat >"$D/g.n" <<'EOF'
Suffix in, out;
Syntax Main;
Main = FNUM </ fprintf(pr, "[%s]\n", TOKEN); /> ;
EOF
if gen_in "$D" g.n >"$D/nw.log" 2>&1 && compile_parser "$D"; then
    printf '1e5' >"$D/a.in"
    printf '.5' >"$D/b.in"
    printf '1e+' >"$D/c.in"
    printf '.' >"$D/d.in"
    ok_fnum=1
    (cd "$D" && timeout 10 ./parser a.in) >/dev/null 2>"$D/e1"
    [ $? -eq 0 ] && printf '[1e5]\n' | cmp -s - "$D/a.out" || ok_fnum=0
    (cd "$D" && timeout 10 ./parser b.in) >/dev/null 2>"$D/e2"
    [ $? -eq 0 ] && printf '[.5]\n' | cmp -s - "$D/b.out" || ok_fnum=0
    (cd "$D" && timeout 10 ./parser c.in) >/dev/null 2>"$D/e3"
    [ $? -ne 0 ] || ok_fnum=0
    (cd "$D" && timeout 10 ./parser d.in) >/dev/null 2>"$D/e4"
    [ $? -ne 0 ] || ok_fnum=0
    if [ "$ok_fnum" -eq 1 ]; then
        pass "FNUM accepts exponents and rejects malformed numbers"
    else
        fail "FNUM accepts exponents and rejects malformed numbers" "$(detail "$D/e3") $(detail "$D/e4")"
    fi
else
    fail "compile FNUM parser" "$(detail "$D/nw.log") $(detail "$D/cc.log")"
fi

D="$TMP/comp"
mkdir -p "$D"
cat >"$D/g.n" <<'EOF'
Suffix in, out;
Syntax Main;
Main = "if" </ fprintf(pr, "HIT\n"); /> ;
EOF
if gen_in "$D" g.n >"$D/nw.log" 2>&1 && compile_parser "$D"; then
    printf 'if1' >"$D/bad.in"
    printf 'if x' >"$D/good.in"
    (cd "$D" && timeout 10 ./parser bad.in) >/dev/null 2>"$D/err"
    rc_bad=$?
    (cd "$D" && timeout 10 ./parser good.in) >/dev/null 2>/dev/null
    rc_good=$?
    if [ "$rc_bad" -ne 0 ] && [ "$rc_good" -eq 0 ] \
            && printf 'HIT\n' | cmp -s - "$D/good.out"; then
        pass "COMP word boundary rejects if1 and accepts if x"
    else
        fail "COMP word boundary rejects if1 and accepts if x" "bad=$rc_bad good=$rc_good"
    fi
else
    fail "compile COMP parser" "$(detail "$D/nw.log") $(detail "$D/cc.log")"
fi

D="$TMP/skip"
mkdir -p "$D"
cat >"$D/g.n" <<'EOF'
Suffix in, out;
Syntax Main;
Main = SKIP("END") </ fprintf(pr, "SKIPOK\n"); /> ;
EOF
if gen_in "$D" g.n >"$D/nw.log" 2>&1 && compile_parser "$D"; then
    printf 'hello' >"$D/miss.in"
    printf 'xxENDyy' >"$D/hit.in"
    (cd "$D" && timeout 10 ./parser miss.in) >/dev/null 2>"$D/err"
    rc_miss=$?
    (cd "$D" && timeout 10 ./parser hit.in) >/dev/null 2>/dev/null
    rc_hit=$?
    if [ "$rc_miss" -eq 1 ] && grep -q "end of file while looking for" "$D/err" \
            && [ "$rc_hit" -eq 0 ] && printf 'SKIPOK\n' | cmp -s - "$D/hit.out"; then
        pass "SKIP reports missing delimiter at EOF"
    else
        fail "SKIP reports missing delimiter at EOF" "miss=$rc_miss hit=$rc_hit $(detail "$D/err")"
    fi
else
    fail "compile SKIP parser" "$(detail "$D/nw.log") $(detail "$D/cc.log")"
fi

# ------------------------------------------------------------
# 出力ファイル名・Suffix チェック
# ------------------------------------------------------------
D="$TMP/naming"
mkdir -p "$D"
cat >"$D/g.n" <<'EOF'
Suffix in, out;
Syntax Main;
Main = </ /> ;
EOF
if gen_in "$D" g.n >"$D/nw.log" 2>&1 && compile_parser "$D"; then
    mkdir -p "$D/d.v1"
    printf 'x' >"$D/d.v1/a.in"
    printf 'x' >"$D/d.v1/a.inx"
    printf 'x' >"$D/noext"
    (cd "$D" && timeout 10 ./parser d.v1/a.in) >/dev/null 2>"$D/err1"
    rc1=$?
    (cd "$D" && timeout 10 ./parser d.v1/a.inx) >/dev/null 2>"$D/err2"
    rc2=$?
    (cd "$D" && timeout 10 ./parser noext) >/dev/null 2>"$D/err3"
    rc3=$?
    if [ "$rc1" -eq 0 ] && [ -f "$D/d.v1/a.out" ] \
            && [ "$rc2" -ne 0 ] && grep -q 'input file must be \*\.in' "$D/err2" \
            && [ "$rc3" -ne 0 ] && grep -q 'input file must be \*\.in' "$D/err3"; then
        pass "output name uses basename extension and rejects bad extensions"
    else
        fail "output name uses basename extension and rejects bad extensions" "rc1=$rc1 rc2=$rc2 rc3=$rc3"
    fi
else
    fail "compile naming parser" "$(detail "$D/nw.log") $(detail "$D/cc.log")"
fi

D="$TMP/samesuffix"
mkdir -p "$D"
cat >"$D/g.n" <<'EOF'
Suffix in, in;
Syntax Main;
Main = </ /> ;
EOF
if gen_in "$D" g.n >"$D/nw.log" 2>&1 && compile_parser "$D"; then
    printf 'keep this input\n' >"$D/victim.in"
    (cd "$D" && timeout 10 ./parser victim.in) >"$D/out.txt" 2>"$D/err.txt"
    rc=$?
    if [ "$rc" -ne 0 ] && grep -q 'input/output suffix error' "$D/err.txt" \
            && printf 'keep this input\n' | cmp -s - "$D/victim.in"; then
        pass "same input/output suffix exits without truncating input"
    else
        fail "same input/output suffix exits without truncating input" "rc=$rc $(detail "$D/err.txt")"
    fi
else
    fail "compile same-suffix parser" "$(detail "$D/nw.log") $(detail "$D/cc.log")"
fi

D="$TMP/longpath"
mkdir -p "$D"
LONG_SUFFIX=$(awk 'BEGIN { for (i = 0; i < 500; i++) printf "a" }')
printf 'Suffix in, %s;\nSyntax Main;\nMain = </ /> ;\n' "$LONG_SUFFIX" >"$D/g.n"
if gen_in "$D" g.n >"$D/nw.log" 2>&1 && compile_parser "$D"; then
    COMP200=$(awk 'BEGIN { for (i = 0; i < 200; i++) printf "d" }')
    LP="$D/nested"
    while [ ${#LP} -lt 3800 ]; do
        LP="$LP/$COMP200"
        mkdir -p "$LP"
    done
    printf 'x' >"$LP/x.in"
    (cd "$D" && timeout 10 ./parser "$LP/x.in") >"$D/out.txt" 2>"$D/err.txt"
    rc=$?
    if [ "$rc" -eq 1 ] && grep -q 'output file name too long' "$D/err.txt"; then
        pass "long output filename is rejected safely"
    else
        fail "long output filename is rejected safely" "rc=$rc $(detail "$D/err.txt")"
    fi
else
    fail "compile long-output parser" "$(detail "$D/nw.log") $(detail "$D/cc.log")"
fi

# ------------------------------------------------------------
# 深い入れ子
# ------------------------------------------------------------
D="$TMP/nestcomment"
mkdir -p "$D"
awk 'BEGIN { printf "Suffix n, c;\nSyntax Main;\nMain = </ /> ;\n/*"; for (i = 0; i < 49999; i++) printf "/*"; for (i = 0; i < 50000; i++) printf "*/"; printf "\n"; }' >"$D/g.n"
if nwcc_in "$D" g.n >"$D/out.txt" 2>"$D/err.txt"; then
    pass "deeply nested comments do not overflow the stack"
else
    fail "deeply nested comments do not overflow the stack" "$(detail "$D/err.txt")"
fi

D="$TMP/deepnest"
mkdir -p "$D"
awk 'BEGIN { printf "Suffix n, c;\nSyntax Main;\nMain = "; for (i = 0; i < 10000; i++) printf "("; printf "\"/\""; for (i = 0; i < 10000; i++) printf ")"; printf " ;\n"; }' >"$D/g.n"
if nwcc_in "$D" g.n >"$D/out.txt" 2>"$D/err.txt"; then
    fail "deeply nested grammar is rejected safely" "unexpected success"
elif grep -q 'too deep nesting' "$D/err.txt"; then
    pass "deeply nested grammar is rejected safely"
else
    fail "deeply nested grammar is rejected safely" "$(detail "$D/err.txt")"
fi

# ------------------------------------------------------------
# バックトラッキング・先読み・述語・カット・アクションコミット
# ------------------------------------------------------------
D="$TMP/backtrack"
mkdir -p "$D"
cat >"$D/g.n" <<'EOF'
Suffix in, out;
Syntax Main;
Main = [ "a" "b" ] ( "a" "c" | "a" "d" ) </ fprintf(pr, "OK\n"); /> Eof ;
EOF
if gen_in "$D" g.n >"$D/nw.log" 2>&1 && compile_parser "$D"; then
    printf 'a c' >"$D/x.in"
    if (cd "$D" && timeout 10 ./parser x.in) >"$D/run.log" 2>&1 \
            && printf 'OK\n' | cmp -s - "$D/x.out"; then
        pass "alternation and optional backtrack after partial consumption"
    else
        fail "alternation and optional backtrack after partial consumption" "$(detail "$D/run.log")"
    fi
else
    fail "compile backtrack parser" "$(detail "$D/nw.log") $(detail "$D/cc.log")"
fi

D="$TMP/lookahead"
mkdir -p "$D"
cat >"$D/g.n" <<'EOF'
Suffix in, out;
Syntax Main;
Main = &( "a" "b" ) !("x") "a" ?{ 1 } "b" </ fprintf(pr, "LA\n"); /> Eof ;
EOF
if gen_in "$D" g.n >"$D/nw.log" 2>&1 && compile_parser "$D"; then
    printf 'a b' >"$D/x.in"
    printf 'x' >"$D/bad.in"
    if (cd "$D" && timeout 10 ./parser x.in) >"$D/run.log" 2>&1 \
            && printf 'LA\n' | cmp -s - "$D/x.out" \
            && ! (cd "$D" && timeout 10 ./parser bad.in) >/dev/null 2>&1; then
        pass "positive/negative lookahead and semantic predicate"
    else
        fail "positive/negative lookahead and semantic predicate" "$(detail "$D/run.log")"
    fi
else
    fail "compile lookahead parser" "$(detail "$D/nw.log") $(detail "$D/cc.log")"
fi

D="$TMP/cut"
mkdir -p "$D"
cat >"$D/g.n" <<'EOF'
Suffix in, out;
Syntax Main;
Main = ( "a" ~ "b" | "a" "c" ) </ fprintf(pr, "CUT\n"); /> Eof ;
EOF
if gen_in "$D" g.n >"$D/nw.log" 2>&1 && compile_parser "$D"; then
    printf 'a c' >"$D/x.in"
    if ! (cd "$D" && timeout 10 ./parser x.in) >"$D/run.log" 2>"$D/err.log"; then
        pass "cut prevents trying later alternatives"
    else
        fail "cut prevents trying later alternatives" "unexpected success"
    fi
else
    fail "compile cut parser" "$(detail "$D/nw.log") $(detail "$D/cc.log")"
fi

D="$TMP/commit"
mkdir -p "$D"
cat >"$D/g.n" <<'EOF'
Suffix in, out;
Syntax Main;
Main = ( "a" </ fprintf(pr, "BAD"); /> "b" | "a" "c" ) </ fprintf(pr, "OK\n"); /> Eof ;
EOF
if gen_in "$D" g.n >"$D/nw.log" 2>&1 && compile_parser "$D"; then
    printf 'a c' >"$D/x.in"
    if ! (cd "$D" && timeout 10 ./parser x.in) >"$D/run.log" 2>"$D/err.log"; then
        pass "semantic action commits the current alternative"
    else
        fail "semantic action commits the current alternative" "unexpected success"
    fi
else
    fail "compile commit parser" "$(detail "$D/nw.log") $(detail "$D/cc.log")"
fi

# ------------------------------------------------------------
# 自動プロトタイプ・ドライバ・トレース・診断・Comment/CSTRINGS
# ------------------------------------------------------------
D="$TMP/proto"
mkdir -p "$D"
cat >"$D/g.n" <<'EOF'
</
static void CallLater(void) { Later(); }
/>
Suffix in, out;
Syntax Main;
Main = "a" </ CallLater(); /> Eof ;
Later = "b" </ fprintf(pr, "LATER\n"); /> ;
EOF
if gen_in "$D" g.n >"$D/nw.log" 2>&1 && compile_parser "$D"; then
    printf 'a b' >"$D/x.in"
    if (cd "$D" && timeout 10 ./parser x.in) >"$D/run.log" 2>&1 \
            && printf 'LATER\n' | cmp -s - "$D/x.out"; then
        pass "leading action can call a rule defined later (auto prototypes)"
    else
        fail "leading action can call a rule defined later (auto prototypes)" "$(detail "$D/run.log")"
    fi
else
    fail "compile auto-prototype parser" "$(detail "$D/nw.log") $(detail "$D/cc.log")"
fi

D="$TMP/driver"
mkdir -p "$D"
cat >"$D/g.n" <<'EOF'
Suffix in, out;
Syntax Main;
Main = "a" </ fprintf(pr, "DRV\n"); /> Eof ;
EOF
if gen_in "$D" g.n >"$D/nw.log" 2>&1 && compile_parser "$D"; then
    printf 'a' >"$D/x.in"
    (cd "$D" && timeout 10 ./parser -o custom.txt x.in) >/dev/null 2>"$D/e1"
    rc1=$?
    out2=$(printf 'a' | (cd "$D" && timeout 10 ./parser -) 2>"$D/e2")
    (cd "$D" && timeout 10 ./parser --trace x.in) >/dev/null 2>"$D/e3"
    if [ "$rc1" -eq 0 ] && printf 'DRV\n' | cmp -s - "$D/custom.txt" \
            && [ "$out2" = "DRV" ] \
            && grep -q '^> Main$' "$D/e3" && grep -q '^< Main$' "$D/e3"; then
        pass "driver supports -o, - (stdin) and --trace"
    else
        fail "driver supports -o, - (stdin) and --trace" "rc=$rc1 out2=$out2 $(detail "$D/e3")"
    fi
else
    fail "compile driver parser" "$(detail "$D/nw.log") $(detail "$D/cc.log")"
fi

D="$TMP/diag"
mkdir -p "$D"
printf 'Suffix n, c;\nSyntax Main;\nMain = Main "x" ;\n' >"$D/lr.n"
if nwcc_in "$D" lr.n >"$D/o" 2>"$D/e"; then
    fail "left recursion is rejected" "unexpected success"
elif grep -q 'left recursion' "$D/e" && grep -q '\^' "$D/e"; then
    pass "left recursion is rejected with source location"
else
    fail "left recursion is rejected with source location" "$(detail "$D/e")"
fi
printf 'Suffix n, c;\nSyntax Main;\nA = "a" ;\nA = "b" ;\nMain = A ;\n' >"$D/dup.n"
if nwcc_in "$D" dup.n >"$D/o" 2>"$D/e"; then
    fail "duplicate rule is rejected" "unexpected success"
elif grep -q 'duplicate rule' "$D/e"; then
    pass "duplicate rule is rejected"
else
    fail "duplicate rule is rejected" "$(detail "$D/e")"
fi

D="$TMP/diagrun"
mkdir -p "$D"
cat >"$D/g.n" <<'EOF'
Suffix in, out;
Syntax Main;
Main = "a" ;
EOF
if gen_in "$D" g.n >"$D/nw.log" 2>&1 && compile_parser "$D"; then
    printf 'zzz' >"$D/bad.in"
    (cd "$D" && timeout 10 ./parser bad.in) >"$D/o" 2>"$D/e"
    rc=$?
    if [ "$rc" -eq 1 ] && grep -q '# 1:1 : error' "$D/e" \
            && grep -q '\^' "$D/e" && [ ! -e "$D/bad.out" ]; then
        pass "runtime error has line:column, caret, and removes partial output"
    else
        fail "runtime error has line:column, caret, and removes partial output" "rc=$rc $(detail "$D/e")"
    fi
else
    fail "compile diagnostic parser" "$(detail "$D/nw.log") $(detail "$D/cc.log")"
fi

D="$TMP/comment"
mkdir -p "$D"
cat >"$D/g.n" <<'EOF'
Comment "#";
Suffix in, out;
Syntax Main;
Main = CSTRINGS </ fprintf(pr, "[%s]\n", TOKEN); /> Eof ;
EOF
if gen_in "$D" g.n >"$D/nw.log" 2>&1 && compile_parser "$D"; then
    printf '# comment line\n"a\\x41"\n' >"$D/x.in"
    if (cd "$D" && timeout 10 ./parser x.in) >"$D/run.log" 2>&1 \
            && printf '[aA]\n' | cmp -s - "$D/x.out"; then
        pass "Comment directive and CSTRINGS"
    else
        fail "Comment directive and CSTRINGS" "$(detail "$D/run.log")"
    fi
else
    fail "compile comment parser" "$(detail "$D/nw.log") $(detail "$D/cc.log")"
fi

# ------------------------------------------------------------
# 型付き規則・ラベル捕捉・Context・Static・Target C
# ------------------------------------------------------------
D="$TMP/typed"
mkdir -p "$D"
cat >"$D/g.n" <<'EOF'
</
typedef struct Node { long x; } Node;
static Node* MakeNode(long x) { Node* n = (Node*)malloc(sizeof(Node)); n->x = x; return n; }
/>
Target C;
Suffix in, out;
Syntax Main;
Num : long = NUM </ _nwcc_result = atol(TOKEN); /> ;
Pair : Node* = "(" x:Num ")" </ { _nwcc_result = MakeNode(x); } /> ;
Main = p:Pair </ fprintf(pr, "%ld\n", ((Node*)p)->x); /> Eof ;
EOF
if gen_in "$D" g.n >"$D/nw.log" 2>&1 \
        && "${CC:-gcc}" -std=c99 -I "$ROOT" -o "$D/parser" "$D/g.c" "$ROOT/nwcclex.c" >"$D/cc.log" 2>&1; then
    printf '(42)' >"$D/x.in"
    if (cd "$D" && timeout 10 ./parser x.in) >"$D/run.log" 2>&1 \
            && printf '42\n' | cmp -s - "$D/x.out"; then
        pass "typed rules, label capture and Target C (gcc C build)"
    else
        fail "typed rules, label capture and Target C (gcc C build)" "$(detail "$D/run.log")"
    fi
else
    fail "compile typed C parser" "$(detail "$D/nw.log") $(detail "$D/cc.log")"
fi

D="$TMP/ctx"
mkdir -p "$D"
cat >"$D/g.n" <<'EOF'
Context;
Static;
Target C;
Suffix in, out;
Syntax Main;
Helper = "b" </ _ctx->user = (void*)((long)_ctx->user + 1); /> ;
Main = </ _ctx->user = (void*)41; /> "a" Helper </ fprintf(pr, "%ld\n", (long)_ctx->user); /> Eof ;
EOF
if gen_in "$D" g.n >"$D/nw.log" 2>&1 \
        && grep -q 'static int Main' "$D/g.c" \
        && "${CC:-gcc}" -std=c99 -I "$ROOT" -o "$D/parser" "$D/g.c" "$ROOT/nwcclex.c" >"$D/cc.log" 2>&1; then
    printf 'a b' >"$D/x.in"
    if (cd "$D" && timeout 10 ./parser x.in) >"$D/run.log" 2>&1 \
            && printf '42\n' | cmp -s - "$D/x.out"; then
        pass "Context and Static directives"
    else
        fail "Context and Static directives" "$(detail "$D/run.log")"
    fi
else
    fail "compile Context/Static parser" "$(detail "$D/nw.log") $(detail "$D/cc.log")"
fi

D="$TMP/typedorder"
mkdir -p "$D"
cat >"$D/g.n" <<'EOF'
Target C;
Suffix in, out;
Syntax Main;
Main = Later Eof ;
Later : long = NUM </ _nwcc_result = atol(TOKEN); /> ;
EOF
if nwcc_in "$D" g.n >"$D/o" 2>"$D/e"; then
    fail "typed rule defined after use is rejected" "unexpected success"
elif grep -q 'typed rule must be defined before use' "$D/e"; then
    pass "typed rule defined after use is rejected"
else
    fail "typed rule defined after use is rejected" "$(detail "$D/e")"
fi

# ------------------------------------------------------------
# 字句ディレクティブ・Include・構文ファイル名の自由化・scaffold
# ------------------------------------------------------------
D="$TMP/lexdir"
mkdir -p "$D"
cat >"$D/g.n" <<'EOF'
Target C;
Keywords "if", "then";
BlockComment "(*" "*)";
Space " \t\r\n";
Suffix in, out;
Syntax Main;
Main = ( ID </ fprintf(pr, "ID:%s\n", TOKEN); /> | "if" </ fprintf(pr, "KW:if\n"); /> ) Eof ;
EOF
if gen_in "$D" g.n >"$D/nw.log" 2>&1 \
        && "${CC:-gcc}" -std=c99 -I "$ROOT" -o "$D/parser" "$D/g.c" "$ROOT/nwcclex.c" >"$D/cc.log" 2>&1; then
    printf '(* c *) if' >"$D/a.in"
    printf '(* c *) foo' >"$D/b.in"
    (cd "$D" && timeout 10 ./parser a.in) >/dev/null 2>"$D/e1"
    rc1=$?
    out1=$(cat "$D/a.out" 2>/dev/null)
    (cd "$D" && timeout 10 ./parser b.in) >/dev/null 2>"$D/e2"
    rc2=$?
    out2=$(cat "$D/b.out" 2>/dev/null)
    if [ "$rc1" -eq 0 ] && [ "$out1" = "KW:if" ] && [ "$rc2" -eq 0 ] && [ "$out2" = "ID:foo" ]; then
        pass "Keywords, BlockComment and Space directives"
    else
        fail "Keywords, BlockComment and Space directives" "rc=$rc1/$rc2 out=$out1/$out2 $(detail "$D/e1")"
    fi
else
    fail "compile lexer-directive parser" "$(detail "$D/nw.log") $(detail "$D/cc.log")"
fi

D="$TMP/hexbin"
mkdir -p "$D"
cat >"$D/g.n" <<'EOF'
Target C;
Suffix in, out;
Syntax Main;
Main = ( HEXNUM </ fprintf(pr, "H:%s\n", TOKEN); /> | BINNUM </ fprintf(pr, "B:%s\n", TOKEN); /> ) Eof ;
EOF
if gen_in "$D" g.n >"$D/nw.log" 2>&1 \
        && "${CC:-gcc}" -std=c99 -I "$ROOT" -o "$D/parser" "$D/g.c" "$ROOT/nwcclex.c" >"$D/cc.log" 2>&1; then
    printf '0x1F_a' >"$D/h.in"
    printf '0b1010_01' >"$D/b.in"
    (cd "$D" && timeout 10 ./parser h.in) >/dev/null 2>&1
    h=$(cat "$D/h.out" 2>/dev/null)
    (cd "$D" && timeout 10 ./parser b.in) >/dev/null 2>&1
    b=$(cat "$D/b.out" 2>/dev/null)
    if [ "$h" = "H:0x1F_a" ] && [ "$b" = "B:0b1010_01" ]; then
        pass "HEXNUM and BINNUM are available as builtins"
    else
        fail "HEXNUM and BINNUM are available as builtins" "h=$h b=$b"
    fi
else
    fail "compile hexbin parser" "$(detail "$D/nw.log") $(detail "$D/cc.log")"
fi

D="$TMP/include"
mkdir -p "$D"
cat >"$D/parts.n" <<'EOF'
Part = "a" </ fprintf(pr, "INC\n"); /> ;
EOF
cat >"$D/main.n" <<'EOF'
Target C;
Suffix in, out;
Syntax Main;
Include "parts.n";
Main = Part Eof ;
EOF
if nwcc_in "$D" main.n >"$D/nw.log" 2>&1 \
        && "${CC:-gcc}" -std=c99 -I "$ROOT" -o "$D/parser" "$D/main.c" "$ROOT/nwcclex.c" >"$D/cc.log" 2>&1; then
    printf 'a' >"$D/x.in"
    if (cd "$D" && timeout 10 ./parser x.in) >/dev/null 2>&1 \
            && printf 'INC\n' | cmp -s - "$D/x.out"; then
        pass "Include directive expands grammar fragments"
    else
        fail "Include directive expands grammar fragments" "no output"
    fi
else
    fail "compile include parser" "$(detail "$D/nw.log") $(detail "$D/cc.log")"
fi

D="$TMP/freename"
mkdir -p "$D"
cat >"$D/g.grammar" <<'EOF'
Target C;
Suffix in, out;
Syntax Main;
Main = "a" </ fprintf(pr, "FREE\n"); /> Eof ;
EOF
if (cd "$D" && timeout 10 "$NWCC" -o custom.c g.grammar) >"$D/nw.log" 2>&1 \
        && "${CC:-gcc}" -std=c99 -I "$ROOT" -o "$D/parser" "$D/custom.c" "$ROOT/nwcclex.c" >"$D/cc.log" 2>&1; then
    printf 'a' >"$D/x.in"
    if (cd "$D" && timeout 10 ./parser x.in) >/dev/null 2>&1 \
            && printf 'FREE\n' | cmp -s - "$D/x.out"; then
        pass "-o allows arbitrary grammar filenames"
    else
        fail "-o allows arbitrary grammar filenames" "run failed"
    fi
else
    fail "compile free-name parser" "$(detail "$D/nw.log") $(detail "$D/cc.log")"
fi

D="$TMP/scaffold"
mkdir -p "$D"
if (cd "$D" && timeout 20 "$NWCC" new mini) >"$D/new.log" 2>&1 \
        && [ -f "$D/mini/mini.n" ] && [ -f "$D/mini/Makefile" ]; then
    if (cd "$D/mini" && timeout 120 make >"$D/make.log" 2>&1 && timeout 60 make test) >"$D/test.log" 2>&1; then
        pass "nwcc new scaffolds a buildable language"
    else
        fail "nwcc new scaffolds a buildable language" "$(detail "$D/make.log") $(detail "$D/test.log")"
    fi
else
    fail "nwcc new scaffolds a buildable language" "$(detail "$D/new.log")"
fi

D="$TMP/rt"
mkdir -p "$D"
cat >"$D/rt_test.c" <<'EOF'
#include <stdio.h>
#include "nwcc_rt.h"
typedef struct { int i; } Ud;
static NwccExprToken toks[] = {
    {1, NULL, 1}, {2, "+", 0}, {1, NULL, 2}, {2, "*", 0}, {1, NULL, 3}, {0, NULL, 0}
};
static int nexttok(void* ud, NwccExprToken* out) {
    Ud* u = (Ud*)ud;
    if (toks[u->i].kind == 0) return 0;
    *out = toks[u->i++];
    return out->kind;
}
static double bin(void* ud, const char* op, double a, double b) { (void)ud; return op[0]=='+' ? a+b : a*b; }
static double un(void* ud, const char* op, double a) { (void)ud; return op[0]=='-' ? -a : a; }
int main(void) {
    NwccArena a; NwccArenaInit(&a);
    NwccNode* list = NwccNodeListNew(&a);
    NwccNodeAdd(&a, list, NwccNodeInt(&a, 42));
    NwccNodeAdd(&a, list, NwccNodeStr(&a, "hi"));
    if (list->children.count != 2 || list->children.items[0]->ival != 42) return 1;
    if (!NwccReplNeedMore("(1 + 2", "(", ")")) return 2;
    if (NwccReplNeedMore("(1 + 2)", "(", ")")) return 3;
    NwccOpInfo ops[] = { {"+", 1, 0, 0}, {"*", 2, 0, 0}, {"-", 3, 0, 1} };
    Ud u; u.i = 0;
    NwccExprConfig cfg; cfg.ops = ops; cfg.nops = 3; cfg.next = nexttok; cfg.ud = &u;
    cfg.apply_bin = bin; cfg.apply_unary = un;
    int err = 0; double v = NwccExprEval(&cfg, &err);
    printf("v=%g err=%d count=%d\n", v, err, list->children.count);
    NwccArenaFree(&a);
    return (v == 7.0 && err == 0) ? 0 : 4;
}
EOF
if "${CC:-gcc}" -std=c99 -I "$ROOT" -o "$D/rt_test" "$D/rt_test.c" >"$D/cc.log" 2>&1; then
    if (cd "$D" && timeout 10 ./rt_test) >"$D/run.log" 2>&1 \
            && grep -q 'v=7 err=0 count=2' "$D/run.log"; then
        pass "nwcc_rt.h arena, AST, REPL and precedence helpers"
    else
        fail "nwcc_rt.h arena, AST, REPL and precedence helpers" "$(detail "$D/run.log")"
    fi
else
    fail "compile nwcc_rt.h test" "$(detail "$D/cc.log")"
fi

D="$TMP/commonrt"
mkdir -p "$D"
cat >"$D/t.c" <<'EOF'
#include <stdio.h>
#include <string.h>
#include "nwcc.h"
#include "nwcclex.h"
static char captured[256];
static void h_run(char* b, size_t n, void* ud) {
    (void)ud;
    if (n >= sizeof(captured)) n = sizeof(captured) - 1;
    memcpy(captured, b, n);
    captured[n] = '\0';
}
int main(void) {
    FILE* f = tmpfile();
    const char* ops1[] = { "<", "<=", "==", "=", NULL };
    const char* ops2[] = { "=", "==", "<=", NULL };
    NwccSourceHooks h;
    double r;

    fputs("  iF (x)\n <= 7", f);
    rewind(f);
    RdFp = f;
    if (NwccKeywordPeek("if") != 0) return 1;
    if (NwccKeyword("IF") != 0) return 2;
    if (strcmp(TOKEN, "IF") != 0) return 3;
    if (NwccKeyword("ifx") == 0) return 4;
    if (COMP("(") != 0) return 5;
    if (NwccKeyword("x") != 0) return 6;
    if (COMP(")") != 0) return 7;
    if (NwccOpMatch(ops1) != 0) return 8;
    if (strcmp(TOKEN, "<=") != 0) return 9;
    if (NwccOpPeek(ops2) == 0) return 10;
    if (COMP("7") != 0) return 11;
    fclose(f);

    f = tmpfile();
    fputs("  == 9", f);
    rewind(f);
    RdFp = f;
    if (NwccOpMatch(ops2) != 0) return 12;
    if (strcmp(TOKEN, "==") != 0) return 13;
    fclose(f);

    f = tmpfile();
    fputs("abc", f);
    rewind(f);
    RdFp = f;
    memset(&h, 0, sizeof(h));
    h.run = h_run;
    NwccRunSource(&h);
    if (strcmp(captured, "abc") != 0) return 14;

    NwccExprVarSet("y", 4.0);
    if (!NwccExprVarGet("y", &r) || r != 4.0) return 15;
    NwccExprVarsClear();
    if (NwccExprVarGet("y", &r)) return 16;
    r = NwccRandom();
    if (!(r >= 0.0 && r < 1.0)) return 17;
    NwccSleep(0.0);
    printf("COMMON OK\n");
    return 0;
}
EOF
if "${CC:-gcc}" -std=c99 -I "$ROOT" -o "$D/t" "$D/t.c" "$ROOT/nwcclex.c" >"$D/cc.log" 2>&1; then
    if (cd "$D" && timeout 10 ./t) >"$D/run.log" 2>&1 \
            && grep -q 'COMMON OK' "$D/run.log"; then
        pass "nwcclex common keyword/op/RunSource/variable helpers"
    else
        fail "nwcclex common helpers" "$(detail "$D/run.log")"
    fi
else
    fail "compile nwcclex common helper test" "$(detail "$D/cc.log")"
fi

D="$TMP/nwccexpr"
mkdir -p "$D"
cat >"$D/g.n" <<'EOF'
Target C;
Suffix in;
Syntax Main;
Main = </ NwccExprVarSet("x", 10.0); />
       NwccExpr
       </ int err = 0; double v = NwccExprEvalRoot(&err);
          if (err) ErrorStop("expression evaluation failed");
          fprintf(pr, "%g\n", v); />
       Eof ;
EOF
if gen_in "$D" g.n >"$D/nw.log" 2>&1 && compile_parser "$D"; then
    ok_all=1
    for spec in "1 + 2 * 3|7" "(1+2)*3|9" "x * 2 - 4|16" "-2 * -3|6" \
                "1 < 2 && 3 >= 3|1" "7 mod 3|1" "10 / 4|2.5" \
                "true + false|1" "1 or 0|1" "2 <> 3|1"; do
        e=${spec%|*}
        want=${spec#*|}
        printf '%s' "$e" >"$D/x.in"
        got=$(cd "$D" && timeout 10 ./parser x.in 2>&1)
        if [ "$got" != "$want" ]; then
            ok_all=0
            break
        fi
    done
    if [ "$ok_all" -eq 1 ]; then
        pass "reusable NwccExpr grammar builds and evaluates expressions"
    else
        fail "reusable NwccExpr grammar builds and evaluates expressions" "$e => $got (want $want)"
    fi
else
    fail "compile NwccExpr grammar parser" "$(detail "$D/nw.log") $(detail "$D/cc.log")"
fi

D="$TMP/runsource"
mkdir -p "$D"
cat >"$D/g.n" <<'EOF'
</
static int rs_more(const char* b, size_t n, void* ud) {
    size_t i; int depth = 0; (void)ud;
    for (i = 0; i < n; i++) {
        if (b[i] == '{') depth++;
        else if (b[i] == '}' && depth > 0) depth--;
    }
    return depth > 0;
}
static void rs_run(char* b, size_t n, void* ud) {
    (void)ud;
    printf("<%.*s>", (int)n, b);
}
static void RsMain(void) {
    NwccSourceHooks h;
    memset(&h, 0, sizeof(h));
    h.need_more = rs_more;
    h.run = rs_run;
    NwccRunSource(&h);
}
/>
Target C;
Suffix in;
Syntax Main;
Main = </ RsMain(); /> ;
EOF
if gen_in "$D" g.n >"$D/nw.log" 2>&1 && compile_parser "$D"; then
    printf 'a\n{\nb}\nc\n' >"$D/in.txt"
    printf '<a\n><{\nb}\n><c\n>\n' >"$D/want.txt"
    if (cd "$D" && timeout 10 ./parser < in.txt) >"$D/out.txt" 2>&1 \
            && cmp -s "$D/want.txt" "$D/out.txt"; then
        pass "NwccRunSource handles REPL continuation lines"
    else
        fail "NwccRunSource handles REPL continuation lines" "$(detail "$D/out.txt")"
    fi
else
    fail "compile NwccRunSource parser" "$(detail "$D/nw.log") $(detail "$D/cc.log")"
fi


# ------------------------------------------------------------
# nwcc2 additions: linter, diagnostics, positions, trace/coverage,
# Operators / NoActionCommit, templates, fmt, runtime-dir
# ------------------------------------------------------------
D="$TMP/lint"
mkdir -p "$D"
cat >"$D/bad.n" <<'EOF'
Suffix in, out;
Syntax Main;
Main = P ;
P = Q "x" ;
Q = P "y" | "z" ;
unused = </ /> ;
Loop = { </ /> } ;
EOF
if nwcc_in "$D" --check bad.n >"$D/out.txt" 2>"$D/err.txt"; then
    fail "grammar linter rejects indirect left recursion" "unexpected success"
elif grep -q "indirect left recursion at line 4: P -> Q -> P" "$D/err.txt" \
        && grep -q "rule 'unused' is never referenced" "$D/err.txt" \
        && grep -q "loop body can match the empty string" "$D/err.txt"; then
    pass "grammar linter reports left recursion, unused rules and empty loops"
else
    fail "grammar linter reports left recursion, unused rules and empty loops" "$(detail "$D/err.txt")"
fi

D="$TMP/diag"
mkdir -p "$D"
cat >"$D/g.n" <<'EOF'
Suffix in, out;
Syntax Main;
Main = "a" "b" | "c" "d" | "e" ;
EOF
if gen_in "$D" g.n >"$D/nw.log" 2>&1 && compile_parser "$D"; then
    printf 'q\n' >"$D/q.in"
    (cd "$D" && timeout 10 ./parser q.in) >/dev/null 2>"$D/e1.txt"
    printf 'a x\n' >"$D/ax.in"
    (cd "$D" && timeout 10 ./parser ax.in) >/dev/null 2>"$D/e2.txt"
    if grep -q '# 1:1 : error... .*expected one of: .*"a".*"c".*"e"' "$D/e1.txt" \
            && grep -q '\[rule: Main\]' "$D/e1.txt" \
            && grep -q '# 1:3 : error... "b" is missing' "$D/e2.txt"; then
        pass "diagnostics report expected tokens, rule context and farthest position"
    else
        fail "diagnostics report expected tokens, rule context and farthest position" "$(detail "$D/e2.txt")"
    fi
else
    fail "compile diagnostics parser" "$(detail "$D/nw.log") $(detail "$D/cc.log")"
fi

D="$TMP/tokpos"
mkdir -p "$D"
cat >"$D/g.n" <<'EOF'
Target C;
Suffix in, out;
Syntax Main;
Main = { item } Eof ;
item = ID </ fprintf(pr, "%s@%d:%d:%s:%d\n", TOKEN, NwccTokLine, NwccTokCol, NwccRuleName(), NwccRuleLine()); /> ;
EOF
if gen_in "$D" g.n >"$D/nw.log" 2>&1 && compile_parser "$D"; then
    printf 'abc\ndef\n  ghi\n' >"$D/in.in"
    if (cd "$D" && timeout 10 ./parser in.in) >/dev/null 2>&1 \
            && printf 'abc@1:1:item:1\ndef@2:1:item:2\nghi@3:3:item:3\n' | cmp -s - "$D/in.out"; then
        pass "NwccTokLine/Col and NwccRuleName/Line report token and rule positions"
    else
        fail "NwccTokLine/Col and NwccRuleName/Line report token and rule positions" "$(detail "$D/in.out")"
    fi
    (cd "$D" && timeout 10 ./parser --trace-tokens in.in) >/dev/null 2>"$D/tok.err"
    (cd "$D" && timeout 10 ./parser --coverage in.in) >/dev/null 2>"$D/cov.err"
    if grep -q 'tok ID abc @1:1' "$D/tok.err" && grep -q 'tok ID ghi @3:3' "$D/tok.err" \
            && grep -q 'coverage: 2 rules' "$D/cov.err" && grep -q 'uncovered:' "$D/cov.err"; then
        pass "--trace-tokens and --coverage report tokens and rule hits"
    else
        fail "--trace-tokens and --coverage report tokens and rule hits" "$(detail "$D/tok.err") $(detail "$D/cov.err")"
    fi
else
    fail "compile token-position parser" "$(detail "$D/nw.log") $(detail "$D/cc.log")"
fi

D="$TMP/tracebt"
mkdir -p "$D"
cat >"$D/g.n" <<'EOF'
Suffix in, out;
Syntax Main;
Main = "a" "b" | "c" ;
EOF
if gen_in "$D" g.n >"$D/nw.log" 2>&1 && compile_parser "$D"; then
    printf 'c' >"$D/in.in"
    (cd "$D" && timeout 10 ./parser --trace-backtrack in.in) >/dev/null 2>"$D/bt.err"
    if grep -q 'backtrack alt @1:1' "$D/bt.err"; then
        pass "--trace-backtrack reports alternative retries"
    else
        fail "--trace-backtrack reports alternative retries" "$(detail "$D/bt.err")"
    fi
else
    fail "compile backtrack-trace parser" "$(detail "$D/nw.log") $(detail "$D/cc.log")"
fi

D="$TMP/noactioncommit"
mkdir -p "$D"
cat >"$D/g.n" <<'EOF'
NoActionCommit;
Suffix in, out;
Syntax Main;
Main = "a" </ fprintf(pr, "A1\n"); /> "b" | "a" </ fprintf(pr, "A2\n"); /> "c" ;
EOF
if gen_in "$D" g.n >"$D/nw.log" 2>&1 && compile_parser "$D"; then
    printf 'a c' >"$D/in.in"
    if (cd "$D" && timeout 10 ./parser in.in) >/dev/null 2>&1 \
            && printf 'A1\nA2\n' | cmp -s - "$D/in.out"; then
        pass "NoActionCommit directive allows backtracking after actions"
    else
        fail "NoActionCommit directive allows backtracking after actions" "$(detail "$D/in.out")"
    fi
else
    fail "compile NoActionCommit parser" "$(detail "$D/nw.log") $(detail "$D/cc.log")"
fi

D="$TMP/operators"
mkdir -p "$D"
cat >"$D/g.n" <<'EOF'
Operators "<=", "<", "=", "+", "and";
Suffix in, out;
Syntax Main;
Main = { OP </ fprintf(pr, "[%s]", TOKEN); /> } Eof ;
EOF
if gen_in "$D" g.n >"$D/nw.log" 2>&1 && compile_parser "$D"; then
    printf '<= < = + and' >"$D/in.in"
    printf 'andy' >"$D/bad.in"
    if (cd "$D" && timeout 10 ./parser in.in) >/dev/null 2>&1 \
            && printf '[<=][<][=][+][and]' | cmp -s - "$D/in.out"; then
        (cd "$D" && timeout 10 ./parser bad.in) >/dev/null 2>/dev/null
        if [ $? -ne 0 ]; then
            pass "Operators directive matches longest operators with word boundaries"
        else
            fail "Operators directive matches longest operators with word boundaries" "andy was accepted"
        fi
    else
        fail "Operators directive matches longest operators with word boundaries" "$(detail "$D/in.out")"
    fi
else
    fail "compile Operators parser" "$(detail "$D/nw.log") $(detail "$D/cc.log")"
fi

D="$TMP/dirs"
mkdir -p "$D"
if [ "$(cd "$D" && timeout 10 "$NWCC" --runtime-dir)" = "$ROOT" ] \
        && [ "$(cd "$D" && timeout 10 "$NWCC" --cflags)" = "-I$ROOT" ]; then
    pass "--runtime-dir and --cflags report the nwcc2 runtime location"
else
    fail "--runtime-dir and --cflags report the nwcc2 runtime location" "unexpected output"
fi

D="$TMP/newcalc"
mkdir -p "$D"
if (cd "$D" && timeout 20 "$NWCC" new calcapp --template calc) >"$D/new.log" 2>&1 \
        && [ -f "$D/calcapp/calcapp.n" ] && [ -f "$D/calcapp/calcapp_rt.c" ]; then
    if (cd "$D/calcapp" && timeout 120 make >"$D/make.log" 2>&1 && timeout 60 make test) >"$D/test.log" 2>&1; then
        pass "nwcc2 new --template calc scaffolds a runnable interpreter"
    else
        fail "nwcc2 new --template calc scaffolds a runnable interpreter" "$(detail "$D/make.log") $(detail "$D/test.log")"
    fi
else
    fail "nwcc2 new --template calc scaffolds a runnable interpreter" "$(detail "$D/new.log")"
fi

LONGEXPR=$(awk 'BEGIN{printf "print 1"; for(i=0;i<60000;i++)printf "+1"; print ";"}')
if [ -x "$TMP/newcalc/calcapp/calcapp" ] \
        && printf '%s\n' "$LONGEXPR" | (cd "$TMP/newcalc/calcapp" && timeout 10 ./calcapp -) >"$TMP/long.out" 2>"$TMP/long.err" \
        && grep -q 'cannot evaluate expression' "$TMP/long.err"; then
    pass "NwccExpr evaluator rejects overly deep expression trees without crashing"
else
    fail "NwccExpr evaluator rejects overly deep expression trees without crashing" "$(detail "$TMP/long.out") $(detail "$TMP/long.err")"
fi

D="$TMP/fmt"
mkdir -p "$D"
cat >"$D/g.n" <<'EOF'
Suffix in, out;
Syntax Main;
Main = "a"    </ fprintf(pr, "A\n"); /> | "b" </ fprintf(pr, "B\n"); /> ;
Lit = "</x>" </ fprintf(pr, "L\n"); /> ;
EOF
if gen_in "$D" g.n >"$D/nw.log" 2>&1; then
    cp "$D/g.c" "$D/before.c"
    if (cd "$D" && timeout 10 "$NWCC" fmt -i --col 24 g.n) >"$D/fmt.log" 2>&1 \
            && grep -q "$(printf 'Main = "a"')	" "$D/g.n" \
            && rm -f "$D/g.c" && gen_in "$D" g.n >"$D/nw2.log" 2>&1 \
            && cmp -s "$D/before.c" "$D/g.c"; then
        pass "nwcc2 fmt aligns actions without changing generated C"
    else
        fail "nwcc2 fmt aligns actions without changing generated C" "$(detail "$D/fmt.log") $(detail "$D/nw2.log")"
    fi
else
    fail "compile fmt test grammar" "$(detail "$D/nw.log")"
fi


D="$TMP/recover"
mkdir -p "$D"
cat >"$D/g.n" <<'EOF'
Target C;
Suffix in, out;
Syntax Main;
Main = { stmt } Eof ;
stmt = RECOVER(good, ";") ;
good = "ok" </ fprintf(pr, "OK\n"); /> ";" ;
EOF
if gen_in "$D" g.n >"$D/nw.log" 2>&1 && compile_parser "$D"; then
    printf 'ok ;\n bad stuff ;\n oops ;\n ok ;\n' >"$D/t.in"
    (cd "$D" && timeout 10 ./parser t.in) >/dev/null 2>"$D/err.txt"
    rc=$?
    if [ "$rc" -eq 1 ] \
            && printf 'OK\nOK\n' | cmp -s - "$D/t.out" \
            && grep -q '# 2:2 : error... .*is missing' "$D/err.txt" \
            && grep -q '# 3:2 : error... .*is missing' "$D/err.txt"; then
        pass "RECOVER reports multiple errors, skips to sync tokens and finishes"
    else
        fail "RECOVER reports multiple errors, skips to sync tokens and finishes" "rc=$rc $(detail "$D/err.txt")"
    fi
else
    fail "compile RECOVER grammar" "$(detail "$D/nw.log") $(detail "$D/cc.log")"
fi

D="$TMP/runner"
mkdir -p "$D/tests"
cat >"$D/g.n" <<'EOF'
Target C;
Suffix in, out;
Syntax Main;
Main = { "print" CSTRINGS ";" </ fprintf(pr, "%s\n", TOKEN); /> } Eof ;
EOF
printf 'print "hi";\n' >"$D/tests/hello.in"
printf 'hi\n' >"$D/tests/hello.expected"
printf 'print "a";print "b";\n' >"$D/tests/two.in"
printf 'a\nb\n' >"$D/tests/two.expected"
printf 'print ;\n' >"$D/tests/bad.in"
printf 'is missing' >"$D/tests/bad.err"
if (cd "$D" && timeout 60 "$NWCC" test g.n) >"$D/run.log" 2>&1 \
        && grep -q '3 passed, 0 failed' "$D/run.log"; then
    printf 'wrong\n' >"$D/tests/two.expected"
    if (cd "$D" && timeout 60 "$NWCC" test g.n) >"$D/run2.log" 2>&1; then
        fail "nwcc2 test runs golden cases and detects mismatches" "failing case accepted"
    elif grep -q 'FAIL two.in' "$D/run2.log" && grep -q '2 passed, 1 failed' "$D/run2.log"; then
        pass "nwcc2 test runs golden cases and detects mismatches"
    else
        fail "nwcc2 test runs golden cases and detects mismatches" "$(detail "$D/run2.log")"
    fi
else
    fail "nwcc2 test runs golden cases and detects mismatches" "$(detail "$D/run.log")"
fi


# ------------------------------------------------------------
# セキュリティ・堅牢性の回帰テスト (nwcc2)
# ------------------------------------------------------------
D="$TMP/fmtcol"
mkdir -p "$D"
cat >"$D/g.n" <<'EOF'
Suffix in, out;
Syntax Main;
Main = "a" </ pr = pr; /> Eof ;
EOF
if timeout 5 "$NWCC" fmt --col -1 "$D/g.n" >"$D/c1.out" 2>"$D/c1.err" \
        && timeout 5 "$NWCC" fmt --col 999999999999 "$D/g.n" >"$D/c2.out" 2>"$D/c2.err" \
        && ! timeout 5 "$NWCC" fmt --col abc "$D/g.n" >"$D/c3.out" 2>"$D/c3.err"; then
    pass "nwcc2 fmt clamps or rejects --col values safely"
else
    fail "nwcc2 fmt clamps or rejects --col values safely" "$(detail "$D/c1.err") $(detail "$D/c3.err")"
fi

D="$TMP/fmtsymlink"
mkdir -p "$D"
cat >"$D/g.n" <<'EOF'
Suffix in, out;
Syntax Main;
Main = "a" </ pr = pr; /> Eof ;
EOF
printf 'PRECIOUS\n' >"$D/victim.txt"
ln -s "$D/victim.txt" "$D/g.n.fmt.tmp"
if (cd "$D" && timeout 10 "$NWCC" fmt -i g.n) >"$D/fmt.log" 2>&1 \
        && [ "$(cat "$D/victim.txt")" = "PRECIOUS" ] \
        && [ ! -L "$D/g.n" ] && [ -f "$D/g.n" ]; then
    pass "nwcc2 fmt -i replaces the grammar atomically without following a temp symlink"
else
    fail "nwcc2 fmt -i replaces the grammar atomically without following a temp symlink" "$(detail "$D/fmt.log")"
fi

D="$TMP/testclean"
mkdir -p "$D/cases" "$D/tmp"
printf 'x\n' >"$D/cases/a.in"
printf 'Suffix in, out;\nSyntax Main;\nMain = \n' >"$D/bad.n"
if ! (cd "$D" && TMPDIR="$D/tmp" timeout 20 "$NWCC" test bad.n cases) >"$D/test.log" 2>&1 \
        && [ -z "$(ls -A "$D/tmp" 2>/dev/null | head -n 1)" ]; then
    pass "nwcc2 test removes its temporary directory on generation failure"
else
    fail "nwcc2 test removes its temporary directory on generation failure" "leftover: $(ls -A "$D/tmp" 2>/dev/null | tr '\n' ' ')"
fi

D="$TMP/recbad"
mkdir -p "$D"
printf 'Suffix in, out;\nSyntax Main;\nMain = { stmt } Eof ;\nstmt = RECOVER(good) ;\ngood = "ok" ";" ;\n' >"$D/nosync.n"
LONGSYNC=$(awk 'BEGIN{for(i=0;i<300;i++)printf "S"}')
printf 'Suffix in, out;\nSyntax Main;\nMain = { stmt } Eof ;\nstmt = RECOVER(good, "%s") ;\ngood = "ok" ";" ;\n' "$LONGSYNC" >"$D/long.n"
printf 'Suffix in, out;\nSyntax Main;\nMain = { stmt } Eof ;\nstmt = RECOVER(good, "a", "b", "c", "d", "e", "f", "g", "h", "i", "j", "k", "l", "m", "n", "o", "p", "q", "r", "s", "t", "u", "v", "w", "x", "y", "z", "aa", "ab", "ac", "ad", "ae", "af", "ag") ;\ngood = "ok" ";" ;\n' >"$D/many.n"
printf 'Suffix in, out;\nSyntax Main;\nMain = { RECOVER(RECOVER(good, ";"), "x") } Eof ;\ngood = "ok" ";" ;\n' >"$D/nest.n"
if ! timeout 10 "$NWCC" -o "$D/nosync.c" "$D/nosync.n" >"$D/nosync.log" 2>&1 && [ ! -f "$D/nosync.c" ] \
        && grep -q 'RECOVER requires at least one sync string' "$D/nosync.log" \
        && ! timeout 10 "$NWCC" -o "$D/long.c" "$D/long.n" >"$D/long.log" 2>&1 \
        && grep -q 'sync string must be 1..255' "$D/long.log" \
        && ! timeout 10 "$NWCC" -o "$D/many.c" "$D/many.n" >"$D/many.log" 2>&1 \
        && grep -q 'too many RECOVER sync strings' "$D/many.log" \
        && ! timeout 10 "$NWCC" -o "$D/nest.c" "$D/nest.n" >"$D/nest.log" 2>&1 \
        && grep -q 'nested RECOVER is not supported' "$D/nest.log"; then
    pass "RECOVER rejects missing/too-long/too-many sync strings and nesting at generation"
else
    fail "RECOVER rejects missing/too-long/too-many sync strings and nesting at generation" "$(detail "$D/nosync.log") $(detail "$D/long.log") $(detail "$D/nest.log")"
fi

D="$TMP/deeprule"
mkdir -p "$D"
cat >"$D/g.n" <<'EOF'
Suffix in, out;
Syntax Main;
Main = deep "x" </ fprintf(stderr, "ruletop=[%s]\n", NwccRuleName()); /> Eof ;
deep = "(" [ deep ] ")" ;
EOF
P=$(awk 'BEGIN{for(i=0;i<600;i++)printf "("; for(i=0;i<600;i++)printf ")"}')
printf '%sx' "$P" >"$D/in.in"
if gen_in "$D" g.n >"$D/nw.log" 2>&1 && compile_parser "$D"; then
    if (cd "$D" && timeout 10 ./parser in.in) >/dev/null 2>"$D/err.txt" \
            && grep -q 'ruletop=\[Main\]' "$D/err.txt"; then
        pass "rule context survives nesting deeper than the 512-frame rule stack"
    else
        fail "rule context survives nesting deeper than the 512-frame rule stack" "$(detail "$D/err.txt")"
    fi
else
    fail "compile deep-rule parser" "$(detail "$D/nw.log") $(detail "$D/cc.log")"
fi

D="$TMP/pathdir"
mkdir -p "$D"
cp "$NWCC" "$D/nwcc2"
cp "$ROOT/nwcclex.c" "$D/nwcclex.c"
PATHDIR_OUT=$(cd /tmp && env PATH="$D:$PATH" timeout 10 nwcc2 --runtime-dir 2>&1)
if [ "$PATHDIR_OUT" = "$D" ]; then
    pass "--runtime-dir resolves the executable found via PATH"
else
    fail "--runtime-dir resolves the executable found via PATH" "$PATHDIR_OUT"
fi

D="$TMP/bigchain"
mkdir -p "$D"
awk 'BEGIN{print "Suffix in;"; print "Syntax R0;"; for(i=0;i<49999;i++) printf "R%d = R%d \"a\" ;\n", i, i+1; print "R49999 = \"a\" ;"}' >"$D/g.n"
if timeout 40 "$NWCC" -o "$D/g.c" "$D/g.n" >"$D/nw.log" 2>&1 && [ -s "$D/g.c" ]; then
    pass "linter handles a 50000-rule left-recursion chain without stack overflow"
else
    fail "linter handles a 50000-rule left-recursion chain without stack overflow" "$(detail "$D/nw.log")"
fi

printf -- '-----\n%d passed, %d failed\n' "$PASS" "$FAIL"
[ "$FAIL" -eq 0 ]
