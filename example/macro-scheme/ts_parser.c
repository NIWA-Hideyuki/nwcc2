/* ------------------------------------------------------------------
 * ts_parser.c -- nwcc が生成する EBNF 規則と既存の評価器をつなぐ橋渡し
 *
 * tiny-forth と同じ構成:
 *   Main  = </ TsMain(); />       … ランタイムのドライバ
 *   Program = { datum ... }       … EBNF 規則が構文木 (Val*) を組み立てる
 *
 * ここでは RdFp から文字を読み、各 EBNF 規則の先頭に置けるトークン
 * マッチャ (成功 0 / 失敗非 0) と、構文木を積み上げるアクションを
 * 定義する。評価そのものは ts_runtime.c の ts_eval() が行う。
 * ------------------------------------------------------------------ */

#include "ts_parser.h"

/* nwcc が生成する Program() (macro-scheme.c) */
int Program(void);

/*  last completed datum / last top-level result  */
static Val* ts_built = NULL;
static Val* ts_result = NULL;
static int ts_repl_mode = 0;
static int ts_quote_kind = 0;          /* TsQuotePrefix が設定 */
static char ts_tok[65536];

/* 組み立て用フレーム。kind: 1=list, 2=vector, 3=quote  */
typedef struct {
  int kind;
  Val* head;
  Val* tail;
  Val* dot;                          /* 点対の cdr (list のみ) */
  int q;                             /* quote の種類 (quote のみ) */
} TsFrame;
static TsFrame ts_frames[4096];
static int ts_ftop = 0;

/* ---------- 文字レベル ---------- */
static int ts_peekc(void) {
  int c = fgetc(RdFp);
  if (c != EOF) ungetc(c, RdFp);
  return c;
}

static int ts_is_delim(int c) {
  return c == EOF || isspace((unsigned char)c) ||
         c=='(' || c==')' || c=='"' || c=='\'' || c=='`' || c==',' ||
         c==';' || c=='[' || c==']' || c=='{' || c=='}';
}

/* 空白・行コメント (; ...)・ブロックコメント (#| ... |#) を読み飛ばす */
static void ts_skip(void) {
  for (;;) {
    int c = fgetc(RdFp);
    if (c == EOF) return;
    if (isspace((unsigned char)c)) continue;
    if (c == ';') {
      do { c = fgetc(RdFp); } while (c != EOF && c != '\n');
      continue;
    }
    if (c == '#') {
      int c2 = fgetc(RdFp);
      if (c2 == '|') {
        int depth = 1;
        while (depth > 0) {
          int ch = fgetc(RdFp);
          if (ch == EOF) break;
          if (ch == '#') {
            int nx = fgetc(RdFp);
            if (nx == '|') depth++;
            else if (nx != EOF) ungetc(nx, RdFp);
          } else if (ch == '|') {
            int nx = fgetc(RdFp);
            if (nx == '#') depth--;
            else if (nx != EOF) ungetc(nx, RdFp);
          }
        }
        continue;
      }
      if (c2 != EOF) ungetc(c2, RdFp);
    }
    ungetc(c, RdFp);
    return;
  }
}

/* 区切り文字までのatomを ts_tok へ。区切り文字は戻す。 */
static void ts_read_atom(char* buf, size_t cap) {
  size_t i = 0;
  int c;
  while ((c = fgetc(RdFp)) != EOF && !ts_is_delim(c)) {
    if (i + 1 < cap) buf[i++] = (char)c;
  }
  if (c != EOF) ungetc(c, RdFp);
  buf[i] = '\0';
}

/* 旧リーダと同じ数値判定 (strtod がトークン全体を消費するか) */
static int ts_token_is_number(const char* s) {
  size_t n = strlen(s);
  int maybe = n && (isdigit((unsigned char)s[0]) || s[0]=='+' ||
                    s[0]=='-' || s[0]=='.');
  char* end;
  if (n == 0 || strcmp(s,"+")==0 || strcmp(s,"-")==0) return 0;
  if (!(maybe && n > 1) && !(n==1 && isdigit((unsigned char)s[0]))) return 0;
  strtod(s, &end);
  return *end == '\0';
}

