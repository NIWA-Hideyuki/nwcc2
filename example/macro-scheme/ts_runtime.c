#include "ts_runtime.h"
#include <time.h>
#include <stdint.h>
#include <errno.h>
#include <unistd.h>
#include <sys/select.h>
#include <sys/time.h>
#include <termios.h>
#include <signal.h>
#include <stdlib.h>

/* キーエコー抑止: inkey 初回呼び出し時に端末を raw にし、終了時
 * (通常終了 / Ctrl-C) に元の設定へ戻す。read のたびに ECHO を
 * 戻すと矢印キーの ESC [ D/C が画面に出るため、実行中は維持する。 */
static struct termios ts_term_orig;
static int ts_term_ready = 0;

static void ts_term_restore(void) {
  if (ts_term_ready) {
    tcsetattr(STDIN_FILENO, TCSANOW, &ts_term_orig);
    ts_term_ready = 0;
  }
}

static void ts_term_sigint(int sig) {
  (void)sig;
  ts_term_restore();
  signal(SIGINT, SIG_DFL);
  raise(SIGINT);
}

static void ts_term_raw(void) {
  struct termios t;
  if (ts_term_ready || !isatty(STDIN_FILENO)) return;
  if (tcgetattr(STDIN_FILENO, &ts_term_orig) != 0) return;
  t = ts_term_orig;
  t.c_lflag &= ~(tcflag_t)(ICANON | ECHO);
  t.c_cc[VMIN] = 0;
  t.c_cc[VTIME] = 0;
  if (tcsetattr(STDIN_FILENO, TCSANOW, &t) == 0) {
    ts_term_ready = 1;
    atexit(ts_term_restore);
    signal(SIGINT, ts_term_sigint);
  }
}

/* 共有グローバルの実体 (宣言は ts_runtime.h) */
FILE* ts_in = NULL;
FILE* ts_out = NULL;
jmp_buf ts_jmp;
int ts_throwing = 0;
int ts_eof = 0;

Val* VNIL = NULL;
Val* VTRUE = NULL;
Val* VFALSE = NULL;
Val* VVOID = NULL;
Env* ts_global_env = NULL;
static Val* ts_current_input = NULL;
static Val* ts_current_output = NULL;

/* ------------------------------------------------------------------
 * 保守的 mark-sweep GC
 *
 * Val と Env をすべて GC 管理のヒープオブジェクトにし、ルート
 * (グローバル、定数、パーサの構築中フレーム) と C スタックを走査して
 * 到達可能なものをマークする。値と環境の循環も回収できる。
 * ------------------------------------------------------------------ */
#define GC_KIND_VAL 1
#define GC_KIND_ENV 2
#define GC_OBJ_LIMIT 50000u
#define GC_BYTE_LIMIT (16u * 1024u * 1024u)

typedef struct GcHeader {
  struct GcHeader* next;
  unsigned char kind;
  unsigned char mark;
} GcHeader;

static GcHeader* gc_all = NULL;
static void** gc_table = NULL;
static size_t gc_table_cap = 0;
static size_t gc_table_count = 0;
static size_t gc_objects_since_gc = 0;
static size_t gc_bytes_since_gc = 0;
static int gc_initialized = 0;
static int gc_collecting = 0;
static uintptr_t ts_stack_bottom = 0;

static void** gc_mark_stack = NULL;
static size_t gc_mark_top = 0;
static size_t gc_mark_cap = 0;

static size_t gc_ptr_hash(void* p) {
  uintptr_t x = (uintptr_t)p;
  x ^= x >> 33;
  x *= (uintptr_t)0xff51afd7ed558ccdULL;
  x ^= x >> 33;
  return (size_t)x;
}

static void gc_table_grow(void) {
  size_t newcap = gc_table_cap ? gc_table_cap * 2 : 4096;
  void** nt = (void**)calloc(newcap, sizeof(void*));
  if (!nt) { fprintf(stderr, "out of memory\n"); exit(1); }
  for (size_t i = 0; i < gc_table_cap; i++) {
    void* k = gc_table ? gc_table[i] : NULL;
    if (!k) continue;
    size_t j = gc_ptr_hash(k) & (newcap - 1);
    while (nt[j]) j = (j + 1) & (newcap - 1);
    nt[j] = k;
  }
  free(gc_table);
  gc_table = nt;
  gc_table_cap = newcap;
}

static int gc_table_contains(void* p) {
  if (!gc_table_cap) return 0;
  size_t mask = gc_table_cap - 1;
  size_t j = gc_ptr_hash(p) & mask;
  while (gc_table[j]) {
    if (gc_table[j] == p) return 1;
    j = (j + 1) & mask;
  }
  return 0;
}

static void gc_table_add(void* p) {
  if (!gc_table_cap) gc_table_grow();
  if ((gc_table_count + 1) * 2 >= gc_table_cap) gc_table_grow();
  size_t mask = gc_table_cap - 1;
  size_t j = gc_ptr_hash(p) & mask;
  while (gc_table[j] && gc_table[j] != p) j = (j + 1) & mask;
  if (!gc_table[j]) { gc_table[j] = p; gc_table_count++; }
}

static void ts_gc_ensure_init(void) {
  if (gc_initialized) return;
  gc_all = NULL;
  gc_table = NULL;
  gc_table_cap = 0;
  gc_table_count = 0;
  gc_objects_since_gc = 0;
  gc_bytes_since_gc = 0;
  gc_collecting = 0;
  gc_mark_stack = NULL;
  gc_mark_top = 0;
  gc_mark_cap = 0;
  gc_table_grow();
  gc_initialized = 1;
  if (!ts_stack_bottom) {
    volatile char a;
    ts_stack_bottom = (uintptr_t)&a;
  }
}

void ts_gc_set_stack_bottom(void* addr) {
  ts_gc_ensure_init();
  ts_stack_bottom = (uintptr_t)addr;
}

static void gc_charge(size_t n) { gc_bytes_since_gc += n; }

static void gc_mark_push(void* p) {
  if (gc_mark_top == gc_mark_cap) {
    size_t nc = gc_mark_cap ? gc_mark_cap * 2 : 1024;
    void** ns = (void**)realloc(gc_mark_stack, nc * sizeof(void*));
    if (!ns) { fprintf(stderr, "out of memory\n"); exit(1); }
    gc_mark_stack = ns;
    gc_mark_cap = nc;
  }
  gc_mark_stack[gc_mark_top++] = p;
}

static void gc_visit(void* p) {
  if (!p) return;
  if (!gc_table_contains(p)) return;
  GcHeader* h = (GcHeader*)((char*)p - sizeof(GcHeader));
  if (h->mark) return;
  h->mark = 1;
  gc_mark_push(p);
}

static void gc_mark_children(void* p) {
  GcHeader* h = (GcHeader*)((char*)p - sizeof(GcHeader));
  if (h->kind == GC_KIND_ENV) {
    Env* e = (Env*)p;
    gc_visit(e->parent);
    for (int i = 0; i < e->n; i++) gc_visit(e->vals[i]);
    return;
  }
  Val* v = (Val*)p;
  switch (v->type) {
    case V_PAIR:
      gc_visit(v->u.p.car);
      gc_visit(v->u.p.cdr);
      break;
    case V_VEC:
      if (v->u.v.items) {
        for (int i = 0; i < v->u.v.len; i++) gc_visit(v->u.v.items[i]);
      }
      break;
    case V_PROC:
      if (!v->u.proc.is_prim) {
        gc_visit(v->u.proc.params);
        gc_visit(v->u.proc.body);
        gc_visit(v->u.proc.env);
      }
      break;
    default:
      break;
  }
}

static void ts_gc_collect(void) {
  if (!gc_initialized || gc_collecting) return;
  gc_collecting = 1;

  for (GcHeader* h = gc_all; h; h = h->next) h->mark = 0;

  /* グローバルルート */
  gc_visit(VNIL);
  gc_visit(VTRUE);
  gc_visit(VFALSE);
  gc_visit(VVOID);
  gc_visit(ts_global_env);
  gc_visit(ts_current_input);
  gc_visit(ts_current_output);
  ts_parser_gc_scan(gc_visit);

  /* 保存レジスタ */
  jmp_buf regs;
  memset(&regs, 0, sizeof(regs));
  if (setjmp(regs) == 0) {
    uintptr_t* rp = (uintptr_t*)&regs;
    size_t rn = sizeof(regs) / sizeof(uintptr_t);
    for (size_t i = 0; i < rn; i++) gc_visit((void*)rp[i]);
  }

  /* C スタック (スタックは下方向に伸びる環境を想定し、上下を揃えて走査) */
  volatile char anchor;
  uintptr_t a = (uintptr_t)&anchor;
  uintptr_t b = ts_stack_bottom;
  if (b) {
    if (a > b) { uintptr_t t = a; a = b; b = t; }
    a &= ~(uintptr_t)(sizeof(uintptr_t) - 1);
    for (uintptr_t p = a; p < b; p += sizeof(uintptr_t)) {
      uintptr_t w = *(uintptr_t*)p;
      gc_visit((void*)w);
    }
  }

  while (gc_mark_top > 0) {
    void* p = gc_mark_stack[--gc_mark_top];
    gc_mark_children(p);
  }

  /* スイープ */
  GcHeader** link = &gc_all;
  while (*link) {
    GcHeader* h = *link;
    if (h->mark) {
      h->mark = 0;
      link = &h->next;
      continue;
    }
    *link = h->next;
    void* p = (char*)h + sizeof(GcHeader);
    if (h->kind == GC_KIND_ENV) {
      Env* e = (Env*)p;
      for (int i = 0; i < e->n; i++) free(e->names[i]);
      free(e->names);
      free(e->vals);
    } else {
      Val* v = (Val*)p;
      switch (v->type) {
        case V_SYM:
        case V_STR:
          free(v->u.s);
          break;
        case V_VEC:
          free(v->u.v.items);
          break;
        case V_PROC:
          if (v->u.proc.name) free(v->u.proc.name);
          break;
        default:
          break;
      }
    }
    free(h);
  }

  /* ハッシュ表を生存オブジェクトだけで再構築 */
  if (gc_table_cap) memset(gc_table, 0, gc_table_cap * sizeof(void*));
  gc_table_count = 0;
  for (GcHeader* h = gc_all; h; h = h->next) {
    void* p = (char*)h + sizeof(GcHeader);
    gc_table_add(p);
  }

  free(gc_mark_stack);
  gc_mark_stack = NULL;
  gc_mark_top = 0;
  gc_mark_cap = 0;
  gc_objects_since_gc = 0;
  gc_bytes_since_gc = 0;
  gc_collecting = 0;
}

static void* gc_alloc(size_t size, int kind) {
  ts_gc_ensure_init();
  if (!gc_collecting &&
      (gc_objects_since_gc >= GC_OBJ_LIMIT || gc_bytes_since_gc >= GC_BYTE_LIMIT)) {
    ts_gc_collect();
  }
  GcHeader* h = (GcHeader*)malloc(sizeof(GcHeader) + size);
  if (!h) { fprintf(stderr, "out of memory\n"); exit(1); }
  h->next = gc_all;
  gc_all = h;
  h->kind = (unsigned char)kind;
  h->mark = 0;
  void* p = (char*)h + sizeof(GcHeader);
  gc_table_add(p);
  gc_objects_since_gc++;
  gc_bytes_since_gc += size + sizeof(GcHeader);
  return p;
}

static Val* mkval(VType t) {
  Val* v = (Val*)gc_alloc(sizeof(Val), GC_KIND_VAL);
  memset(v, 0, sizeof(Val));
  v->type = t;
  return v;
}

Val* mknum(double n) { Val* v = mkval(V_NUM); v->u.n = n; return v; }
static Val* mkbool(int b) { return b ? VTRUE : VFALSE; }
Val* mkstr(const char* s) {
  char* copy = (char*)strdup(s);
  Val* v = mkval(V_STR);
  v->u.s = copy;
  gc_charge(strlen(copy) + 1);
  return v;
}
Val* mksym(const char* s) {
  char* copy = (char*)strdup(s);
  Val* v = mkval(V_SYM);
  v->u.s = copy;
  gc_charge(strlen(copy) + 1);
  return v;
}
Val* mkchar(int c) { Val* v = mkval(V_CHAR); v->u.ch = c; return v; }
Val* mkpair(Val* a, Val* b) { Val* v = mkval(V_PAIR); v->u.p.car = a; v->u.p.cdr = b; return v; }
Val* mkvec(int n) {
  Val* v = mkval(V_VEC);
  v->u.v.len = n;
  v->u.v.items = (Val**)calloc(n ? n : 1, sizeof(Val*));
  gc_charge((size_t)(n ? n : 1) * sizeof(Val*));
  for (int i = 0; i < n; i++) v->u.v.items[i] = VNIL;
  return v;
}
static Val* mkproc_prim(Val* (*fn)(Val*,Env*), const char* name) {
  char* copy = (char*)strdup(name);
  Val* v = mkval(V_PROC);
  v->u.proc.is_prim = 1;
  v->u.proc.is_macro = 0;
  v->u.proc.prim = fn;
  v->u.proc.name = copy;
  gc_charge(strlen(copy) + 1);
  return v;
}
static Val* mkproc_closure(Val* params, Val* body, Env* env) {
  Val* v = mkval(V_PROC);
  v->u.proc.is_prim = 0;
  v->u.proc.is_macro = 0;
  v->u.proc.params = params;
  v->u.proc.body = body;
  v->u.proc.env = env;
  return v;
}
/* Common Lisp 風マクロのクロージャを作る。body_forms は式のリスト。
   先頭の文字列は (複数の式が続く場合のみ) ドキュメント文字列として捨てる。 */
static Val* make_macro_closure(Val* name, Val* params, Val* body_forms, Env* env) {
  Val* forms = body_forms;
  if (forms && forms->type == V_PAIR && forms->u.p.car && forms->u.p.car->type == V_STR &&
      forms->u.p.cdr && forms->u.p.cdr->type == V_PAIR) {
    forms = forms->u.p.cdr;
  }
  Val* body;
  if (!forms || forms->type != V_PAIR) body = VVOID;
  else if (forms->u.p.cdr && forms->u.p.cdr->type == V_PAIR) body = mkpair(mksym("begin"), forms);
  else body = forms->u.p.car;
  Val* v = mkproc_closure(params, body, env);
  v->u.proc.is_macro = 1;
  if (name && name->type == V_SYM) {
    v->u.proc.name = strdup(name->u.s);
    gc_charge(strlen(name->u.s) + 1);
  }
  return v;
}

int is_nil(Val* v){ return v==VNIL || v==NULL; }
static int is_true(Val* v){ return !(v==VFALSE || v==VNIL || v==NULL); }

Env* make_env(Env* parent) {
  Env* e = (Env*)gc_alloc(sizeof(Env), GC_KIND_ENV);
  e->names=NULL; e->vals=NULL; e->n=0; e->cap=0; e->parent=parent;
  return e;
}
static void env_add(Env* e, const char* name, Val* val) {
  if (e->n == e->cap) {
    int nc = e->cap? e->cap*2 : 16;
    e->names = (char**)realloc(e->names, nc*sizeof(char*));
    e->vals = (Val**)realloc(e->vals, nc*sizeof(Val*));
    e->cap = nc;
    gc_charge((size_t)nc * (sizeof(char*) + sizeof(Val*)));
  }
  char* copy = (char*)strdup(name);
  e->names[e->n] = copy;
  e->vals[e->n] = val;
  e->n++;
  gc_charge(strlen(copy) + 1);
}
static Val* env_lookup(Env* e, const char* name) {
  for (Env* cur=e; cur; cur=cur->parent) {
    for (int i=0;i<cur->n;i++) {
      if (strcmp(cur->names[i], name)==0) return cur->vals[i];
    }
  }
  return NULL;
}
static int env_set(Env* e, const char* name, Val* val) {
  for (Env* cur=e; cur; cur=cur->parent) {
    for (int i=0;i<cur->n;i++) {
      if (strcmp(cur->names[i], name)==0) { cur->vals[i]=val; return 1; }
    }
  }
  return 0;
}