/* ---------- EBNF の先頭に置くトークンマッチャ (成功 0 / 失敗非 0) ---------- */
static int ts_ch(int want) {
  ts_skip();
  int c = fgetc(RdFp);
  if (c != want) { if (c != EOF) ungetc(c, RdFp); return -1; }
  return 0;
}

int TsLParen(void)       { return ts_ch('('); }
int TsRParen(void)       { return ts_ch(')'); }
int TsDot(void)          { return ts_ch('.'); }

int TsQuotePrefix(void) {
  ts_skip();
  int c = fgetc(RdFp);
  if (c == '\'') { ts_quote_kind = 1; return 0; }
  if (c == '`')  { ts_quote_kind = 2; return 0; }
  if (c == ',') {
    int c2 = fgetc(RdFp);
    if (c2 == '@') { ts_quote_kind = 4; return 0; }
    if (c2 != EOF) ungetc(c2, RdFp);
    ts_quote_kind = 3;
    return 0;
  }
  if (c != EOF) ungetc(c, RdFp);
  return -1;
}

int TsVecBegin(void) {
  long save = FilePointSave();
  ts_skip();
  if (fgetc(RdFp) != '#') { FilePointResume(save); return -1; }
  if (fgetc(RdFp) != '(') { FilePointResume(save); return -1; }
  return 0;
}

/* リスト要素の先頭: ')' でも '.' でもなければ成功 (消費しない) */
int TsItemStart(void) {
  ts_skip();
  int c = ts_peekc();
  if (c == EOF || c == ')' || c == '.') return -1;
  return 0;
}

/* ベクタ要素の先頭: ')' でなければ成功 (消費しない) */
int TsVecItemStart(void) {
  ts_skip();
  int c = ts_peekc();
  if (c == EOF || c == ')') return -1;
  return 0;
}

int TsString(void) {
  long save = FilePointSave();
  ts_skip();
  if (fgetc(RdFp) != '"') { FilePointResume(save); return -1; }
  char buf[65536];
  int i = 0;
  for (;;) {
    int c = fgetc(RdFp);
    if (c == EOF) { FilePointResume(save); ts_error("unterminated string"); return -1; }
    if (c == '"') break;
    if (c == '\\') {
      int e = fgetc(RdFp);
      switch (e) {
        case 'n': c = '\n'; break;
        case 't': c = '\t'; break;
        case 'r': c = '\r'; break;
        case '\\': c = '\\'; break;
        case '"': c = '"'; break;
        case '0': c = '\0'; break;
        case 'e': c = 0x1b; break;
        case 'x': {
          char hex[3];
          hex[0] = (char)fgetc(RdFp);
          hex[1] = (char)fgetc(RdFp);
          hex[2] = '\0';
          c = (int)strtol(hex, NULL, 16);
          break;
        }
        default: c = e; break;
      }
    }
    if (i < (int)sizeof(buf)-1) buf[i++] = (char)c;
  }
  buf[i] = '\0';
  ts_built = mkstr(buf);
  return 0;
}

int TsCharLit(void) {
  long save = FilePointSave();
  int pc, bi;
  char buf[256];
  ts_skip();
  if (fgetc(RdFp) != '#') goto tschar_fail;
  if (fgetc(RdFp) != '\\') goto tschar_fail;
  pc = ts_peekc();
  if (pc == 'x' || pc == 'X') {
    fgetc(RdFp);
    char hx[5];
    hx[0] = (char)fgetc(RdFp);
    hx[1] = (char)fgetc(RdFp);
    hx[2] = '\0';
    ts_built = mkchar((int)strtol(hx, NULL, 16));
    return 0;
  }
  if (pc == EOF) goto tschar_fail;
  if (ts_is_delim(pc)) { ts_built = mkchar(fgetc(RdFp)); return 0; }
  bi = 0;
  while ((pc = ts_peekc()) != EOF && !ts_is_delim(pc)) {
    if (bi < 255) buf[bi++] = (char)fgetc(RdFp);
    else fgetc(RdFp);
  }
  buf[bi] = '\0';
  if (strcmp(buf,"space")==0)    ts_built = mkchar(' ');
  else if (strcmp(buf,"newline")==0) ts_built = mkchar('\n');
  else if (strcmp(buf,"tab")==0)     ts_built = mkchar('\t');
  else if (strcmp(buf,"return")==0)  ts_built = mkchar('\r');
  else ts_built = mkchar((unsigned char)buf[0]);
  return 0;
tschar_fail:
  FilePointResume(save);
  return -1;
}