void ts_error(const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  fprintf(stderr, "Error: ");
  vfprintf(stderr, fmt, ap);
  fprintf(stderr, "\n");
  va_end(ap);
  if (ts_throwing) longjmp(ts_jmp, 1);
}

/* ---------- reader ---------- */
static int rd_peek(void) {
  int c = fgetc(ts_in);
  if (c != EOF) ungetc(c, ts_in);
  return c;
}
static void rd_skip_ws(void) {
  for (;;) {
    int c = rd_peek();
    if (c == EOF) break;
    if (isspace(c)) { fgetc(ts_in); continue; }
    if (c == ';') {
      int ch;
      do { ch = fgetc(ts_in); } while (ch != '\n' && ch != EOF);
      continue;
    }
    /* block comment #| ... |# */
    if (c == '#') {
      long save = FilePointSave();
      fgetc(ts_in);
      int c2 = rd_peek();
      if (c2 == '|') {
        fgetc(ts_in);
        int depth = 1;
        while (depth > 0) {
          int ch = fgetc(ts_in);
          if (ch == EOF) break;
          if (ch == '#') {
            int nx = rd_peek();
            if (nx == '|') { fgetc(ts_in); depth++; }
          } else if (ch == '|') {
            int nx = rd_peek();
            if (nx == '#') { fgetc(ts_in); depth--; }
          }
        }
        continue;
      } else {
        FilePointResume(save);
      }
    }
    break;
  }
}
static int is_delim(int c) {
  return c==EOF || isspace(c) || c=='(' || c==')' || c=='"' || c=='\'' || c=='`' || c==',' || c==';' || c=='[' || c==']' || c=='{' || c=='}';
}

static Val* read_expr(void);

static char* read_token_str(void) {
  /* read a maximal token into malloc'd string */
  rd_skip_ws();
  int c = rd_peek();
  if (c == EOF) { ts_error("unexpected EOF"); }
  /* handle single-char tokens */
  static char buf[4096];
  int i=0;
  if (c=='('||c==')'||c=='\''||c=='`'||c==',') {
    buf[i++] = (char)fgetc(ts_in);
    buf[i]='\0';
    char* r=(char*)strdup(buf);
    return r;
  }
  /* read until delim */
  while ((c=rd_peek())!=EOF && !is_delim(c)) {
    if (i < 4095) buf[i++] = (char)fgetc(ts_in);
    else { fgetc(ts_in); }
  }
  buf[i]='\0';
  if (i==0) {
    /* maybe a delimiter char as token */
    int ch = fgetc(ts_in);
    buf[0]=(char)ch; buf[1]='\0';
    return strdup(buf);
  }
  return (char*)strdup(buf);
}

static Val* read_string(void) {
  /* assume opening quote already? We'll call when peek is " */
  if (rd_peek() != '"') { ts_error("expected string"); }
  fgetc(ts_in); /* " */
  char buf[65536];
  int i=0;
  for (;;) {
    int c = fgetc(ts_in);
    if (c == EOF) { ts_error("unterminated string"); }
    if (c == '"') break;
    if (c == '\\') {
      int e = fgetc(ts_in);
      switch (e) {
        case 'n': c='\n'; break;
        case 't': c='\t'; break;
        case 'r': c='\r'; break;
        case '\\': c='\\'; break;
        case '"': c='"'; break;
        case '0': c='\0'; break;
        case 'x': {
          char hex[3]; hex[0]=fgetc(ts_in); hex[1]=fgetc(ts_in); hex[2]='\0';
          c = (int)strtol(hex,NULL,16);
          break;
        }
        default: c=e; break;
      }
    }
    if (i < 65535) buf[i++] = (char)c;
  }
  buf[i]='\0';
  return mkstr(buf);
}

static Val* read_char(void) {
  /* called after # */
  /* assume fgetc already consumed #? We'll handle in read_expr */
  return NULL;
}

static int parse_number_token(const char* tok, double* out) {
  char* end;
  /* support #x etc? tok may include */
  double v = strtod(tok, &end);
  if (end && *end == '\0' && tok[0]!='\0') { *out=v; return 1; }
  return 0;
}

static Val* read_list_tail(void) {
  rd_skip_ws();
  int c = rd_peek();
  if (c == ')') { fgetc(ts_in); return VNIL; }
  if (c == '.') {
    fgetc(ts_in);
    rd_skip_ws();
    Val* v = read_expr();
    rd_skip_ws();
    if (rd_peek() != ')') ts_error("expected ) after dot");
    fgetc(ts_in);
    return v;
  }
  Val* car = read_expr();
  Val* cdr = read_list_tail();
  return mkpair(car, cdr);
}

static Val* read_expr(void) {
  rd_skip_ws();
  int c = rd_peek();
  if (c == EOF) { ts_eof = 1; return NULL; }
  /* We'll manage EOF via ts_eof global */
  if (c == '(') {
    fgetc(ts_in);
    return read_list_tail();
  }
  if (c == ')') {
    ts_error("unexpected )");
    return VNIL;
  }
  if (c == '\'') {
    fgetc(ts_in);
    Val* e = read_expr();
    return mkpair(mksym("quote"), mkpair(e, VNIL));
  }
  if (c == '`') {
    fgetc(ts_in);
    Val* e = read_expr();
    return mkpair(mksym("quasiquote"), mkpair(e, VNIL));
  }
  if (c == ',') {
    fgetc(ts_in);
    int c2 = rd_peek();
    if (c2 == '@') {
      fgetc(ts_in);
      Val* e = read_expr();
      return mkpair(mksym("unquote-splicing"), mkpair(e, VNIL));
    }
    Val* e = read_expr();
    return mkpair(mksym("unquote"), mkpair(e, VNIL));
  }
  if (c == '"') {
    return read_string();
  }
  if (c == '#') {
    fgetc(ts_in);
    int c2 = rd_peek();
    if (c2 == 't' || c2 == 'T') { fgetc(ts_in); /* consume rest? */ 
      /* ensure not part of symbol */
      return VTRUE;
    }
    if (c2 == 'f' || c2 == 'F') { fgetc(ts_in); return VFALSE; }
    if (c2 == '(') {
      /* vector */
      fgetc(ts_in);
      /* read elements */
      /* simple: read until ) */
      /* build vector by counting */
      /* We'll read into temp list */
      Val* lst = read_list_tail(); /* but read_list_tail expects after ( consumed? yes we consumed ( */
      /* count */
      int n=0; for (Val* t=lst; !is_nil(t); t=t->u.p.cdr) n++;
      Val* vec = mkvec(n);
      int i=0; for (Val* t=lst; !is_nil(t); t=t->u.p.cdr, i++) vec->u.v.items[i]=t->u.p.car;
      return vec;
    }
    if (c2 == '\\') {
      fgetc(ts_in);
      /* read char token */
      /* peek */
      int pc = rd_peek();
      if (pc == 'x' || pc == 'X') {
        /* hex */
        fgetc(ts_in);
        char hx[5]; hx[0]=fgetc(ts_in); hx[1]=fgetc(ts_in); hx[2]='\0';
        /* if more? assume 2 digits */
        int v = (int)strtol(hx,NULL,16);
        /* consume optional extra? */
        return mkchar(v);
      }
      /* read a token or single char */
      if (isspace(pc) || pc==EOF) {
        /* shouldn't happen */
      }
      /* read name or char */
      char buf[256]; int bi=0;
      /* if next is delimiter? read one char */
      if (is_delim(pc)) {
        int ch = fgetc(ts_in);
        return mkchar(ch);
      }
      while (!is_delim(rd_peek())) {
        int ch = fgetc(ts_in);
        if (bi<255) buf[bi++] = (char)ch;
      }
      buf[bi]='\0';
      if (strcmp(buf,"space")==0) return mkchar(' ');
      if (strcmp(buf,"newline")==0) return mkchar('\n');
      if (strcmp(buf,"tab")==0) return mkchar('\t');
      if (strcmp(buf,"return")==0) return mkchar('\r');
      if (bi==1) return mkchar(buf[0]);
      /* maybe #\x?? already handled */
      return mkchar(buf[0]);
    }
    /* # followed by something else: try read symbol token */
    /* consume one char and make symbol? */
    char buf[256]; buf[0]='#'; buf[1]='\0';
    /* fallback: read token */
    /* just read token */
    char* tok = read_token_str();
    /* if token starts with # */
    /* try number? */
    /* make symbol */
    Val* r = mksym(tok);
    free(tok);
    return r;
  }
  /* number or symbol */
  /* read token */
  /* But if c is sign and next not digit, symbol */
  char* tok = read_token_str();
  /* EOF handling: read_token_str may return? */
  if (tok == NULL) {
    return NULL;
  }
  /* detect EOF global */
  /* check if empty */
  if (tok[0]=='\0') {
    free(tok);
    return NULL;
  }
  /* number? */
  /* handle #x etc not here */
  double num;
  /* if token begins with #? already */
  char* endp;
  /* try parse with strtod, but token may have trailing letters */
  /* We'll attempt: if first char digit/sign/dot */
  int maybe_num = (isdigit(tok[0]) || tok[0]=='+' || tok[0]=='-' || tok[0]=='.');
  /* but symbol like + should not be number */
  if (maybe_num && strlen(tok)>1) {
    /* ensure not just sign */
    /* try */
    num = strtod(tok, &endp);
    if (endp && *endp=='\0') {
      Val* r = mknum(num);
      free(tok);
      return r;
    }
  }
  if (strcmp(tok,"+")!=0 && strcmp(tok,"-")!=0 && maybe_num && strlen(tok)==1 && isdigit(tok[0])) {
    num = strtod(tok,&endp);
    if (*endp=='\0') { Val* r=mknum(num); free(tok); return r; }
  }
  /* symbol */
  Val* r = mksym(tok);
  free(tok);
  return r;
}

/* ---------- evaluation ---------- */
Val* ts_eval(Val* expr, Env* env);
static Val* ts_apply(Val* proc, Val* args, Env* env);
static Val* qq_eval(Val* x, int depth, Env* env);
static Val* prim_apply(Val* args, Env* env);
static Val* prim_eval(Val* args, Env* env);
static Val* prim_force(Val* args, Env* env);
static Val* apply_build_arglist(Val* rest, Env* env);

/* ---------- Common Lisp 風マクロ ---------- */

static void cl_bind_lambda_list(Env* env, Val* ll, Val* args, Val* whole);
static void cl_bind_pattern(Env* env, Val* pattern, Val* value);

/* パターン (シンボルまたは分割代入リスト) に value を束縛する。 */
static void cl_bind_pattern(Env* env, Val* pattern, Val* value) {
  if (pattern && pattern->type == V_SYM) {
    env_add(env, pattern->u.s, value ? value : VNIL);
    return;
  }
  if (!pattern || pattern->type == V_NIL) return;
  if (pattern->type == V_PAIR) {
    cl_bind_lambda_list(env, pattern, value, value);
    return;
  }
  ts_error("macro: invalid parameter");
}

/* キーワード引数の並び (k v k v ...) から keyname を探す。 */
static int cl_find_key(Val* key_args, const char* keyname, Val** out) {
  Val* t = key_args;
  while (t && t->type == V_PAIR) {
    Val* k = t->u.p.car;
    Val* rest = t->u.p.cdr;
    if (!rest || rest->type != V_PAIR) {
      ts_error("macro: odd number of keyword arguments");
      return 0;
    }
    if (k && k->type == V_SYM && strcmp(k->u.s, keyname) == 0) {
      *out = rest->u.p.car;
      return 1;
    }
    t = rest->u.p.cdr;
  }
  return 0;
}

/* (var) / (var init) / (var init supplied-p) 形式を分解する。 */
static void cl_parse_opt_spec(Val* item, Val** var, Val** init, Val** supplied) {
  *var = item; *init = VNIL; *supplied = NULL;
  if (item && item->type == V_PAIR) {
    *var = item->u.p.car;
    Val* r = item->u.p.cdr;
    if (r && r->type == V_PAIR) {
      *init = r->u.p.car;
      Val* r2 = r->u.p.cdr;
      if (r2 && r2->type == V_PAIR) *supplied = r2->u.p.car;
    }
  }
}

/* &key の 1 指定を処理する。*/
static void cl_bind_key_spec(Env* env, Val* item, Val* key_args) {
  Val* var = item; Val* init = VNIL; Val* supplied_var = NULL;
  char keybuf[512];
  const char* keyname = NULL;
  if (item && item->type == V_SYM) {
    snprintf(keybuf, sizeof keybuf, ":%s", item->u.s);
    keyname = keybuf;
  } else if (item && item->type == V_PAIR) {
    Val* varspec = item->u.p.car;
    Val* r = item->u.p.cdr;
    if (r && r->type == V_PAIR) { init = r->u.p.car; r = r->u.p.cdr; }
    if (r && r->type == V_PAIR) { supplied_var = r->u.p.car; }
    if (varspec && varspec->type == V_SYM) {
      var = varspec;
      snprintf(keybuf, sizeof keybuf, ":%s", varspec->u.s);
      keyname = keybuf;
    } else if (varspec && varspec->type == V_PAIR &&
               varspec->u.p.car && varspec->u.p.car->type == V_SYM &&
               varspec->u.p.cdr && varspec->u.p.cdr->type == V_PAIR) {
      keyname = varspec->u.p.car->u.s;
      var = varspec->u.p.cdr->u.p.car;
    }
  }
  if (!keyname) { ts_error("macro: invalid &key parameter"); return; }
  Val* value = NULL;
  int supplied = cl_find_key(key_args, keyname, &value);
  if (!supplied) value = ts_eval(init, env);
  cl_bind_pattern(env, var, value);
  if (supplied_var && supplied_var->type == V_SYM)
    env_add(env, supplied_var->u.s, supplied ? VTRUE : VFALSE);
}

/* 共通 Lisp のラムダリスト (&optional / &rest / &body / &key / &aux /
   &whole / &environment と分割代入) を args に束縛する。 */
static void cl_bind_lambda_list(Env* env, Val* ll, Val* args, Val* whole) {
  Val* p = ll;
  Val* a = args;
  Val* key_args = NULL;
  int mode = 0; /* 0=req, 1=opt, 2=rest, 3=key, 4=aux */
  while (p && p->type == V_PAIR) {
    Val* item = p->u.p.car;
    p = p->u.p.cdr;
    if (item && item->type == V_SYM) {
      const char* s = item->u.s;
      if (strcmp(s, "&whole") == 0) {
        if (!p || p->type != V_PAIR) { ts_error("macro: &whole needs a variable"); return; }
        Val* v = p->u.p.car; p = p->u.p.cdr;
        cl_bind_pattern(env, v, whole);
        continue;
      }
      if (strcmp(s, "&environment") == 0) {
        if (!p || p->type != V_PAIR) { ts_error("macro: &environment needs a variable"); return; }
        Val* v = p->u.p.car; p = p->u.p.cdr;
        if (v && v->type == V_SYM) env_add(env, v->u.s, VNIL);
        continue;
      }
      if (strcmp(s, "&optional") == 0) { mode = 1; continue; }
      if (strcmp(s, "&rest") == 0 || strcmp(s, "&body") == 0) {
        if (!p || p->type != V_PAIR) { ts_error("macro: &rest needs a variable"); return; }
        Val* v = p->u.p.car; p = p->u.p.cdr;
        cl_bind_pattern(env, v, a ? a : VNIL);
        key_args = a; /* &key 併用時にも同じ残りを使う */
        a = VNIL;
        mode = 2;
        continue;
      }
      if (strcmp(s, "&key") == 0) {
        if (key_args == NULL) key_args = a;
        a = VNIL;
        mode = 3;
        continue;
      }
      if (strcmp(s, "&allow-other-keys") == 0) { continue; }
      if (strcmp(s, "&aux") == 0) { mode = 4; continue; }
    }
    switch (mode) {
      case 0:
        if (!a || a->type != V_PAIR) { ts_error("macro: too few arguments"); return; }
        cl_bind_pattern(env, item, a->u.p.car);
        a = a->u.p.cdr;
        break;
      case 1: {
        int supplied = (a && a->type == V_PAIR);
        Val *var, *init, *sup;
        cl_parse_opt_spec(item, &var, &init, &sup);
        Val* value;
        if (supplied) { value = a->u.p.car; a = a->u.p.cdr; }
        else value = ts_eval(init, env);
        cl_bind_pattern(env, var, value);
        if (sup && sup->type == V_SYM) env_add(env, sup->u.s, supplied ? VTRUE : VFALSE);
        break;
      }
      case 2:
        ts_error("macro: unexpected parameter after &rest");
        return;
      case 3:
        cl_bind_key_spec(env, item, key_args ? key_args : VNIL);
        break;
      case 4: {
        Val *var, *init, *sup;
        cl_parse_opt_spec(item, &var, &init, &sup);
        (void)sup;
        cl_bind_pattern(env, var, ts_eval(init, env));
        break;
      }
    }
  }
  if (p && p->type == V_SYM) {
    /* (a . rest) 形式 */
    if (mode != 3) {
      cl_bind_pattern(env, p, a ? a : VNIL);
      a = VNIL;
    }
  } else if (p && p->type != V_NIL) {
    ts_error("macro: invalid parameter list");
    return;
  }
  if (mode != 3 && a && a->type == V_PAIR) {
    ts_error("macro: too many arguments");
  }
}

/* マクロを呼び出しフォーム form に適用し、展開結果を返す。
   引数は評価せず、マクロ定義時の環境を親とする環境で本体を評価する。 */
static Val* macro_apply(Val* macro, Val* form, Env* env) {
  (void)env;
  Val* args = (form && form->type == V_PAIR) ? form->u.p.cdr : VNIL;
  Env* menv = make_env(macro->u.proc.env);
  cl_bind_lambda_list(menv, macro->u.proc.params, args, form);
  return ts_eval(macro->u.proc.body, menv);
}

/* 1 段だけマクロ展開する。マクロ呼び出しでなければ form をそのまま返す。 */
static Val* macroexpand_1_form(Val* form, Env* env) {
  if (form && form->type == V_PAIR && form->u.p.car && form->u.p.car->type == V_SYM) {
    Val* mv = env_lookup(env, form->u.p.car->u.s);
    if (mv && mv->type == V_PROC && mv->u.proc.is_macro) {
      return macro_apply(mv, form, env);
    }
  }
  return form;
}

/* 先頭がマクロでなくなるまで繰り返し展開する。 */
static Val* macroexpand_form(Val* form, Env* env) {
  for (;;) {
    if (!(form && form->type == V_PAIR && form->u.p.car && form->u.p.car->type == V_SYM)) return form;
    Val* mv = env_lookup(env, form->u.p.car->u.s);
    if (!(mv && mv->type == V_PROC && mv->u.proc.is_macro)) return form;
    form = macro_apply(mv, form, env);
    if (!form) return VNIL;
  }
}

static Val* eval_list(Val* lst, Env* env) {
  if (is_nil(lst)) return VNIL;
  return mkpair(ts_eval(lst->u.p.car, env), eval_list(lst->u.p.cdr, env));
}

/* Evaluate every expression in list except the last, and return the last
   expression through *out so the caller can continue it in tail position.
   Returns 0 when the list is empty. */
static int ts_eval_seq_tail(Val* list, Env* env, Val** out) {
  if (!list || list->type != V_PAIR) return 0;
  while (list->type == V_PAIR && list->u.p.cdr && list->u.p.cdr->type == V_PAIR) {
    ts_eval(list->u.p.car, env);
    list = list->u.p.cdr;
  }
  if (list && list->type == V_PAIR) { *out = list->u.p.car; return 1; }
  return 0;
}

static void bind_params(Env* env, Val* params, Val* args) {
  /* params may be list or dotted */
  Val* p = params;
  Val* a = args;
  /* handle improper params */
  /* iterate while p is pair */
  while (p && p->type == V_PAIR) {
    /* if cdr is symbol (rest param) */
    if (p->u.p.cdr && p->u.p.cdr->type == V_SYM) {
      /* rest */
      env_add(env, p->u.p.car->u.s, a ? a : VNIL);
      return;
    }
    if (is_nil(a)) { ts_error("too few arguments"); return; }
    env_add(env, p->u.p.car->u.s, a->u.p.car);
    p = p->u.p.cdr;
    a = a->u.p.cdr;
  }
  if (p && p->type == V_SYM) {
    /* rest param only */
    env_add(env, p->u.s, a ? a : VNIL);
    return;
  }
  if (!is_nil(p)) {
    ts_error("invalid parameter list");
  }
  if (!is_nil(a)) {
    ts_error("too many arguments");
  }
}

/* Preserve the original `or` behavior: when all expressions were false,
   the old evaluator returned #f instead of a final nil value. */
static Val* ts_eval_ret(Val* v, int normalize_false) {
  if (normalize_false && (v == VNIL || v == NULL)) return VFALSE;
  return v;
}