int TsBool(void) {
  long save = FilePointSave();
  int c2;
  ts_skip();
  if (fgetc(RdFp) != '#') goto tsbool_fail;
  c2 = fgetc(RdFp);
  if (c2=='t' || c2=='T') ts_built = VTRUE;
  else if (c2=='f' || c2=='F') ts_built = VFALSE;
  else goto tsbool_fail;
  return 0;
tsbool_fail:
  FilePointResume(save);
  return -1;
}

int TsNumber(void) {
  long save = FilePointSave();
  ts_skip();
  int c = ts_peekc();
  if (!(isdigit((unsigned char)c) || c=='+' || c=='-' || c=='.')) {
    FilePointResume(save);
    return -1;
  }
  ts_read_atom(ts_tok, sizeof(ts_tok));
  if (!ts_token_is_number(ts_tok)) { FilePointResume(save); return -1; }
  ts_built = mknum(strtod(ts_tok, NULL));
  return 0;
}

int TsSymbol(void) {
  long save = FilePointSave();
  ts_skip();
  int c = ts_peekc();
  if (c == EOF || ts_is_delim(c)) { FilePointResume(save); return -1; }
  ts_read_atom(ts_tok, sizeof(ts_tok));
  if (!ts_tok[0] || ts_token_is_number(ts_tok)) { FilePointResume(save); return -1; }
  ts_built = mksym(ts_tok);
  return 0;
}

/* ---------- 構文木を組み立てるアクション ---------- */
static void ts_push(int kind, int q) {
  if (ts_ftop >= (int)(sizeof(ts_frames)/sizeof(ts_frames[0]))) {
    ts_error("too deeply nested expression");
    return;
  }
  TsFrame* f = &ts_frames[ts_ftop++];
  f->kind = kind; f->head = VNIL; f->tail = VNIL; f->dot = NULL; f->q = q;
}

static TsFrame* ts_top(void) { return &ts_frames[ts_ftop-1]; }

static void ts_append(TsFrame* f, Val* v) {
  Val* cell = mkpair(v, VNIL);
  if (is_nil(f->head)) { f->head = cell; f->tail = cell; }
  else { f->tail->u.p.cdr = cell; f->tail = cell; }
}

void TsListBegin(void) { ts_push(1, 0); }
void TsVecBeginNode(void) { ts_push(2, 0); }
void TsQuoteBegin(void) { ts_push(3, ts_quote_kind); }

void TsListAdd(void) { if (ts_ftop > 0) ts_append(ts_top(), ts_built); }
void TsVecAdd(void)  { if (ts_ftop > 0) ts_append(ts_top(), ts_built); }
void TsListDot(void) { if (ts_ftop > 0) ts_top()->dot = ts_built; }

void TsListEnd(void) {
  if (ts_ftop <= 0) return;
  TsFrame f = ts_frames[--ts_ftop];
  Val* head = f.head;
  if (f.dot) {
    if (is_nil(head)) head = f.dot;
    else {
      Val* t = head;
      while (!is_nil(t->u.p.cdr)) t = t->u.p.cdr;
      t->u.p.cdr = f.dot;
    }
  }
  ts_built = head;
}

void TsVecEnd(void) {
  if (ts_ftop <= 0) return;
  TsFrame f = ts_frames[--ts_ftop];
  int n = 0;
  for (Val* t = f.head; !is_nil(t); t = t->u.p.cdr) n++;
  Val* vec = mkvec(n);
  int i = 0;
  for (Val* t = f.head; !is_nil(t); t = t->u.p.cdr, i++) vec->u.v.items[i] = t->u.p.car;
  ts_built = vec;
}