Val* ts_eval(Val* expr, Env* env) {
  Val* proc = NULL;
  Val* aargs = VNIL;
  int do_apply = 0;
  int normalize_false = 0;

  for (;;) {
    /* Tail-call state: apply proc to already evaluated aargs and continue
       evaluating the closure body in this same C frame. */
    if (do_apply) {
      do_apply = 0;
      if (!proc || proc->type != V_PROC) {
        ts_error("not a procedure");
        return ts_eval_ret(VVOID, normalize_false);
      }
      if (proc->u.proc.is_prim) {
        if (proc->u.proc.prim == prim_apply) {
          if (!aargs || aargs->type != V_PAIR) return ts_eval_ret(prim_apply(aargs, env), normalize_false);
          Val* target = ts_eval(aargs->u.p.car, env);
          Val* arglist = apply_build_arglist(aargs->u.p.cdr, env);
          proc = target;
          aargs = arglist;
          do_apply = 1;
          continue;
        }
        if (proc->u.proc.prim == prim_eval) {
          if (aargs && aargs->type == V_PAIR) {
            expr = aargs->u.p.car;
            continue;
          }
          return ts_eval_ret(prim_eval(aargs, env), normalize_false);
        }
        if (proc->u.proc.prim == prim_force) {
          if (aargs && aargs->type == V_PAIR) {
            Val* p = aargs->u.p.car;
            if (p && p->type == V_PROC) {
              proc = p;
              aargs = VNIL;
              do_apply = 1;
              continue;
            }
            return ts_eval_ret(p, normalize_false);
          }
          return ts_eval_ret(prim_force(aargs, env), normalize_false);
        }
        return ts_eval_ret(proc->u.proc.prim(aargs, env), normalize_false);
      }
      Env* newenv = make_env(proc->u.proc.env);
      bind_params(newenv, proc->u.proc.params, aargs);
      expr = proc->u.proc.body;
      env = newenv;
      continue;
    }

    if (!expr) return ts_eval_ret(VVOID, normalize_false);
    if (expr->type == V_NIL || expr->type == V_BOOL || expr->type == V_NUM ||
        expr->type == V_STR || expr->type == V_CHAR || expr->type == V_VEC || expr->type == V_EOF ||
        expr->type == V_PROC || expr->type == V_PORT) {
      return ts_eval_ret(expr, normalize_false);
    }
    if (expr->type == V_SYM) {
      Val* v = env_lookup(env, expr->u.s);
      if (!v) { ts_error("unbound variable: %s", expr->u.s); return ts_eval_ret(VVOID, normalize_false); }
      return ts_eval_ret(v, normalize_false);
    }
    if (expr->type != V_PAIR) {
      ts_error("cannot evaluate object");
      return ts_eval_ret(VVOID, normalize_false);
    }
    Val* op = expr->u.p.car;
    Val* args = expr->u.p.cdr;

    /* special forms */
    if (op->type == V_SYM) {
      const char* name = op->u.s;
      if (strcmp(name, "defmacro") == 0 || strcmp(name, "define-macro") == 0) {
        /* (defmacro name lambda-list body...) または
           (define-macro (name . lambda-list) body...)
           マクロは展開時に未評価の引数を受け取り、展開結果の式を返す。 */
        if (is_nil(args) || args->type != V_PAIR) { ts_error("defmacro: bad syntax"); return ts_eval_ret(VVOID, normalize_false); }
        Val* target = args->u.p.car;
        Val* rest = args->u.p.cdr;
        Val* mname = NULL;
        Val* ll = VNIL;
        Val* body_forms = VNIL;
        if (target->type == V_PAIR) {
          /* (define-macro (name params...) body...) */
          mname = target->u.p.car;
          ll = target->u.p.cdr;
          body_forms = rest;
        } else {
          if (is_nil(rest) || rest->type != V_PAIR) { ts_error("defmacro: missing lambda list"); return ts_eval_ret(VVOID, normalize_false); }
          mname = target;
          ll = rest->u.p.car;
          body_forms = rest->u.p.cdr;
        }
        if (!mname || mname->type != V_SYM) { ts_error("defmacro: name expected"); return ts_eval_ret(VVOID, normalize_false); }
        if (!is_nil(ll) && ll->type != V_PAIR && ll->type != V_SYM) { ts_error("defmacro: bad lambda list"); return ts_eval_ret(VVOID, normalize_false); }
        Val* macro = make_macro_closure(mname, ll, body_forms, env);
        if (!env_set(env, mname->u.s, macro)) env_add(env, mname->u.s, macro);
        return ts_eval_ret(VVOID, normalize_false);
      }
      if (strcmp(name, "macrolet") == 0) {
        /* (macrolet ((name lambda-list body...) ...) body...) */
        if (is_nil(args) || args->type != V_PAIR) { ts_error("macrolet: bad syntax"); return ts_eval_ret(VVOID, normalize_false); }
        Val* defs = args->u.p.car;
        Val* body = args->u.p.cdr;
        Env* menv = make_env(env);
        for (Val* t = defs; t && t->type == V_PAIR; t = t->u.p.cdr) {
          Val* d = t->u.p.car;
          if (d->type != V_PAIR) { ts_error("macrolet: bad definition"); return ts_eval_ret(VVOID, normalize_false); }
          Val* dmname = d->u.p.car;
          Val* drest = d->u.p.cdr;
          if (!dmname || dmname->type != V_SYM || is_nil(drest) || drest->type != V_PAIR) {
            ts_error("macrolet: bad definition");
            return ts_eval_ret(VVOID, normalize_false);
          }
          Val* dll = drest->u.p.car;
          Val* dbody = drest->u.p.cdr;
          Val* macro = make_macro_closure(dmname, dll, dbody, menv);
          env_add(menv, dmname->u.s, macro);
        }
        if (ts_eval_seq_tail(body, menv, &expr)) { env = menv; continue; }
        return ts_eval_ret(VVOID, normalize_false);
      }
      if (strcmp(name, "quote") == 0) {
        if (is_nil(args) || args->type != V_PAIR) ts_error("quote: bad syntax");
        return ts_eval_ret(args->u.p.car, normalize_false);
      }
      if (strcmp(name, "quasiquote") == 0) {
        if (is_nil(args) || args->type != V_PAIR) ts_error("quasiquote: bad syntax");
        return ts_eval_ret(qq_eval(args->u.p.car, 1, env), normalize_false);
      }
      if (strcmp(name, "unquote") == 0) {
        if (is_nil(args) || args->type != V_PAIR) ts_error("unquote: bad syntax");
        expr = args->u.p.car;
        continue;
      }
      if (strcmp(name, "unquote-splicing") == 0) {
        if (is_nil(args) || args->type != V_PAIR) ts_error("unquote-splicing: bad syntax");
        expr = args->u.p.car;
        continue;
      }
      if (strcmp(name, "if") == 0) {
        /* (if test then [else]) */
        if (is_nil(args) || args->type != V_PAIR) ts_error("if: bad syntax");
        Val* test = ts_eval(args->u.p.car, env);
        Val* rest = args->u.p.cdr;
        if (is_true(test)) {
          if (is_nil(rest) || rest->type != V_PAIR) ts_error("if: missing consequent");
          expr = rest->u.p.car;
          continue;
        } else {
          /* else */
          if (is_nil(rest) || rest->type != V_PAIR) ts_error("if: missing consequent");
          Val* elsepart = rest->u.p.cdr;
          if (is_nil(elsepart)) return ts_eval_ret(VVOID, normalize_false); /* no else? return void? scheme unspecified; void */
          if (elsepart->type != V_PAIR) ts_error("if: bad else");
          expr = elsepart->u.p.car;
          continue;
        }
      }
      if (strcmp(name, "define") == 0) {
        if (is_nil(args) || args->type != V_PAIR) ts_error("define: bad syntax");
        Val* target = args->u.p.car;
        Val* rest = args->u.p.cdr;
        if (target->type == V_SYM) {
          if (is_nil(rest) || rest->type != V_PAIR) ts_error("define: missing value");
          Val* val = ts_eval(rest->u.p.car, env);
          if (!env_set(env, target->u.s, val)) {
            /* define in current env top frame? env is current; add to first frame */
            /* We need add to env's own frame. make_env? We'll add binding to env directly. */
            env_add(env, target->u.s, val);
          }
          return ts_eval_ret(VVOID, normalize_false);
        } else if (target->type == V_PAIR) {
          /* (define (f params...) body...) */
          char* fname = target->u.p.car->u.s;
          Val* params = target->u.p.cdr;
          /* body is rest */
          Val* body;
          if (is_nil(rest)) body = VVOID;
          else if (rest->u.p.cdr && rest->u.p.cdr->type == V_PAIR) body = mkpair(mksym("begin"), rest);
          else body = rest->u.p.car;
          Val* closure = mkproc_closure(params, body, env);
          if (!env_set(env, fname, closure)) {
            env_add(env, fname, closure);
          }
          return ts_eval_ret(VVOID, normalize_false);
        } else {
          ts_error("define: bad target");
          return ts_eval_ret(VVOID, normalize_false);
        }
      }
      if (strcmp(name, "set!") == 0) {
        if (is_nil(args) || args->type != V_PAIR) ts_error("set!: bad syntax");
        Val* var = args->u.p.car;
        if (var->type != V_SYM) ts_error("set!: variable expected");
        Val* rest = args->u.p.cdr;
        if (is_nil(rest) || rest->type != V_PAIR) ts_error("set!: missing value");
        Val* val = ts_eval(rest->u.p.car, env);
        if (!env_set(env, var->u.s, val)) {
          ts_error("set!: unbound variable %s", var->u.s);
        }
        return ts_eval_ret(VVOID, normalize_false);
      }
      if (strcmp(name, "lambda") == 0) {
        if (is_nil(args) || args->type != V_PAIR) ts_error("lambda: bad syntax");
        Val* params = args->u.p.car;
        Val* bodyrest = args->u.p.cdr;
        Val* body;
        if (is_nil(bodyrest)) body = VVOID;
        else if (bodyrest->u.p.cdr && bodyrest->u.p.cdr->type == V_PAIR) body = mkpair(mksym("begin"), bodyrest);
        else body = bodyrest->u.p.car;
        return ts_eval_ret(mkproc_closure(params, body, env), normalize_false);
      }
      if (strcmp(name, "begin") == 0) {
        if (ts_eval_seq_tail(args, env, &expr)) continue;
        return ts_eval_ret(VVOID, normalize_false);
      }
      if (strcmp(name, "let") == 0) {
        /* (let ((v e) ...) body...) or (let name ((v e)...) body...) */
        if (is_nil(args) || args->type != V_PAIR) ts_error("let: bad syntax");
        Val* bindings = args->u.p.car;
        Val* body = args->u.p.cdr;
        /* named let? */
        if (bindings->type == V_SYM) {
          /* named let: (let name bindings body...) */
          char* lname = bindings->u.s;
          Val* bnds = args->u.p.cdr->u.p.car;
          Val* bdy = args->u.p.cdr->u.p.cdr;
          /* create closure recursively */
          /* Build lambda params from bnds */
          /* collect var names */
          /* build reversed then reverse */
          Val* rev = VNIL;
          for (Val* t=bnds; t && t->type==V_PAIR; t=t->u.p.cdr) {
            Val* b = t->u.p.car;
            rev = mkpair(b->u.p.car, rev);
          }
          /* reverse rev */
          Val* params = VNIL;
          for (Val* t=rev; t && t->type==V_PAIR; t=t->u.p.cdr) {
            params = mkpair(t->u.p.car, params);
          }
          Val* bodyexpr;
          if (is_nil(bdy)) bodyexpr = VVOID;
          else if (bdy->u.p.cdr && bdy->u.p.cdr->type == V_PAIR) bodyexpr = mkpair(mksym("begin"), bdy);
          else bodyexpr = bdy->u.p.car;
          Val* closure = mkproc_closure(params, bodyexpr, env);
          env_add(env, lname, closure);
          /* now evaluate bindings and call */
          /* create new env */
          Env* newenv = make_env(env);
          for (Val* t=bnds; t && t->type==V_PAIR; t=t->u.p.cdr) {
            Val* b = t->u.p.car;
            char* vname = b->u.p.car->u.s;
            Val* val = ts_eval(b->u.p.cdr->u.p.car, env);
            env_add(newenv, vname, val);
          }
          /* evaluate body in newenv; last expression is in tail position */
          if (ts_eval_seq_tail(bdy, newenv, &expr)) { env = newenv; continue; }
          return ts_eval_ret(VVOID, normalize_false);
        }
        /* normal let */
        Env* newenv = make_env(env);
        for (Val* t=bindings; t && t->type==V_PAIR; t=t->u.p.cdr) {
          Val* b = t->u.p.car;
          if (b->type != V_PAIR) ts_error("let: bad binding");
          char* vname = b->u.p.car->u.s;
          Val* val = ts_eval(b->u.p.cdr->u.p.car, env);
          env_add(newenv, vname, val);
        }
        if (ts_eval_seq_tail(body, newenv, &expr)) { env = newenv; continue; }
        return ts_eval_ret(VVOID, normalize_false);
      }
      if (strcmp(name, "let*") == 0) {
        if (is_nil(args) || args->type != V_PAIR) ts_error("let*: bad syntax");
        Val* bindings = args->u.p.car;
        Val* body = args->u.p.cdr;
        Env* newenv = make_env(env);
        for (Val* t=bindings; t && t->type==V_PAIR; t=t->u.p.cdr) {
          Val* b = t->u.p.car;
          char* vname = b->u.p.car->u.s;
          Val* val = ts_eval(b->u.p.cdr->u.p.car, newenv);
          env_add(newenv, vname, val);
        }
        if (ts_eval_seq_tail(body, newenv, &expr)) { env = newenv; continue; }
        return ts_eval_ret(VVOID, normalize_false);
      }
      if (strcmp(name, "letrec") == 0) {
        /* treat like let* but eval in same env sequentially */
        if (is_nil(args) || args->type != V_PAIR) ts_error("letrec: bad syntax");
        Val* bindings = args->u.p.car;
        Val* body = args->u.p.cdr;
        Env* newenv = make_env(env);
        /* first add placeholders */
        for (Val* t=bindings; t && t->type==V_PAIR; t=t->u.p.cdr) {
          Val* b = t->u.p.car;
          env_add(newenv, b->u.p.car->u.s, VVOID);
        }
        for (Val* t=bindings; t && t->type==V_PAIR; t=t->u.p.cdr) {
          Val* b = t->u.p.car;
          char* vname = b->u.p.car->u.s;
          Val* val = ts_eval(b->u.p.cdr->u.p.car, newenv);
          /* set */
          for (int i=0;i<newenv->n;i++) if (strcmp(newenv->names[i],vname)==0) newenv->vals[i]=val;
        }
        if (ts_eval_seq_tail(body, newenv, &expr)) { env = newenv; continue; }
        return ts_eval_ret(VVOID, normalize_false);
      }
      if (strcmp(name, "cond") == 0) {
        Val* t = args;
        int cond_done = 0;
        while (t && t->type == V_PAIR) {
          Val* clause = t->u.p.car;
          if (clause->type != V_PAIR) ts_error("cond: bad clause");
          Val* test = clause->u.p.car;
          if (test->type==V_SYM && strcmp(test->u.s,"else")==0) {
            /* else clause */
            Val* cbody = clause->u.p.cdr;
            if (ts_eval_seq_tail(cbody, env, &expr)) cond_done = 1;
            else return ts_eval_ret(VVOID, normalize_false);
            break;
          }
          Val* tv = ts_eval(test, env);
          if (is_true(tv)) {
            Val* cbody = clause->u.p.cdr;
            if (is_nil(cbody)) return ts_eval_ret(tv, normalize_false);
            /* support => */
            if (cbody->type==V_PAIR && cbody->u.p.car && cbody->u.p.car->type==V_SYM && strcmp(cbody->u.p.car->u.s,"=>")==0) {
              proc = ts_eval(cbody->u.p.cdr->u.p.car, env);
              aargs = mkpair(tv, VNIL);
              do_apply = 1;
              cond_done = 1;
              break;
            }
            if (ts_eval_seq_tail(cbody, env, &expr)) cond_done = 1;
            else return ts_eval_ret(VVOID, normalize_false);
            break;
          }
          t = t->u.p.cdr;
        }
        if (cond_done) continue;
        return ts_eval_ret(VVOID, normalize_false);
      }
      if (strcmp(name, "and") == 0) {
        if (is_nil(args)) return ts_eval_ret(VTRUE, normalize_false);
        Val* t = args;
        int tail_ready = 0;
        while (t && t->type == V_PAIR) {
          if (t->u.p.cdr && t->u.p.cdr->type == V_PAIR) {
            Val* res = ts_eval(t->u.p.car, env);
            if (!is_true(res)) return ts_eval_ret(res, normalize_false);
            t = t->u.p.cdr;
          } else {
            expr = t->u.p.car;
            tail_ready = 1;
            break;
          }
        }
        if (tail_ready) continue;
        return ts_eval_ret(VTRUE, normalize_false);
      }
      if (strcmp(name, "or") == 0) {
        if (is_nil(args)) return ts_eval_ret(VFALSE, normalize_false);
        Val* t = args;
        int tail_ready = 0;
        while (t && t->type == V_PAIR) {
          if (t->u.p.cdr && t->u.p.cdr->type == V_PAIR) {
            Val* res = ts_eval(t->u.p.car, env);
            if (is_true(res)) return ts_eval_ret(res, normalize_false);
            t = t->u.p.cdr;
          } else {
            expr = t->u.p.car;
            tail_ready = 1;
            break;
          }
        }
        if (tail_ready) { normalize_false = 1; continue; }
        return ts_eval_ret(VFALSE, normalize_false);
      }
      if (strcmp(name, "when") == 0) {
        if (is_nil(args) || args->type!=V_PAIR) ts_error("when: bad syntax");
        Val* test = ts_eval(args->u.p.car, env);
        if (is_true(test)) {
          if (ts_eval_seq_tail(args->u.p.cdr, env, &expr)) continue;
        }
        return ts_eval_ret(VVOID, normalize_false);
      }
      if (strcmp(name, "unless") == 0) {
        if (is_nil(args) || args->type!=V_PAIR) ts_error("unless: bad syntax");
        Val* test = ts_eval(args->u.p.car, env);
        if (!is_true(test)) {
          if (ts_eval_seq_tail(args->u.p.cdr, env, &expr)) continue;
        }
        return ts_eval_ret(VVOID, normalize_false);
      }
      if (strcmp(name, "case") == 0) {
        /* (case key ((a b) ...) (else ...)) */
        if (is_nil(args) || args->type!=V_PAIR) ts_error("case: bad syntax");
        Val* key = ts_eval(args->u.p.car, env);
        Val* t = args->u.p.cdr;
        int case_done = 0;
        while (t && t->type == V_PAIR) {
          Val* clause = t->u.p.car;
          if (clause->type != V_PAIR) ts_error("case: bad clause");
          Val* datums = clause->u.p.car;
          Val* cbody = clause->u.p.cdr;
          int match = 0;
          if (datums->type == V_SYM && strcmp(datums->u.s, "else")==0) match = 1;
          else {
            /* datums should be list */
            Val* dlist = datums;
            if (dlist->type != V_PAIR) dlist = mkpair(dlist, VNIL);
            for (Val* d=dlist; d && d->type==V_PAIR; d=d->u.p.cdr) {
              /* compare values: use equal for symbols/numbers */
              Val* dv = d->u.p.car;
              /* simple equality */
              int eq=0;
              if (key->type==V_SYM && dv->type==V_SYM && strcmp(key->u.s,dv->u.s)==0) eq=1;
              else if (key->type==V_NUM && dv->type==V_NUM && key->u.n==dv->u.n) eq=1;
              else if (key->type==V_CHAR && dv->type==V_CHAR && key->u.ch==dv->u.ch) eq=1;
              else if (key->type==V_STR && dv->type==V_STR && strcmp(key->u.s,dv->u.s)==0) eq=1;
              else if (key==dv) eq=1;
              if (eq) { match=1; break; }
            }
          }
          if (match) {
            if (ts_eval_seq_tail(cbody, env, &expr)) case_done = 1;
            else return ts_eval_ret(VVOID, normalize_false);
            break;
          }
          t = t->u.p.cdr;
        }
        if (case_done) continue;
        return ts_eval_ret(VVOID, normalize_false);
      }
      if (strcmp(name, "delay") == 0) {
        /* promise: wrap as a thunk (lambda () args...) */
        Val* lam = mkpair(mksym("lambda"), mkpair(VNIL, args));
        expr = lam;
        continue;
      }
      if (strcmp(name, "do") == 0) {
        /* (do ((var init step) ...) (test result...) body...) */
        if (is_nil(args) || args->type!=V_PAIR) ts_error("do: bad syntax");
        Val* bindings = args->u.p.car;
        Val* clauses = args->u.p.cdr;
        if (clauses->type != V_PAIR) ts_error("do: bad syntax");
        Val* testclause = clauses->u.p.car;
        Val* body = clauses->u.p.cdr;
        Env* loopenv = make_env(env);
        /* init */
        for (Val* t=bindings; t && t->type==V_PAIR; t=t->u.p.cdr) {
          Val* b = t->u.p.car;
          char* vname = b->u.p.car->u.s;
          Val* init = ts_eval(b->u.p.cdr->u.p.car, env);
          env_add(loopenv, vname, init);
        }
        for (;;) {
          Val* test = ts_eval(testclause->u.p.car, loopenv);
          if (is_true(test)) {
            Val* rlist = testclause->u.p.cdr;
            if (ts_eval_seq_tail(rlist, loopenv, &expr)) env = loopenv;
            else return ts_eval_ret(VVOID, normalize_false);
            break;
          }
          /* body */
          for (Val* t=body; t && t->type==V_PAIR; t=t->u.p.cdr) ts_eval(t->u.p.car, loopenv);
          /* step */
          /* evaluate steps in old env? use loopenv */
          for (Val* t=bindings; t && t->type==V_PAIR; t=t->u.p.cdr) {
            Val* b = t->u.p.car;
            Val* stepexpr = (b->u.p.cdr->u.p.cdr && b->u.p.cdr->u.p.cdr->type==V_PAIR) ? b->u.p.cdr->u.p.cdr->u.p.car : b->u.p.car;
            /* if no step, var stays */
            char* vname = b->u.p.car->u.s;
            int hasstep = (b->u.p.cdr->u.p.cdr && b->u.p.cdr->u.p.cdr->type==V_PAIR);
            if (hasstep) {
              Val* nv = ts_eval(stepexpr, loopenv);
              env_set(loopenv, vname, nv);
            }
          }
        }
        continue;
      }
    }

    /* Common Lisp 風マクロ: 演算子がマクロなら引数を評価せずに展開し、
       展開結果を同じ末尾位置 (continue ループ) で評価する。 */
    if (op->type == V_SYM) {
      Val* mv = env_lookup(env, op->u.s);
      if (mv && mv->type == V_PROC && mv->u.proc.is_macro) {
        expr = macro_apply(mv, expr, env);
        continue;
      }
    }

    /* function application */
    proc = ts_eval(op, env);
    /* eval args */
    Val* cur = args;
    Val* rev = VNIL;
    while (cur && cur->type == V_PAIR) {
      Val* v = ts_eval(cur->u.p.car, env);
      rev = mkpair(v, rev);
      cur = cur->u.p.cdr;
    }
    /* reverse rev */
    Val* ae = VNIL;
    for (Val* t=rev; t && t->type==V_PAIR; t=t->u.p.cdr) {
      ae = mkpair(t->u.p.car, ae);
    }
    aargs = ae;
    do_apply = 1;
    continue;
  }
}

static Val* ts_apply(Val* proc, Val* args, Env* env) {
  if (!proc || proc->type != V_PROC) {
    ts_error("not a procedure");
    return VVOID;
  }
  if (proc->u.proc.is_prim) {
    return proc->u.proc.prim(args, env);
  }
  Env* newenv = make_env(proc->u.proc.env);
  bind_params(newenv, proc->u.proc.params, args);
  Val* body = proc->u.proc.body;
  if (body->type == V_PAIR && body->u.p.car && body->u.p.car->type==V_SYM && strcmp(body->u.p.car->u.s,"begin")==0) {
    Val* res = VVOID;
    for (Val* t=body->u.p.cdr; t && t->type==V_PAIR; t=t->u.p.cdr) res = ts_eval(t->u.p.car, newenv);
    return res;
  }
  return ts_eval(body, newenv);
}

/* ---------- primitives ---------- */
static Val* prim_add(Val* args, Env* env) {
  double sum=0; int any=0;
  /* if no args 0 */
  if (is_nil(args)) return mknum(0);
  for (Val* t=args; t && t->type==V_PAIR; t=t->u.p.cdr) {
    if (t->u.p.car->type != V_NUM) { ts_error("+ requires numbers"); return VVOID; }
    sum += t->u.p.car->u.n; any=1;
  }
  return mknum(sum);
}
static Val* prim_sub(Val* args, Env* env) {
  if (is_nil(args)) { ts_error("- requires at least 1 arg"); return VVOID; }
  if (args->u.p.cdr == VNIL || (args->u.p.cdr && args->u.p.cdr->type!=V_PAIR)) {
    /* single */
    return mknum(-args->u.p.car->u.n);
  }
  double v = args->u.p.car->u.n;
  for (Val* t=args->u.p.cdr; t && t->type==V_PAIR; t=t->u.p.cdr) v -= t->u.p.car->u.n;
  return mknum(v);
}
static Val* prim_mul(Val* args, Env* env) {
  double p=1;
  if (is_nil(args)) return mknum(1);
  for (Val* t=args; t && t->type==V_PAIR; t=t->u.p.cdr) {
    if (t->u.p.car->type != V_NUM) { ts_error("* requires numbers"); return VVOID; }
    p *= t->u.p.car->u.n;
  }
  return mknum(p);
}
static Val* prim_div(Val* args, Env* env) {
  if (is_nil(args)) { ts_error("/ requires at least 1 arg"); return VVOID; }
  if (args->u.p.cdr == VNIL) return mknum(1.0/args->u.p.car->u.n);
  double v = args->u.p.car->u.n;
  for (Val* t=args->u.p.cdr; t && t->type==V_PAIR; t=t->u.p.cdr) v /= t->u.p.car->u.n;
  return mknum(v);
}
static Val* prim_mod(Val* args, Env* env) {
  if (!args || args->type!=V_PAIR || !args->u.p.cdr || args->u.p.cdr->type!=V_PAIR) ts_error("modulo requires 2 args");
  int a=(int)args->u.p.car->u.n; int b=(int)args->u.p.cdr->u.p.car->u.n;
  return mknum((double)(a % b));
}
static Val* prim_remainder(Val* args, Env* env) { return prim_mod(args, env); }
static Val* prim_quotient(Val* args, Env* env) {
  if (!args || args->type!=V_PAIR || !args->u.p.cdr || args->u.p.cdr->type!=V_PAIR) ts_error("quotient requires 2 args");
  return mknum((double)((int)(args->u.p.car->u.n / args->u.p.cdr->u.p.car->u.n)));
}
static Val* prim_abs(Val* args, Env* env) { return mknum(fabs(args->u.p.car->u.n)); }
static Val* prim_min(Val* args, Env* env) {
  if (is_nil(args)) ts_error("min requires args");
  double m=args->u.p.car->u.n;
  for (Val* t=args->u.p.cdr; t && t->type==V_PAIR; t=t->u.p.cdr) if (t->u.p.car->u.n < m) m=t->u.p.car->u.n;
  return mknum(m);
}
static Val* prim_max(Val* args, Env* env) {
  if (is_nil(args)) ts_error("max requires args");
  double m=args->u.p.car->u.n;
  for (Val* t=args->u.p.cdr; t && t->type==V_PAIR; t=t->u.p.cdr) if (t->u.p.car->u.n > m) m=t->u.p.car->u.n;
  return mknum(m);
}
static Val* prim_floor(Val* args, Env* env) { return mknum(floor(args->u.p.car->u.n)); }
static Val* prim_ceiling(Val* args, Env* env) { return mknum(ceil(args->u.p.car->u.n)); }
static Val* prim_trunc(Val* args, Env* env) { return mknum(trunc(args->u.p.car->u.n)); }
static Val* prim_round(Val* args, Env* env) { return mknum(round(args->u.p.car->u.n)); }
static Val* prim_sqrt(Val* args, Env* env) { return mknum(sqrt(args->u.p.car->u.n)); }
static Val* prim_expt(Val* args, Env* env) { return mknum(pow(args->u.p.car->u.n, args->u.p.cdr->u.p.car->u.n)); }
static Val* prim_exp(Val* args, Env* env) { return mknum(exp(args->u.p.car->u.n)); }
static Val* prim_log(Val* args, Env* env) { return mknum(log(args->u.p.car->u.n)); }
static Val* prim_sin(Val* args, Env* env) { return mknum(sin(args->u.p.car->u.n)); }
static Val* prim_cos(Val* args, Env* env) { return mknum(cos(args->u.p.car->u.n)); }
static Val* prim_tan(Val* args, Env* env) { return mknum(tan(args->u.p.car->u.n)); }
static Val* prim_asin(Val* args, Env* env) { return mknum(asin(args->u.p.car->u.n)); }
static Val* prim_acos(Val* args, Env* env) { return mknum(acos(args->u.p.car->u.n)); }
static Val* prim_atan(Val* args, Env* env) {
  if (args->u.p.cdr && args->u.p.cdr->type==V_PAIR) return mknum(atan2(args->u.p.car->u.n, args->u.p.cdr->u.p.car->u.n));
  return mknum(atan(args->u.p.car->u.n));
}
static Val* prim_gcd(Val* args, Env* env) {
  /* gcd of numbers */
  long a = (long)args->u.p.car->u.n;
  long b = (args->u.p.cdr && args->u.p.cdr->type==V_PAIR) ? (long)args->u.p.cdr->u.p.car->u.n : 0;
  /* handle more than two? */
  /* simple two or one */
  if (a<0) a=-a; if (b<0) b=-b;
  while (b) { long t=b; b=a%b; a=t; }
  return mknum((double)a);
}
static Val* prim_lcm(Val* args, Env* env) {
  double a=args->u.p.car->u.n; double b=args->u.p.cdr->u.p.car->u.n;
  /* lcm */
  if (a==0||b==0) return mknum(0);
  /* use gcd */
  long ga=(long)a, gb=(long)b;
  if (ga<0) ga=-ga; if (gb<0) gb=-gb;
  long x=ga, y=gb;
  while (y){ long t=y; y=x%y; x=t; }
  long g=x;
  return mknum((double)((ga/g)*(double)gb));
}
/* Actually fix lcm product */

/* comparisons */
static int num_eq(Val* a, Val* b){ return a->type==V_NUM && b->type==V_NUM && a->u.n==b->u.n; }
static Val* prim_num_eq(Val* args, Env* env) {
  /* = */
  Val* first = args->u.p.car;
  for (Val* t=args->u.p.cdr; t && t->type==V_PAIR; t=t->u.p.cdr) {
    if (!num_eq(first, t->u.p.car)) return VFALSE;
  }
  return VTRUE;
}
static Val* prim_lt(Val* args, Env* env) {
  double prev = args->u.p.car->u.n;
  for (Val* t=args->u.p.cdr; t && t->type==V_PAIR; t=t->u.p.cdr) {
    if (!(prev < t->u.p.car->u.n)) return VFALSE;
    prev = t->u.p.car->u.n;
  }
  return VTRUE;
}
static Val* prim_gt(Val* args, Env* env) {
  double prev = args->u.p.car->u.n;
  for (Val* t=args->u.p.cdr; t && t->type==V_PAIR; t=t->u.p.cdr) {
    if (!(prev > t->u.p.car->u.n)) return VFALSE;
    prev = t->u.p.car->u.n;
  }
  return VTRUE;
}
static Val* prim_le(Val* args, Env* env) {
  double prev = args->u.p.car->u.n;
  for (Val* t=args->u.p.cdr; t && t->type==V_PAIR; t=t->u.p.cdr) {
    if (!(prev <= t->u.p.car->u.n)) return VFALSE;
    prev = t->u.p.car->u.n;
  }
  return VTRUE;
}
static Val* prim_ge(Val* args, Env* env) {
  double prev = args->u.p.car->u.n;
  for (Val* t=args->u.p.cdr; t && t->type==V_PAIR; t=t->u.p.cdr) {
    if (!(prev >= t->u.p.car->u.n)) return VFALSE;
    prev = t->u.p.car->u.n;
  }
  return VTRUE;
}
static Val* prim_zero(Val* args, Env* env) { return mkbool(args->u.p.car->u.n == 0); }
static Val* prim_pos(Val* args, Env* env) { return mkbool(args->u.p.car->u.n > 0); }
static Val* prim_neg(Val* args, Env* env) { return mkbool(args->u.p.car->u.n < 0); }
static Val* prim_not(Val* args, Env* env) { return mkbool(!is_true(args->u.p.car)); }
static Val* prim_odd(Val* args, Env* env) { return mkbool((long)args->u.p.car->u.n % 2 != 0); }
static Val* prim_even(Val* args, Env* env) { return mkbool((long)args->u.p.car->u.n % 2 == 0); }
static Val* prim_exact(Val* args, Env* env) { return VTRUE; } /* all numbers exact-ish */
static Val* prim_inexact(Val* args, Env* env) { return VFALSE; }

/* type predicates */
static Val* prim_is_null(Val* args, Env* env) { return mkbool(is_nil(args->u.p.car)); }
static Val* prim_is_pair(Val* args, Env* env) { return mkbool(args->u.p.car && args->u.p.car->type==V_PAIR); }
static Val* prim_is_list(Val* args, Env* env) {
  Val* v=args->u.p.car;
  /* check proper list */
  /* simple: follow cdr until nil or non-pair */
  Val* t=v;
  while (t && t->type==V_PAIR) t=t->u.p.cdr;
  return mkbool(t==VNIL || t==NULL);
}
static Val* prim_is_number(Val* args, Env* env) { return mkbool(args->u.p.car->type==V_NUM); }
static Val* prim_is_integer(Val* args, Env* env) { Val* v=args->u.p.car; return mkbool(v->type==V_NUM && v->u.n==floor(v->u.n)); }
static Val* prim_is_real(Val* args, Env* env) { return mkbool(args->u.p.car->type==V_NUM); }
static Val* prim_is_string(Val* args, Env* env) { return mkbool(args->u.p.car->type==V_STR); }
static Val* prim_is_symbol(Val* args, Env* env) { return mkbool(args->u.p.car->type==V_SYM); }
static Val* prim_is_char(Val* args, Env* env) { return mkbool(args->u.p.car->type==V_CHAR); }
static Val* prim_is_boolean(Val* args, Env* env) { return mkbool(args->u.p.car->type==V_BOOL); }
static Val* prim_is_port(Val* args, Env* env) { return mkbool(args->u.p.car->type==V_PORT); }
static Val* prim_is_procedure(Val* args, Env* env) { return mkbool(args->u.p.car->type==V_PROC); }
static Val* prim_is_vector(Val* args, Env* env) { return mkbool(args->u.p.car->type==V_VEC); }
static Val* prim_is_eof(Val* args, Env* env) { return mkbool(args->u.p.car && args->u.p.car->type==V_EOF); }
static Val* prim_is_environment(Val* args, Env* env) { (void)args; (void)env; return VFALSE; }

/* list ops */
static Val* prim_cons(Val* args, Env* env) {
  return mkpair(args->u.p.car, args->u.p.cdr->u.p.car);
}
static Val* prim_car(Val* args, Env* env) {
  Val* v=args->u.p.car;
  if (v->type!=V_PAIR) { ts_error("car: not a pair"); return VVOID; }
  return v->u.p.car;
}
static Val* prim_cdr(Val* args, Env* env) {
  Val* v=args->u.p.car;
  if (v->type!=V_PAIR) { ts_error("cdr: not a pair"); return VVOID; }
  return v->u.p.cdr;
}
static Val* prim_caar(Val* a,Env*e){ Val* v=a->u.p.car; if(v->type!=V_PAIR){ts_error("caar");return VVOID;} return v->u.p.car->u.p.car; }
static Val* prim_cadr(Val* a,Env*e){ Val* v=a->u.p.car; if(v->type!=V_PAIR){ts_error("cadr");return VVOID;} return v->u.p.cdr->u.p.car; }
static Val* prim_cdar(Val* a,Env*e){ Val* v=a->u.p.car; if(v->type!=V_PAIR){ts_error("cdar");return VVOID;} return v->u.p.car->u.p.cdr; }
static Val* prim_cddr(Val* a,Env*e){ Val* v=a->u.p.car; if(v->type!=V_PAIR){ts_error("cddr");return VVOID;} return v->u.p.cdr->u.p.cdr; }
static Val* prim_list(Val* args, Env* env) {
  /* args already evaluated list */
  return args ? args : VNIL;
}
static Val* prim_length(Val* args, Env* env) {
  Val* v=args->u.p.car;
  int n=0;
  while (v && v->type==V_PAIR) { n++; v=v->u.p.cdr; }
  return mknum((double)n);
}
static Val* prim_append(Val* args, Env* env) {
  /* append two or more lists */
  /* handle 0/1 */
  if (is_nil(args)) return VNIL;
  if (args->u.p.cdr == VNIL || (args->u.p.cdr && args->u.p.cdr->type!=V_PAIR)) {
    /* one arg */
    return args->u.p.car;
  }
  /* recursive: append first two then rest */
  /* copy first list */
  Val* a = args->u.p.car;
  Val* b = args->u.p.cdr->u.p.car;
  /* build result copying a then b */
  /* We'll handle general by folding */
  /* Collect all lists */
  /* simple two-list */
  /* copy a */
  Val* head = VNIL;
  Val* tail = NULL;
  /* We'll do recursive copy */
  /* function to copy list into new list ending with rest */
  /* Use iterative */
  /* First copy all but last list concatenated */
  /* gather lists */
  /* For simplicity, support only 2 args fully; for more, recurse */
  if (args->u.p.cdr->u.p.cdr && args->u.p.cdr->u.p.cdr->type==V_PAIR) {
    /* more than two: append first to (append rest) */
    Val* restapp = prim_append(args->u.p.cdr, env);
    Val* newargs = mkpair(args->u.p.car, mkpair(restapp, VNIL));
    return prim_append(newargs, env);
  }
  /* two lists */
  /* copy a */
  /* if a is not list? */
  Val* cur = a;
  Val* result_head = VNIL;
  Val* result_tail = NULL;
  /* We'll collect nodes */
  /* Use array? simple recursion */
  /* Build by walking a */
  /* Create placeholder */
  /* We'll construct reversed then reverse? */
  /* Instead, recursive copy */
  /* define helper lambda? Use function */
  /* We'll implement iterative with tail pointer */
  /* start */
  /* If a is nil, return b */
  if (is_nil(a)) return b;
  /* copy */
  /* We need deep copy of pairs of a, then last cdr = b */
  /* iterative */
  Val* src = a;
  Val* dst_head = NULL;
  Val* dst_tail = NULL;
  while (src && src->type==V_PAIR) {
    Val* node = mkpair(src->u.p.car, VNIL);
    if (!dst_head) { dst_head=node; dst_tail=node; }
    else { dst_tail->u.p.cdr = node; dst_tail=node; }
    src = src->u.p.cdr;
  }
  /* src should be nil for proper list */
  if (dst_tail) dst_tail->u.p.cdr = b;
  else dst_head = b;
  return dst_head;
}
static Val* prim_reverse(Val* args, Env* env) {
  Val* lst = args->u.p.car;
  Val* res = VNIL;
  for (Val* t=lst; t && t->type==V_PAIR; t=t->u.p.cdr) {
    res = mkpair(t->u.p.car, res);
  }
  return res;
}
static Val* prim_last_pair(Val* args, Env* env) {
  Val* lst = args->u.p.car;
  if (is_nil(lst)) { ts_error("last-pair: empty"); return VVOID; }
  while (lst->u.p.cdr && lst->u.p.cdr->type==V_PAIR) lst=lst->u.p.cdr;
  return lst;
}
static Val* prim_list_tail(Val* args, Env* env) {
  Val* lst = args->u.p.car;
  int k = (int)args->u.p.cdr->u.p.car->u.n;
  for (int i=0;i<k;i++) {
    if (!lst || lst->type!=V_PAIR) { ts_error("list-tail: too short"); return VVOID; }
    lst = lst->u.p.cdr;
  }
  return lst;
}
static Val* prim_list_ref(Val* args, Env* env) {
  Val* lst = args->u.p.car;
  int k = (int)args->u.p.cdr->u.p.car->u.n;
  for (int i=0;i<k;i++) {
    if (!lst || lst->type!=V_PAIR) { ts_error("list-ref: too short"); return VVOID; }
    lst = lst->u.p.cdr;
  }
  if (!lst || lst->type!=V_PAIR) { ts_error("list-ref: too short"); return VVOID; }
  return lst->u.p.car;
}
static Val* prim_member(Val* args, Env* env) {
  Val* x = args->u.p.car;
  Val* lst = args->u.p.cdr->u.p.car;
  for (Val* t=lst; t && t->type==V_PAIR; t=t->u.p.cdr) {
    /* equal? simple */
    Val* e = t->u.p.car;
    int eq=0;
    if (x->type==V_NUM && e->type==V_NUM && x->u.n==e->u.n) eq=1;
    else if (x->type==V_SYM && e->type==V_SYM && strcmp(x->u.s,e->u.s)==0) eq=1;
    else if (x==e) eq=1;
    if (eq) return t; /* tail */
  }
  return VFALSE;
}
static Val* prim_memq(Val* args, Env* env) { return prim_member(args, env); }
static Val* prim_memv(Val* args, Env* env) { return prim_member(args, env); }
static Val* prim_assoc(Val* args, Env* env) {
  Val* x = args->u.p.car;
  Val* alist = args->u.p.cdr->u.p.car;
  for (Val* t=alist; t && t->type==V_PAIR; t=t->u.p.cdr) {
    Val* pair = t->u.p.car;
    if (pair && pair->type==V_PAIR) {
      Val* key = pair->u.p.car;
      int eq=0;
      if (x->type==V_NUM && key->type==V_NUM && x->u.n==key->u.n) eq=1;
      else if (x->type==V_SYM && key->type==V_SYM && strcmp(x->u.s,key->u.s)==0) eq=1;
      else if (x==key) eq=1;
      if (eq) return pair;
    }
  }
  return VFALSE;
}
static Val* prim_assq(Val* args, Env* env) { return prim_assoc(args, env); }
static Val* prim_assv(Val* args, Env* env) { return prim_assoc(args, env); }