void TsQuoteEnd(void) {
  if (ts_ftop <= 0) return;
  TsFrame f = ts_frames[--ts_ftop];
  const char* name = f.q==1 ? "quote" : f.q==2 ? "quasiquote"
                   : f.q==3 ? "unquote" : "unquote-splicing";
  ts_built = mkpair(mksym(name), mkpair(ts_built, VNIL));
}

/* トップレベルの datum を評価する (REPL では結果を表示) */
void TsEvalTop(void) {
  ts_result = ts_eval(ts_built, ts_global_env);
  if (ts_repl_mode && ts_result && ts_result != VVOID) {
    ts_write_val(ts_result, stdout, 0);
    fputc('\n', stdout);
    fflush(stdout);
  }
}

/* ---------- ドライバ ---------- */
static void ts_reset_buf(char** buf, size_t* len, size_t* cap) {
  *len = 0;
  (*buf)[0] = '\0';
  (void)cap;
}

/* GC が保守的にスタックを走査するときの上端 (TsMain のフレーム基準) */
void ts_parser_gc_scan(void (*visit)(void*)) {
  if (!visit) return;
  visit(ts_built);
  visit(ts_result);
  for (int i = 0; i < ts_ftop && i < (int)(sizeof(ts_frames)/sizeof(ts_frames[0])); i++) {
    visit(ts_frames[i].head);
    visit(ts_frames[i].tail);
    visit(ts_frames[i].dot);
  }
}

void TsMain(void) {
  ts_gc_set_stack_bottom(__builtin_frame_address(0));
  init_constants();
  ts_out = stdout;
  ts_throwing = 1;
  ts_global_env = make_env(NULL);
  install_prims(ts_global_env);
  ts_in = RdFp;
  ts_repl_mode = (RdFp == stdin);

  if (ts_repl_mode) {
    fputs("macro-scheme REPL  (Ctrl-D で終了)\n", stdout);
    char* buf = (char*)malloc(1);
    size_t len = 0, cap = 1;
    buf[0] = '\0';
    for (;;) {
      fputs(ts_paren_depth(buf) > 0 ? "  ... " : "ts> ", stdout);
      fflush(stdout);
      char line[4096];
      if (!fgets(line, sizeof line, stdin)) break;
      size_t ll = strlen(line);
      if (len + ll + 1 > cap) {
        cap = (len + ll + 1) * 2;
        buf = (char*)realloc(buf, cap);
      }
      memcpy(buf + len, line, ll);
      len += ll;
      buf[len] = '\0';
      if (ts_paren_depth(buf) > 0) continue;
      if (ts_blank_line(buf)) { ts_reset_buf(&buf,&len,&cap); continue; }
      FILE* f = fmemopen(buf, len, "r");
      if (!f) { ts_reset_buf(&buf,&len,&cap); continue; }
      FILE* save_in = ts_in;
      FILE* save_rd = RdFp;
      ts_in = f;
      RdFp = f;
      ts_eof = 0;
      ts_ftop = 0;
      if (setjmp(ts_jmp) != 0) {
        /* このバッファは捨てて次の入力へ */
      } else {
        ErrorFlg = Program();
        (void)ErrorFlg;
      }
      ts_in = save_in;
      RdFp = save_rd;
      fclose(f);
      ts_reset_buf(&buf,&len,&cap);
    }
    free(buf);
    fputc('\n', stdout);
    return;
  }

  /* ファイルモード: init.scm があれば読み込む (失敗は無視) */
  {
    FILE* f = fopen("init.scm", "r");
    if (f) {
      fclose(f);
      if (setjmp(ts_jmp) == 0) {
        Val* fn = mkstr("init.scm");
        prim_load(mkpair(fn, VNIL), ts_global_env);
      }
      ts_ftop = 0;
    }
  }

  ts_eof = 0;
  for (;;) {
    if (setjmp(ts_jmp) != 0) {
      /* 評価エラー: 行の残りを読み飛ばして続行 */
      int ch;
      do { ch = fgetc(RdFp); } while (ch != '\n' && ch != EOF);
      ts_ftop = 0;
      ts_eof = 0;
      if (ch == EOF) break;
      continue;
    }
    ErrorFlg = Program();
    (void)ErrorFlg;
    break;
  }
  ts_throwing = 0;
}