/* equality */
static int ts_equal(Val* a, Val* b);
static Val* prim_equal(Val* args, Env* env) {
  return mkbool(ts_equal(args->u.p.car, args->u.p.cdr->u.p.car));
}
static Val* prim_eq(Val* args, Env* env) {
  return mkbool(args->u.p.car == args->u.p.cdr->u.p.car);
}
static Val* prim_eqv(Val* args, Env* env) {
  Val* a=args->u.p.car; Val* b=args->u.p.cdr->u.p.car;
  if (a->type != b->type) return VFALSE;
  switch (a->type) {
    case V_NIL: return VTRUE;
    case V_BOOL: return mkbool(a->u.b==b->u.b);
    case V_NUM: return mkbool(a->u.n==b->u.n);
    case V_CHAR: return mkbool(a->u.ch==b->u.ch);
    case V_SYM: return mkbool(strcmp(a->u.s,b->u.s)==0);
    case V_STR: return mkbool(strcmp(a->u.s,b->u.s)==0);
    default: return mkbool(a==b);
  }
}
static int ts_equal(Val* a, Val* b) {
  if (a==b) return 1;
  if (!a || !b) return 0;
  if (a->type != b->type) return 0;
  switch (a->type) {
    case V_NIL: return 1;
    case V_BOOL: return a->u.b==b->u.b;
    case V_NUM: return a->u.n==b->u.n;
    case V_CHAR: return a->u.ch==b->u.ch;
    case V_SYM: return strcmp(a->u.s,b->u.s)==0;
    case V_STR: return strcmp(a->u.s,b->u.s)==0;
    case V_PAIR: return ts_equal(a->u.p.car,b->u.p.car) && ts_equal(a->u.p.cdr,b->u.p.cdr);
    case V_VEC: {
      if (a->u.v.len != b->u.v.len) return 0;
      for (int i=0;i<a->u.v.len;i++) if (!ts_equal(a->u.v.items[i],b->u.v.items[i])) return 0;
      return 1;
    }
    default: return 0;
  }
}

/* strings */
static Val* prim_string_length(Val* args, Env* env) {
  return mknum((double)strlen(args->u.p.car->u.s));
}
static Val* prim_string_ref(Val* args, Env* env) {
  char* s=args->u.p.car->u.s;
  int k=(int)args->u.p.cdr->u.p.car->u.n;
  return mkchar((unsigned char)s[k]);
}
static Val* prim_string_set(Val* args, Env* env) {
  char* s=args->u.p.car->u.s;
  int k=(int)args->u.p.cdr->u.p.car->u.n;
  Val* ch=args->u.p.cdr->u.p.cdr->u.p.car;
  s[k]=(char)ch->u.ch;
  return VVOID;
}
static Val* prim_substring(Val* args, Env* env) {
  char* s=args->u.p.car->u.s;
  int start=(int)args->u.p.cdr->u.p.car->u.n;
  int end=(int)args->u.p.cdr->u.p.cdr->u.p.car->u.n;
  char buf[65536]; int j=0;
  for (int i=start;i<end && i<(int)strlen(s); i++) buf[j++]=s[i];
  buf[j]='\0';
  return mkstr(buf);
}
static Val* prim_string_append(Val* args, Env* env) {
  /* concatenate all string args */
  size_t total=0;
  /* count */
  for (Val* t=args; t && t->type==V_PAIR; t=t->u.p.cdr) total += strlen(t->u.p.car->u.s);
  char* buf=(char*)malloc(total+1);
  buf[0]='\0';
  for (Val* t=args; t && t->type==V_PAIR; t=t->u.p.cdr) strcat(buf, t->u.p.car->u.s);
  Val* r=mkstr(buf);
  free(buf);
  return r;
}
static Val* prim_string_copy(Val* args, Env* env) { return mkstr(args->u.p.car->u.s); }
static Val* prim_string_fill(Val* args, Env* env) {
  char* s=args->u.p.car->u.s;
  char c=(char)args->u.p.cdr->u.p.car->u.ch;
  for (size_t i=0;i<strlen(s);i++) s[i]=c;
  return VVOID;
}
static Val* prim_string_to_symbol(Val* args, Env* env) { return mksym(args->u.p.car->u.s); }
static Val* prim_symbol_to_string(Val* args, Env* env) { return mkstr(args->u.p.car->u.s); }
static Val* prim_string_to_number(Val* args, Env* env) {
  char* s=args->u.p.car->u.s;
  char* end;
  double v=strtod(s,&end);
  if (end && *end=='\0' && s[0]!='\0') return mknum(v);
  return VFALSE;
}
static Val* prim_number_to_string(Val* args, Env* env) {
  char buf[256];
  double n=args->u.p.car->u.n;
  if (n == floor(n) && fabs(n) < 1e15) sprintf(buf, "%.0f", n);
  else sprintf(buf, "%g", n);
  return mkstr(buf);
}
static Val* prim_string_eq(Val* args, Env* env) {
  /* string=? */
  Val* first=args->u.p.car;
  for (Val* t=args->u.p.cdr; t && t->type==V_PAIR; t=t->u.p.cdr) {
    if (strcmp(first->u.s, t->u.p.car->u.s)!=0) return VFALSE;
  }
  return VTRUE;
}
static Val* prim_string_ci_eq(Val* args, Env* env) { return prim_string_eq(args, env); }
static Val* prim_string_lt(Val* args, Env* env) {
  if (strcmp(args->u.p.car->u.s, args->u.p.cdr->u.p.car->u.s) < 0) return VTRUE;
  return VFALSE;
}
/* char ops */
static Val* prim_char_to_integer(Val* args, Env* env) { return mknum((double)args->u.p.car->u.ch); }
static Val* prim_integer_to_char(Val* args, Env* env) { return mkchar((int)args->u.p.car->u.n); }
static Val* prim_char_eq(Val* args, Env* env) {
  char c=args->u.p.car->u.ch;
  for (Val* t=args->u.p.cdr; t && t->type==V_PAIR; t=t->u.p.cdr) if (t->u.p.car->u.ch != c) return VFALSE;
  return VTRUE;
}
static Val* prim_char_lt(Val* args, Env* env) {
  return mkbool(args->u.p.car->u.ch < args->u.p.cdr->u.p.car->u.ch);
}
/* vector */
static Val* prim_make_vector(Val* args, Env* env) {
  int n=(int)args->u.p.car->u.n;
  Val* fill = (args->u.p.cdr && args->u.p.cdr->type==V_PAIR) ? args->u.p.cdr->u.p.car : VVOID;
  Val* v=mkvec(n);
  for (int i=0;i<n;i++) v->u.v.items[i]=fill;
  return v;
}
static Val* prim_vector(Val* args, Env* env) {
  int n=0; for (Val* t=args; t && t->type==V_PAIR; t=t->u.p.cdr) n++;
  Val* v=mkvec(n);
  int i=0; for (Val* t=args; t && t->type==V_PAIR; t=t->u.p.cdr) v->u.v.items[i++]=t->u.p.car;
  return v;
}
static Val* prim_vector_length(Val* args, Env* env) { return mknum((double)args->u.p.car->u.v.len); }
static Val* prim_vector_ref(Val* args, Env* env) {
  Val* v=args->u.p.car; int k=(int)args->u.p.cdr->u.p.car->u.n;
  if (k<0 || k>=v->u.v.len) { ts_error("vector-ref: out of range"); return VVOID; }
  return v->u.v.items[k];
}
static Val* prim_vector_set(Val* args, Env* env) {
  Val* v=args->u.p.car; int k=(int)args->u.p.cdr->u.p.car->u.n; Val* val=args->u.p.cdr->u.p.cdr->u.p.car;
  if (k<0 || k>=v->u.v.len) { ts_error("vector-set!: out of range"); return VVOID; }
  v->u.v.items[k]=val; return VVOID;
}
static Val* prim_vector_to_list(Val* args, Env* env) {
  Val* v=args->u.p.car;
  Val* res=VNIL;
  for (int i=v->u.v.len-1;i>=0;i--) res=mkpair(v->u.v.items[i], res);
  return res;
}
static Val* prim_list_to_vector(Val* args, Env* env) {
  /* count */
  int n=0; for (Val* t=args->u.p.car; t && t->type==V_PAIR; t=t->u.p.cdr) n++;
  Val* v=mkvec(n);
  int i=0; for (Val* t=args->u.p.car; t && t->type==V_PAIR; t=t->u.p.cdr) v->u.v.items[i++]=t->u.p.car;
  return v;
}
static Val* prim_vector_fill(Val* args, Env* env) {
  Val* v=args->u.p.car; Val* fill=args->u.p.cdr->u.p.car;
  for (int i=0;i<v->u.v.len;i++) v->u.v.items[i]=fill;
  return VVOID;
}

/* I/O */
static Val* prim_current_input_port(Val* args, Env* env) {
  Val* v=mkval(V_PORT);
  v->u.port = ts_in ? ts_in : stdin;
  return v;
}
static Val* prim_current_output_port(Val* args, Env* env) {
  Val* v=mkval(V_PORT);
  v->u.port = stdout;
  return v;
}
static Val* prim_open_input_file(Val* args, Env* env) {
  FILE* f=fopen(args->u.p.car->u.s, "r");
  if (!f) { ts_error("cannot open input file"); return VVOID; }
  Val* v=mkval(V_PORT); v->u.port=f; return v;
}
static Val* prim_open_output_file(Val* args, Env* env) {
  FILE* f=fopen(args->u.p.car->u.s, "w");
  if (!f) { ts_error("cannot open output file"); return VVOID; }
  Val* v=mkval(V_PORT); v->u.port=f; return v;
}
static Val* get_port(Val* v) {
  if (v && v->type==V_PORT) return v;
  /* default output */
  return NULL;
}
static FILE* port_file(Val* p) {
  if (p && p->type==V_PORT) return p->u.port;
  if (p == ts_current_input) return ts_in? ts_in : (FILE*)NULL;
  /* default */
  return stdout;
}
static Val* prim_close_input_port(Val* args, Env* env) {
  Val* p=args->u.p.car;
  if (p && p->type==V_PORT && p->u.port) fclose(p->u.port);
  return VVOID;
}
static Val* prim_close_output_port(Val* args, Env* env) {
  Val* p=args->u.p.car;
  if (p && p->type==V_PORT && p->u.port) fclose(p->u.port);
  return VVOID;
}
static Val* prim_close_port(Val* args, Env* env) {
  Val* p=args->u.p.car;
  if (p && p->type==V_PORT && p->u.port) fclose(p->u.port);
  return VVOID;
}
void ts_write_val(Val* v, FILE* f, int display);
static Val* prim_display(Val* args, Env* env) {
  Val* obj = args->u.p.car;
  Val* port = (args->u.p.cdr && args->u.p.cdr->type==V_PAIR) ? args->u.p.cdr->u.p.car : ts_current_output;
  FILE* f = port && port->type==V_PORT ? port->u.port : stdout;
  if (port==ts_current_output && (!port || port->type!=V_PORT)) f = stdout;
  /* if ts_current_output is a port? */
  ts_write_val(obj, f, 1);
  return VVOID;
}
static Val* prim_write(Val* args, Env* env) {
  Val* obj = args->u.p.car;
  Val* port = (args->u.p.cdr && args->u.p.cdr->type==V_PAIR) ? args->u.p.cdr->u.p.car : ts_current_output;
  FILE* f = (port && port->type==V_PORT) ? port->u.port : stdout;
  ts_write_val(obj, f, 0);
  return VVOID;
}
static Val* prim_newline(Val* args, Env* env) {
  Val* port = (args && args->type==V_PAIR) ? args->u.p.car : ts_current_output;
  FILE* f = (port && port->type==V_PORT) ? port->u.port : stdout;
  fputc('\n', f);
  fflush(f);
  return VVOID;
}
/* flush: 文字列（または任意の値）を出力してバッファを即座にフラッシュする */
static Val* prim_flush(Val* args, Env* env) {
  Val* obj = (args && args->type==V_PAIR) ? args->u.p.car : NULL;
  Val* port = (args && args->type==V_PAIR && args->u.p.cdr && args->u.p.cdr->type==V_PAIR)
            ? args->u.p.cdr->u.p.car : ts_current_output;
  FILE* f = (port && port->type==V_PORT) ? port->u.port : stdout;
  if (obj) ts_write_val(obj, f, 1);
  fflush(f);
  return VVOID;
}
static Val* prim_write_char(Val* args, Env* env) {
  Val* ch = args->u.p.car;
  Val* port = (args->u.p.cdr && args->u.p.cdr->type==V_PAIR) ? args->u.p.cdr->u.p.car : ts_current_output;
  FILE* f = (port && port->type==V_PORT) ? port->u.port : stdout;
  fputc(ch->u.ch, f);
  return VVOID;
}
static Val* prim_read_char(Val* args, Env* env) {
  Val* port = (args && args->type==V_PAIR) ? args->u.p.car : ts_current_input;
  FILE* f = (port && port->type==V_PORT) ? port->u.port : ts_in;
  if (!f) f=stdin;
  int c=fgetc(f);
  if (c==EOF) {
    /* return eof object */
    Val* e=mkval(V_EOF); return e;
  }
  return mkchar(c);
}
static Val* prim_peek_char(Val* args, Env* env) {
  Val* port = (args && args->type==V_PAIR) ? args->u.p.car : ts_current_input;
  FILE* f = (port && port->type==V_PORT) ? port->u.port : ts_in;
  if (!f) f=stdin;
  int c=fgetc(f);
  if (c!=EOF) ungetc(c,f);
  if (c==EOF) { Val* e=mkval(V_EOF); return e; }
  return mkchar(c);
}
static Val* prim_char_ready(Val* args, Env* env) { return VTRUE; }
static Val* prim_read(Val* args, Env* env) {
  /* read one expression from port */
  FILE* save = ts_in;
  Val* port = (args && args->type==V_PAIR) ? args->u.p.car : ts_current_input;
  if (port && port->type==V_PORT) ts_in = port->u.port;
  rd_skip_ws();
  if (feof(ts_in)) { ts_in=save; Val* e=mkval(V_EOF); return e; }
  int c = rd_peek();
  if (c == EOF) { ts_in=save; Val* e=mkval(V_EOF); return e; }
  Val* e = read_expr();
  ts_in = save;
  return e ? e : (Val*)mkval(V_EOF);
}
static Val* prim_eof_object_p(Val* args, Env* env) { return mkbool(args->u.p.car->type==V_EOF); }

void ts_write_val(Val* v, FILE* f, int display) {
  if (!v) { fprintf(f, "#<void>"); return; }
  switch (v->type) {
    case V_NIL: fprintf(f, "()"); break;
    case V_BOOL: fprintf(f, v->u.b ? "#t" : "#f"); break;
    case V_NUM: {
      double n=v->u.n;
      if (n==floor(n) && fabs(n)<1e15) fprintf(f, "%.0f", n);
      else fprintf(f, "%g", n);
      break;
    }
    case V_SYM: fprintf(f, "%s", v->u.s); break;
    case V_STR:
      if (display) fprintf(f, "%s", v->u.s);
      else {
        fputc('"', f);
        for (char* p=v->u.s; *p; p++) {
          if (*p=='"') fprintf(f, "\\\"");
          else if (*p=='\\') fprintf(f, "\\\\");
          else if (*p=='\n') fprintf(f, "\\n");
          else if (*p=='\t') fprintf(f, "\\t");
          else fputc(*p, f);
        }
        fputc('"', f);
      }
      break;
    case V_CHAR:
      if (display) fputc(v->u.ch, f);
      else {
        fprintf(f, "#\\");
        int c=v->u.ch;
        if (c==' ') fprintf(f, "space");
        else if (c=='\n') fprintf(f, "newline");
        else if (c=='\t') fprintf(f, "tab");
        else if (c=='\r') fprintf(f, "return");
        else fputc(c, f);
      }
      break;
    case V_PAIR: {
      fputc('(', f);
      Val* t=v;
      int first=1;
      while (t && t->type==V_PAIR) {
        if (!first) fputc(' ', f);
        first=0;
        ts_write_val(t->u.p.car, f, display);
        t=t->u.p.cdr;
      }
      if (t && t->type != V_NIL) {
        fprintf(f, " . ");
        ts_write_val(t, f, display);
      }
      fputc(')', f);
      break;
    }
    case V_VEC: {
      fprintf(f, "#(");
      for (int i=0;i<v->u.v.len;i++) {
        if (i) fputc(' ', f);
        ts_write_val(v->u.v.items[i], f, display);
      }
      fputc(')', f);
      break;
    }
    case V_PROC:
      if (v->u.proc.is_macro) {
        if (v->u.proc.name) fprintf(f, "#<macro %s>", v->u.proc.name);
        else fprintf(f, "#<macro>");
      } else if (v->u.proc.name) fprintf(f, "#<procedure %s>", v->u.proc.name);
      else fprintf(f, "#<procedure>");
      break;
    case V_PORT: fprintf(f, "#<port>"); break;
    case V_VOID: /* print nothing? */ break;
    case V_EOF: fprintf(f, "#<eof>"); break;
    default: fprintf(f, "#<unknown>"); break;
  }
  fflush(f);
}
static Val* prim_write_val(Val* args, Env* env) { /* alias write */ return prim_write(args, env); }

/* gensym */
static int gensym_counter = 0;
static Val* prim_gensym(Val* args, Env* env) {
  /* (gensym) / (gensym "prefix") / (gensym 'prefix) */
  const char* prefix = "g";
  if (args && args->type == V_PAIR && args->u.p.car) {
    if (args->u.p.car->type == V_STR) prefix = args->u.p.car->u.s;
    else if (args->u.p.car->type == V_SYM) prefix = args->u.p.car->u.s;
  }
  char buf[512];
  snprintf(buf, sizeof buf, "%s%d", prefix, gensym_counter++);
  return mksym(buf);
}

/* environment introspection */
static Val* prim_oblist(Val* args, Env* env) {
  /* return list of symbols in env? We don't track all symbols. Return empty. */
  return VNIL;
}
static Val* prim_defined_p(Val* args, Env* env) {
  Val* sym = args->u.p.car;
  Val* e = (args->u.p.cdr && args->u.p.cdr->type==V_PAIR) ? args->u.p.cdr->u.p.car : NULL;
  Env* target = e ? NULL : env; /* env objects not modeled */
  (void)target;
  Val* v = env_lookup(env, sym->u.s);
  return mkbool(v != NULL);
}
static Val* prim_interaction_env(Val* args, Env* env) { (void)args; (void)env; return VVOID; } /* not modeled */
static Val* prim_current_env(Val* args, Env* env) { (void)args; return VVOID; }

/* eval/apply */
static Val* prim_eval(Val* args, Env* env) {
  Val* expr = args->u.p.car;
  Env* e = env;
  if (args->u.p.cdr && args->u.p.cdr->type==V_PAIR) {
    /* environment ignored */
  }
  return ts_eval(expr, e);
}
/* Combine the arguments of apply after the procedure argument:
   (apply proc a b '(c d)) -> (a b c d), (apply proc '(a b)) -> (a b). */
static Val* apply_build_arglist(Val* rest, Env* env) {
  Val* arglist = VNIL;
  if (rest && rest->type == V_PAIR) {
    if (rest->u.p.cdr && rest->u.p.cdr->type == V_PAIR) {
      int n = 0;
      for (Val* x = rest; x && x->type == V_PAIR; x = x->u.p.cdr) n++;
      Val* rev = VNIL;
      Val* node = rest;
      for (int i = 0; i < n - 1; i++) {
        rev = mkpair(node->u.p.car, rev);
        node = node->u.p.cdr;
      }
      Val* lastlist = node->u.p.car;
      Val* items = VNIL;
      for (Val* x = rev; x && x->type == V_PAIR; x = x->u.p.cdr)
        items = mkpair(x->u.p.car, items);
      Val* arg_for_append = mkpair(items, mkpair(lastlist, VNIL));
      arglist = prim_append(arg_for_append, env);
    } else {
      arglist = rest->u.p.car;
    }
  }
  return arglist;
}
static Val* prim_apply(Val* args, Env* env) {
  Val* proc = ts_eval(args->u.p.car, env);
  Val* arglist = apply_build_arglist(args->u.p.cdr, env);
  return ts_apply(proc, arglist, env);
}
static Val* prim_call_cc(Val* args, Env* env) {
  /* not fully implemented */
  ts_error("call-with-current-continuation not supported");
  return VVOID;
}
static Val* prim_force(Val* args, Env* env) {
  /* promise stored as thunk closure; just call */
  Val* p = args->u.p.car;
  if (p->type == V_PROC) return ts_apply(p, VNIL, env);
  return p;
}
static Val* prim_map(Val* args, Env* env) {
  Val* proc = args->u.p.car;
  Val* lists = args->u.p.cdr;
  /* single list */
  Val* lst = lists->u.p.car;
  Val* res = VNIL;
  Val* rev = VNIL;
  for (Val* t=lst; t && t->type==V_PAIR; t=t->u.p.cdr) {
    Val* r = ts_apply(proc, mkpair(t->u.p.car, VNIL), env);
    rev = mkpair(r, rev);
  }
  for (Val* t=rev; t && t->type==V_PAIR; t=t->u.p.cdr) res = mkpair(t->u.p.car, res);
  return res;
}
static Val* prim_for_each(Val* args, Env* env) {
  Val* proc = args->u.p.car;
  Val* lst = args->u.p.cdr->u.p.car;
  for (Val* t=lst; t && t->type==V_PAIR; t=t->u.p.cdr) {
    ts_apply(proc, mkpair(t->u.p.car, VNIL), env);
  }
  return VVOID;
}
static Val* prim_foldr(Val* args, Env* env) {
  Val* proc = args->u.p.car;
  Val* init = args->u.p.cdr->u.p.car;
  Val* lst = args->u.p.cdr->u.p.cdr->u.p.car;
  /* foldr from right */
  /* collect elements */
  /* recursive */
  /* implement recursively */
  /* helper */
  /* We'll do iterative using stack */
  Val* elems[10000]; int ne=0;
  for (Val* t=lst; t && t->type==V_PAIR; t=t->u.p.cdr) { elems[ne++]=t->u.p.car; if (ne>=10000) break; }
  Val* acc = init;
  for (int i=ne-1;i>=0;i--) {
    acc = ts_apply(proc, mkpair(elems[i], mkpair(acc, VNIL)), env);
  }
  return acc;
}
Val* prim_load(Val* args, Env* env) {
  char* filename = args->u.p.car->u.s;
  FILE* save_in = ts_in;
  FILE* f = fopen(filename, "r");
  if (!f) { ts_error("load: cannot open %s", filename); return VVOID; }
  ts_in = f;
  /* eval all exprs */
  ts_throwing = 1;
  Val* res = VVOID;
  while (1) {
    if (setjmp(ts_jmp) != 0) {
      /* error recovery */
      /* skip to EOL */
      int ch; do { ch=fgetc(ts_in); } while (ch!='\n' && ch!=EOF);
      continue;
    }
    rd_skip_ws();
    if (feof(ts_in)) break;
    int c = rd_peek();
    if (c == EOF) break;
    Val* e = read_expr();
    if (ts_eof) { ts_eof=0; break; }
    if (!e) break;
    res = ts_eval(e, env);
  }
  ts_throwing = 0;
  ts_in = save_in;
  fclose(f);
  return res;
}
static Val* prim_exit(Val* args, Env* env) {
  int code = 0;
  if (args && args->type==V_PAIR) code = (int)args->u.p.car->u.n;
  exit(code);
  return VVOID;
}
static Val* prim_quit(Val* args, Env* env) { return prim_exit(args, env); }
static Val* prim_gc(Val* args, Env* env) {
  (void)args; (void)env;
  ts_gc_collect();
  return VVOID;
}
static Val* prim_gcverbose(Val* args, Env* env) { (void)args; (void)env; return VVOID; }
static Val* prim_tracing(Val* args, Env* env) { return VVOID; }
static Val* prim_new_segment(Val* args, Env* env) { return VVOID; }
static Val* prim_get_closure_code(Val* args, Env* env) { return VVOID; }
static Val* prim_make_closure(Val* args, Env* env) { return VVOID; }
static Val* prim_macroexpand_1(Val* args, Env* env) {
  Val* form = (args && args->type == V_PAIR) ? args->u.p.car : VNIL;
  return macroexpand_1_form(form, env);
}
static Val* prim_macroexpand(Val* args, Env* env) {
  Val* form = (args && args->type == V_PAIR) ? args->u.p.car : VNIL;
  return macroexpand_form(form, env);
}
/* 旧名 macro-expand は macroexpand の別名 */
static Val* prim_macro_expand(Val* args, Env* env) { return prim_macroexpand(args, env); }
static Val* prim_put(Val* args, Env* env) { return VVOID; } /* property lists not modeled */
static Val* prim_get(Val* args, Env* env) { return VFALSE; }

/* (macro ...) not supported */

/* defined? */
static Val* prim_defined_p2(Val* args, Env* env) {
  Val* sym = args->u.p.car;
  Env* e = env;
  if (args->u.p.cdr && args->u.p.cdr->type==V_PAIR) {
    /* ignore env arg */
  }
  return mkbool(env_lookup(e, sym->u.s) != NULL);
}

/* atom? */
static Val* prim_atom(Val* args, Env* env) {
  Val* v=args->u.p.car;
  return mkbool(!(v && v->type==V_PAIR));
}
/* pure LISP style eq: equality of atoms */
static Val* prim_lisp_eq(Val* args, Env* env) {
  Val* a = args->u.p.car;
  Val* b = args->u.p.cdr->u.p.car;
  if (a == b) return VTRUE;
  if (!a || !b || a->type != b->type) return VFALSE;
  switch (a->type) {
    case V_NIL: return VTRUE;
    case V_BOOL: return mkbool(a->u.b == b->u.b);
    case V_NUM: return mkbool(a->u.n == b->u.n);
    case V_CHAR: return mkbool(a->u.ch == b->u.ch);
    case V_SYM: return mkbool(strcmp(a->u.s, b->u.s) == 0);
    case V_STR: return mkbool(strcmp(a->u.s, b->u.s) == 0);
    default: return VFALSE; /* pairs/other objects are not eq unless identical */
  }
}

/* set input/output port */
static Val* prim_set_input_port(Val* args, Env* env) { ts_in = (args->u.p.car->type==V_PORT)? args->u.p.car->u.port : ts_in; ts_current_input = args->u.p.car; return VVOID; }
static Val* prim_set_output_port(Val* args, Env* env) { ts_current_output = args->u.p.car; return VVOID; }
static Val* prim_input_port_p(Val* args, Env* env) { return mkbool(args->u.p.car->type==V_PORT); }
static Val* prim_output_port_p(Val* args, Env* env) { return mkbool(args->u.p.car->type==V_PORT); }
static Val* prim_input_output_port_p(Val* args, Env* env) { return mkbool(args->u.p.car->type==V_PORT); }
static Val* prim_open_input_output_file(Val* args, Env* env) { return prim_open_output_file(args, env); }
static Val* prim_open_input_string(Val* args, Env* env) {
  /* not fully: create port? skip */
  return VNIL;
}
static Val* prim_open_output_string(Val* args, Env* env) { return VNIL; }
static Val* prim_get_output_string(Val* args, Env* env) { return mkstr(""); }

/* string number? already */


/* 疑似乱数 / 画面クリア / 待機 */
static uint64_t ts_rng_state = 0x9e3779b97f4a7c15ULL;
static Val* prim_rnd(Val* args, Env* env) {
  uint64_t z = (ts_rng_state += 0x9e3779b97f4a7c15ULL);
  (void)args; (void)env;
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
  z = z ^ (z >> 31);
  return mknum((double)(z >> 11) * (1.0 / 9007199254740992.0));
}
static Val* prim_clr(Val* args, Env* env) {
  FILE* f = ts_current_output && ts_current_output->type==V_PORT
            ? ts_current_output->u.port : stdout;
  (void)args; (void)env;
  fputs("\033[2J\033[H", f);
  fflush(f);
  return VVOID;
}
static Val* prim_sleep(Val* args, Env* env) {
  double sec;
  struct timespec ts;
  long long ns;
  (void)env;
  if (!args || args->type != V_PAIR || args->u.p.car->type != V_NUM) {
    ts_error("sleep requires a number"); return VVOID;
  }
  sec = args->u.p.car->u.n;
  if (!(sec > 0)) return VVOID;
  ns = (long long)(sec * 1000000000.0);
  if (ns < 0) ns = 0;
  ts.tv_sec = (time_t)(ns / 1000000000LL);
  ts.tv_nsec = (long)(ns % 1000000000LL);
  while (nanosleep(&ts, &ts) != 0 && errno == EINTR) { }
  return VVOID;
}

/* inkey: 非ブロックのキー入力。ASCII (0-255) を返し、キーがなければ -1。
 * 初回呼び出しで raw モードに切り替え、実行中は ECHO を戻さない。 */
static Val* prim_inkey(Val* args, Env* env) {
  int fd = STDIN_FILENO;
  fd_set rds;
  struct timeval tv;
  struct termios oldt, t;
  int have_old = 0;
  unsigned char c = 0;
  ssize_t r = -1;
  (void)args; (void)env;
  ts_term_raw();
  if (isatty(fd) && tcgetattr(fd, &oldt) == 0) {
    t = oldt;
    t.c_lflag &= ~(tcflag_t)(ICANON | ECHO);
    t.c_cc[VMIN] = 0;
    t.c_cc[VTIME] = 0;
    if (tcsetattr(fd, TCSANOW, &t) == 0) have_old = 1;
  }
  FD_ZERO(&rds);
  FD_SET(fd, &rds);
  tv.tv_sec = 0;
  tv.tv_usec = 0;
  if (select(fd + 1, &rds, NULL, NULL, &tv) > 0) r = read(fd, &c, 1);
  if (have_old) tcsetattr(fd, TCSANOW, &oldt);
  return mknum(r == 1 ? (double)c : -1.0);
}

static void add_prim(Env* env, const char* name, Val* (*fn)(Val*,Env*)) {
  env_add(env, name, mkproc_prim(fn, name));
}

void install_prims(Env* env) {
  add_prim(env, "rnd", prim_rnd);
  add_prim(env, "clr", prim_clr);
  add_prim(env, "sleep", prim_sleep);
  add_prim(env, "inkey", prim_inkey);
  /* math */
  add_prim(env, "+", prim_add);
  add_prim(env, "-", prim_sub);
  add_prim(env, "*", prim_mul);
  add_prim(env, "/", prim_div);
  add_prim(env, "remainder", prim_mod);
  add_prim(env, "modulo", prim_mod);
  add_prim(env, "quotient", prim_quotient);
  add_prim(env, "abs", prim_abs);
  add_prim(env, "min", prim_min);
  add_prim(env, "max", prim_max);
  add_prim(env, "floor", prim_floor);
  add_prim(env, "ceiling", prim_ceiling);
  add_prim(env, "trunc", prim_trunc);
  add_prim(env, "round", prim_round);
  add_prim(env, "sqrt", prim_sqrt);
  add_prim(env, "expt", prim_expt);
  add_prim(env, "exp", prim_exp);
  add_prim(env, "log", prim_log);
  add_prim(env, "sin", prim_sin);
  add_prim(env, "cos", prim_cos);
  add_prim(env, "tan", prim_tan);
  add_prim(env, "asin", prim_asin);
  add_prim(env, "acos", prim_acos);
  add_prim(env, "atan", prim_atan);
  add_prim(env, "gcd", prim_gcd);
  add_prim(env, "lcm", prim_lcm);
  /* comparisons */
  add_prim(env, "=", prim_num_eq);
  add_prim(env, "<", prim_lt);
  add_prim(env, ">", prim_gt);
  add_prim(env, "<=", prim_le);
  add_prim(env, ">=", prim_ge);
  add_prim(env, "zero?", prim_zero);
  add_prim(env, "positive?", prim_pos);
  add_prim(env, "negative?", prim_neg);
  add_prim(env, "odd?", prim_odd);
  add_prim(env, "even?", prim_even);
  add_prim(env, "exact?", prim_exact);
  add_prim(env, "inexact?", prim_inexact);
  /* type predicates */
  add_prim(env, "null?", prim_is_null);
  add_prim(env, "pair?", prim_is_pair);
  add_prim(env, "list?", prim_is_list);
  add_prim(env, "number?", prim_is_number);
  add_prim(env, "integer?", prim_is_integer);
  add_prim(env, "real?", prim_is_real);
  add_prim(env, "string?", prim_is_string);
  add_prim(env, "symbol?", prim_is_symbol);
  add_prim(env, "char?", prim_is_char);
  add_prim(env, "boolean?", prim_is_boolean);
  add_prim(env, "port?", prim_is_port);
  add_prim(env, "procedure?", prim_is_procedure);
  add_prim(env, "vector?", prim_is_vector);
  add_prim(env, "eof-object?", prim_is_eof);
  add_prim(env, "environment?", prim_is_environment);
  add_prim(env, "atom?", prim_atom);
  add_prim(env, "atom", prim_atom);
  /* environment objects (minimal) */
  add_prim(env, "interaction-environment", prim_interaction_env);
  add_prim(env, "current-environment", prim_current_env);
  /* list */
  add_prim(env, "cons", prim_cons);
  add_prim(env, "car", prim_car);
  add_prim(env, "cdr", prim_cdr);
  add_prim(env, "caar", prim_caar);
  add_prim(env, "cadr", prim_cadr);
  add_prim(env, "cdar", prim_cdar);
  add_prim(env, "cddr", prim_cddr);
  add_prim(env, "not", prim_not);
  add_prim(env, "list", prim_list);
  add_prim(env, "length", prim_length);
  add_prim(env, "append", prim_append);
  add_prim(env, "reverse", prim_reverse);
  add_prim(env, "last-pair", prim_last_pair);
  add_prim(env, "list-tail", prim_list_tail);
  add_prim(env, "list-ref", prim_list_ref);
  add_prim(env, "member", prim_member);
  add_prim(env, "memq", prim_memq);
  add_prim(env, "memv", prim_memv);
  add_prim(env, "assoc", prim_assoc);
  add_prim(env, "assq", prim_assq);
  add_prim(env, "assv", prim_assv);
  /* equality */
  add_prim(env, "equal?", prim_equal);
  add_prim(env, "eq?", prim_eq);
  add_prim(env, "eq", prim_lisp_eq);
  add_prim(env, "eqv?", prim_eqv);
  /* strings */
  add_prim(env, "string-length", prim_string_length);
  add_prim(env, "string-ref", prim_string_ref);
  add_prim(env, "string-set!", prim_string_set);
  add_prim(env, "substring", prim_substring);
  add_prim(env, "string-append", prim_string_append);
  add_prim(env, "string-copy", prim_string_copy);
  add_prim(env, "string-fill!", prim_string_fill);
  add_prim(env, "string->symbol", prim_string_to_symbol);
  add_prim(env, "symbol->string", prim_symbol_to_string);
  add_prim(env, "string->number", prim_string_to_number);
  add_prim(env, "number->string", prim_number_to_string);
  add_prim(env, "string=?", prim_string_eq);
  add_prim(env, "string<?", prim_string_lt);
  add_prim(env, "string-ci=?", prim_string_ci_eq);
  /* chars */
  add_prim(env, "char->integer", prim_char_to_integer);
  add_prim(env, "integer->char", prim_integer_to_char);
  add_prim(env, "char=?", prim_char_eq);
  add_prim(env, "char<?", prim_char_lt);
  /* vectors */
  add_prim(env, "make-vector", prim_make_vector);
  add_prim(env, "vector", prim_vector);
  add_prim(env, "vector-length", prim_vector_length);
  add_prim(env, "vector-ref", prim_vector_ref);
  add_prim(env, "vector-set!", prim_vector_set);
  add_prim(env, "vector->list", prim_vector_to_list);
  add_prim(env, "list->vector", prim_list_to_vector);
  add_prim(env, "vector-fill!", prim_vector_fill);
  /* I/O */
  add_prim(env, "display", prim_display);
  add_prim(env, "write", prim_write);
  add_prim(env, "newline", prim_newline);
  add_prim(env, "flush", prim_flush);
  add_prim(env, "write-char", prim_write_char);
  add_prim(env, "read-char", prim_read_char);
  add_prim(env, "peek-char", prim_peek_char);
  add_prim(env, "char-ready?", prim_char_ready);
  add_prim(env, "read", prim_read);
  add_prim(env, "eof-object?", prim_eof_object_p);
  add_prim(env, "current-input-port", prim_current_input_port);
  add_prim(env, "current-output-port", prim_current_output_port);
  add_prim(env, "open-input-file", prim_open_input_file);
  add_prim(env, "open-output-file", prim_open_output_file);
  add_prim(env, "open-input-output-file", prim_open_input_output_file);
  add_prim(env, "close-input-port", prim_close_input_port);
  add_prim(env, "close-output-port", prim_close_output_port);
  add_prim(env, "close-port", prim_close_port);
  add_prim(env, "set-input-port", prim_set_input_port);
  add_prim(env, "set-output-port", prim_set_output_port);
  add_prim(env, "input-port?", prim_input_port_p);
  add_prim(env, "output-port?", prim_output_port_p);
  add_prim(env, "input-output-port?", prim_input_output_port_p);
  /* control */
  add_prim(env, "apply", prim_apply);
  add_prim(env, "eval", prim_eval);
  add_prim(env, "force", prim_force);
  add_prim(env, "map", prim_map);
  add_prim(env, "for-each", prim_for_each);
  add_prim(env, "foldr", prim_foldr);
  add_prim(env, "load", prim_load);
  add_prim(env, "exit", prim_exit);
  add_prim(env, "quit", prim_quit);
  add_prim(env, "gc", prim_gc);
  add_prim(env, "gcverbose", prim_gcverbose);
  add_prim(env, "tracing", prim_tracing);
  add_prim(env, "new-segment", prim_new_segment);
  add_prim(env, "gensym", prim_gensym);
  add_prim(env, "oblist", prim_oblist);
  add_prim(env, "defined?", prim_defined_p2);
  add_prim(env, "put", prim_put);
  add_prim(env, "get", prim_get);
  add_prim(env, "macro-expand", prim_macro_expand);
  add_prim(env, "macroexpand", prim_macroexpand);
  add_prim(env, "macroexpand-1", prim_macroexpand_1);
  add_prim(env, "get-closure-code", prim_get_closure_code);
  add_prim(env, "make-closure", prim_make_closure);
  /* string ports placeholders */
  add_prim(env, "open-input-string", prim_open_input_string);
  add_prim(env, "open-output-string", prim_open_output_string);
  add_prim(env, "get-output-string", prim_get_output_string);
  /* atom? already */
}

void init_constants(void) {
  if (VNIL) return;
  VNIL = mkval(V_NIL);
  VTRUE = mkval(V_BOOL); VTRUE->u.b = 1;
  VFALSE = mkval(V_BOOL); VFALSE->u.b = 0;
  VVOID = mkval(V_VOID);
}

/* ---------- REPL ---------- */
extern int TsReplMode;

/* バッファ内の括弧の深さを数える（文字列・コメント・#\文字リテラルは除外）。
   深さ > 0 の間は式の続きとして次の行を読み足す。 */
int ts_paren_depth(const char* s) {
  int depth = 0, in_str = 0, in_line = 0, in_block = 0;
  for (const char* p = s; *p; p++) {
    if (in_line) { if (*p == '\n') in_line = 0; continue; }
    if (in_str) {
      if (*p == '\\') { if (p[1]) p++; continue; }
      if (*p == '"') in_str = 0;
      continue;
    }
    if (in_block) {
      if (p[0] == '|' && p[1] == '#') { in_block = 0; p++; }
      continue;
    }
    if (*p == ';') { in_line = 1; continue; }
    if (*p == '"') { in_str = 1; continue; }
    if (p[0] == '#' && p[1] == '|') { in_block = 1; p++; continue; }
    if (p[0] == '#' && p[1] == '\\') {
      p += 2;
      if (*p && !is_delim(*p)) {
        while (*p && !is_delim(*p)) p++;
        p--; /* 区切り文字で止め、for の p++ で次へ */
      }
      continue;
    }
    if (*p == '(' || *p == '[' || *p == '{') depth++;
    else if (*p == ')' || *p == ']' || *p == '}') depth--;
  }
  return depth;
}

int ts_blank_line(const char* s) {
  for (; *s; s++) if (!isspace((unsigned char)*s)) return 0;
  return 1;
}

/* 引数なしで起動したときの対話ループ。
   行を蓄積して括弧が閉じたら fmemopen 経由で評価する。
   RdFp(stdin) は seek できないため、必ずメモリ上で解析する。 */
static void ts_repl(void) {
  char* buf = (char*)malloc(1);
  size_t len = 0, cap = 1;
  buf[0] = '\0';
  ts_throwing = 1;
  fputs("macro-scheme REPL  (Ctrl-D で終了)\n", stdout);
  for (;;) {
    fputs(ts_paren_depth(buf) > 0 ? "  ... " : "ts> ", stdout);
    fflush(stdout);
    char line[4096];
    if (!fgets(line, sizeof line, stdin)) break;
    size_t ll = strlen(line);
    if (len + ll + 1 > cap) { cap = (len + ll + 1) * 2; buf = (char*)realloc(buf, cap); }
    memcpy(buf + len, line, ll);
    len += ll;
    buf[len] = '\0';
    if (ts_paren_depth(buf) > 0) continue;
    if (ts_blank_line(buf)) { len = 0; buf[0] = '\0'; continue; }
    FILE* f = fmemopen(buf, len, "r");
    if (!f) { len = 0; buf[0] = '\0'; continue; }
    FILE* save = ts_in;
    ts_in = f;
    ts_eof = 0;
    for (;;) {
      if (setjmp(ts_jmp) != 0) {
        /* このバッファは捨てて次の入力へ */
        ts_eof = 0;
        break;
      }
      rd_skip_ws();
      if (feof(ts_in)) break;
      if (rd_peek() == EOF) break;
      Val* e = read_expr();
      if (ts_eof) { ts_eof = 0; break; }
      if (!e) break;
      Val* v = ts_eval(e, ts_global_env);
      if (v && v != VVOID) {
        ts_write_val(v, stdout, 0);
        fputc('\n', stdout);
        fflush(stdout);
      }
    }
    ts_in = save;
    fclose(f);
    len = 0; buf[0] = '\0';
  }
  free(buf);
  fputc('\n', stdout);
}

void RunScheme(void) {
  ts_gc_set_stack_bottom(__builtin_frame_address(0));
  init_constants();
  ts_rng_state ^= (uint64_t)time(NULL);
  if (!ts_rng_state) ts_rng_state = 0x9e3779b97f4a7c15ULL;
  ts_in = RdFp;
  ts_out = stdout;
  ts_throwing = 1;
  ts_global_env = make_env(NULL);
  install_prims(ts_global_env);
  if (TsReplMode) { ts_repl(); return; }
  /* define some standard bindings */
  /* nil? */
  /* top-level loop */
  if (setjmp(ts_jmp) != 0) {
    /* initial error */
  }
  /* try load init.scm if exists */
  /* We'll attempt; ignore errors */
  {
    FILE* f = fopen("init.scm", "r");
    if (f) {
      fclose(f);
      /* load via prim_load */
      Val* fn = mkstr("init.scm");
      Val* args = mkpair(fn, VNIL);
      /* call in env */
      /* protect */
      if (setjmp(ts_jmp)==0) {
        prim_load(args, ts_global_env);
      } else {
        /* ignore */
      }
    }
  }
  /* reset eof flag */
  ts_eof = 0;
  /* main eval loop */
  for (;;) {
    if (setjmp(ts_jmp) != 0) {
      /* error recovery: skip to EOL */
      int ch;
      do { ch = fgetc(ts_in); } while (ch != '\n' && ch != EOF);
      ts_eof = 0;
      continue;
    }
    rd_skip_ws();
    if (feof(ts_in)) break;
    int c = rd_peek();
    if (c == EOF) break;
    ts_eof = 0;
    Val* expr = read_expr();
    if (ts_eof) { ts_eof = 0; break; }
    if (!expr) break;
    /* evaluate */
    ts_eval(expr, ts_global_env);
  }
  ts_throwing = 0;
}

static Val* qq_eval(Val* x, int depth, Env* env) {
  if (!x) return VNIL;
  if (x->type != V_PAIR) return x; /* quoted literal */
  /* unquote at this level */
  if (x->u.p.car && x->u.p.car->type == V_SYM) {
    const char* nm = x->u.p.car->u.s;
    if (depth == 1 && strcmp(nm, "unquote") == 0) {
      if (x->u.p.cdr && x->u.p.cdr->type == V_PAIR) return ts_eval(x->u.p.cdr->u.p.car, env);
      return VVOID;
    }
    if (depth == 1 && strcmp(nm, "unquote-splicing") == 0) {
      ts_error("unquote-splicing in invalid context");
      return VNIL;
    }
  }
  int nd = depth;
  if (x->u.p.car && x->u.p.car->type == V_SYM) {
    const char* nm = x->u.p.car->u.s;
    if (strcmp(nm, "quasiquote") == 0) nd++;
    else if (strcmp(nm, "unquote") == 0 || strcmp(nm, "unquote-splicing") == 0) nd--;
  }
  /* build list of parts to append */
  Val* revparts = VNIL;
  for (Val* t = x; t && t->type == V_PAIR; t = t->u.p.cdr) {
    Val* elem = t->u.p.car;
    int is_splice = (elem && elem->type == V_PAIR && elem->u.p.car && elem->u.p.car->type == V_SYM &&
                     strcmp(elem->u.p.car->u.s, "unquote-splicing") == 0 && depth == 1);
    Val* part;
    if (is_splice) {
      part = ts_eval(elem->u.p.cdr->u.p.car, env);
      if (part->type != V_PAIR) part = mkpair(part, VNIL); /* ensure list */
    } else {
      Val* proc = qq_eval(elem, nd, env);
      part = mkpair(proc, VNIL);
    }
    revparts = mkpair(part, revparts);
  }
  /* reverse revparts */
  Val* parts = VNIL;
  for (Val* t = revparts; t && t->type == V_PAIR; t = t->u.p.cdr) {
    parts = mkpair(t->u.p.car, parts);
  }
  /* fold append */
  Val* result = VNIL;
  for (Val* t = parts; t && t->type == V_PAIR; t = t->u.p.cdr) {
    Val* arg = mkpair(result, mkpair(t->u.p.car, VNIL));
    result = prim_append(arg, env);
  }
  /* handle improper tail if x's cdr not nil and not pair? x is pair; if original tail not list, append tail quoted */
  /* If x has non-pair tail, append tail value */
  /* x is pair; check if x->u.p.cdr is not pair and not nil */
  /* We already consumed via loop; if tail non-pair, need append */
  /* Determine tail: walk x */
  Val* tail = x;
  while (tail && tail->type == V_PAIR) tail = tail->u.p.cdr;
  if (tail && tail->type != V_NIL && tail != VNIL) {
    /* append (list tail) */
    Val* arg = mkpair(result, mkpair(mkpair(tail, VNIL), VNIL));
    result = prim_append(arg, env);
  }
  return result;
}
