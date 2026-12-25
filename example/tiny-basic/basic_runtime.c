/*
 * basic_runtime.c - tiny-basic インタプリタ・ランタイム (nwcc example)
 *
 * tiny-basic.n の EBNF 規則から生成されたパーサがトークン列を読み、
 * 各アクションが実行ノード (AST) を組み立て、このランタイムが解釈実行する。
 * BkMain がファイル実行 / REPL のループを担う。
 *
 * 値は double / char* の 2 種類。配列は多次元 (数次元の添字を平坦化)。
 * エラーは bk_error() が longjmp し、BkMain が行単位で復帰する。
 */
#include "basic_runtime.h"
#include <strings.h>
#include <time.h>
#include <stdint.h>
#include <errno.h>
#include <unistd.h>
#include <sys/select.h>
#include <sys/time.h>
#include <termios.h>
#include <signal.h>

#ifndef BK_RUNTIME_C
#define BK_RUNTIME_C

/* キーエコー抑止: inkey 初回呼び出し時に端末を raw にし、終了時
 * (通常終了 / Ctrl-C) に元の設定へ戻す。read のたびに ECHO を
 * 戻すと矢印キーの ESC [ D/C が画面に出るため、実行中は維持する。 */
static struct termios bk_term_orig;
static int bk_term_ready = 0;

static void bk_term_restore(void) {
  if (bk_term_ready) {
    tcsetattr(STDIN_FILENO, TCSANOW, &bk_term_orig);
    bk_term_ready = 0;
  }
}

static void bk_term_sigint(int sig) {
  (void)sig;
  bk_term_restore();
  signal(SIGINT, SIG_DFL);
  raise(SIGINT);
}

static void bk_term_raw(void) {
  struct termios t;
  if (bk_term_ready || !isatty(STDIN_FILENO)) return;
  if (tcgetattr(STDIN_FILENO, &bk_term_orig) != 0) return;
  t = bk_term_orig;
  t.c_lflag &= ~(tcflag_t)(ICANON | ECHO);
  t.c_cc[VMIN] = 0;
  t.c_cc[VTIME] = 0;
  if (tcsetattr(STDIN_FILENO, TCSANOW, &t) == 0) {
    bk_term_ready = 1;
    atexit(bk_term_restore);
    signal(SIGINT, bk_term_sigint);
  }
}

#define BK_TOKLEN   4096
#define BK_NAME     512
#define BK_MAXVAR   4096
#define BK_MAXARR   1024
#define BK_MAXLIST  256
#define BK_MAXDIM   16

/* パーサ 상태 (アクションからも参照するため前方宣言) */
static const char* tok = "";
static int tok_line = 0;
static int tok_kind = 0;

/* ======================================================================
 * エラー処理
 * ==================================================================== */

static jmp_buf bk_jmp;
static int     bk_jmp_ok = 0;
static int     bk_line = 0;

static void bk_error(const char* fmt, ...) {
  va_list ap;
  fprintf(stderr, "# %d : error... ", bk_line);
  va_start(ap, fmt);
  vfprintf(stderr, fmt, ap);
  va_end(ap);
  fprintf(stderr, "\n");
  if (bk_jmp_ok) longjmp(bk_jmp, 1);
  exit(1);
}

/* ======================================================================
 * 値・変数・配列
 * ==================================================================== */

typedef enum { V_NUM, V_STR } VType;
typedef struct { VType t; double num; char* str; } Value;

typedef struct {
  char* name;
  int is_str;
  double num;
  char* str;
} BkVar;

typedef struct {
  char* name;
  int is_str;
  int ndim;
  int dims[BK_MAXDIM];
  double* nums;
  char** strs;
  size_t total;
} BkArr;

static BkVar bk_vars[BK_MAXVAR];
static int   bk_nvars = 0;
static BkArr bk_arrs[BK_MAXARR];
static int   bk_narrs = 0;

/* SplitMix64 系の 64 ビット疑似乱数: [0,1) を返す */
static uint64_t bk_rng_state = 0x9e3779b97f4a7c15ULL;
static void bk_rng_init(void) {
  uint64_t s = (uint64_t)time(NULL);
  s ^= (uint64_t)(uintptr_t)&bk_rng_state << 32;
  bk_rng_state = s ? s : 0x9e3779b97f4a7c15ULL;
}
static double bk_rnd(void) {
  uint64_t z = (bk_rng_state += 0x9e3779b97f4a7c15ULL);
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
  z = z ^ (z >> 31);
  return (double)(z >> 11) * (1.0 / 9007199254740992.0);
}

/* 指定秒数 (小数可) だけ停止する。割り込みで途中復帰したら残りを寝る。 */
static void bk_sleep(double sec) {
  struct timespec ts;
  long long ns;
  if (!(sec > 0)) return;
  ns = (long long)(sec * 1000000000.0);
  if (ns < 0) ns = 0;
  ts.tv_sec = (time_t)(ns / 1000000000LL);
  ts.tv_nsec = (long)(ns % 1000000000LL);
  while (nanosleep(&ts, &ts) != 0 && errno == EINTR) { }
}


/* キー入力: 押されていれば ASCII コード (0-255)、なければ -1 を返す (非ブロック)。
 * 初回呼び出しで raw モードに切り替え、実行中は ECHO を戻さない。 */
static double bk_inkey(void) {
  int fd = STDIN_FILENO;
  fd_set rds;
  struct timeval tv;
  struct termios oldt, t;
  int have_old = 0;
  unsigned char c = 0;

  bk_term_raw();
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
  ssize_t r = -1;
  if (select(fd + 1, &rds, NULL, NULL, &tv) > 0) r = read(fd, &c, 1);
  if (have_old) tcsetattr(fd, TCSANOW, &oldt);
  if (r == 1) return (double)c;
  return -1.0;
}

static int bk_str_ends_with_dollar(const char* s) {
  size_t n = strlen(s);
  return n > 0 && s[n - 1] == '$';
}

static BkVar* bk_find_var(const char* name) {
  for (int i = 0; i < bk_nvars; i++)
    if (strcmp(bk_vars[i].name, name) == 0) return &bk_vars[i];
  return NULL;
}

static BkVar* bk_get_var(const char* name) {
  BkVar* v = bk_find_var(name);
  if (v) return v;
  if (bk_nvars >= BK_MAXVAR) bk_error("too many variables");
  v = &bk_vars[bk_nvars++];
  v->name = strdup(name);
  v->is_str = bk_str_ends_with_dollar(name);
  v->num = 0;
  v->str = strdup("");
  return v;
}

static BkArr* bk_find_arr(const char* name) {
  for (int i = 0; i < bk_narrs; i++)
    if (strcmp(bk_arrs[i].name, name) == 0) return &bk_arrs[i];
  return NULL;
}

static Value bk_num(double n) { Value v; v.t = V_NUM; v.num = n; v.str = NULL; return v; }
static Value bk_strval(const char* s) { Value v; v.t = V_STR; v.num = 0; v.str = strdup(s ? s : ""); return v; }

static double bk_truth(Value v) {
  if (v.t == V_STR) return v.str && v.str[0] ? 1 : 0;
  return v.num != 0;
}

/* ======================================================================
 * AST
 * ==================================================================== */

typedef struct Expr Expr;
typedef struct Stmt Stmt;
typedef struct { Stmt** v; int n, cap; } StmtList;

enum { EX_NUM, EX_STR, EX_VAR, EX_ARR, EX_RND, EX_INKEY, EX_UN, EX_BIN };
enum { OP_ADD, OP_SUB, OP_MUL, OP_DIV, OP_LT, OP_GT, OP_LE, OP_GE, OP_EQ, OP_NE, OP_AND, OP_OR, OP_NOT };

struct Expr {
  int kind;
  double num;
  char* str;
  char* name;
  Expr** idx; int nidx, capidx;
  int op;
  Expr* l;
  Expr* r;
};

typedef struct { Expr* e; int comma; } BkPItem;

enum { NK_ASSIGN, NK_DIM, NK_PRINT, NK_INPUT, NK_CLR, NK_SLEEP, NK_IF, NK_WHILE, NK_FOR };

struct Stmt {
  int kind;
  int line;
  char* name;
  int is_str;
  Expr** idx; int nidx, capidx;
  Expr* e;              /* 代入値 / 条件 */
  Expr* start; Expr* limit; Expr* step;
  BkPItem* items; int nitems, capitems;
  StmtList* body;
  StmtList* body2;
};

static StmtList* bk_new_list(void) {
  StmtList* l = (StmtList*)malloc(sizeof(StmtList));
  l->v = NULL; l->n = 0; l->cap = 0;
  return l;
}
static void bk_list_add(StmtList* l, Stmt* s) {
  if (l->n == l->cap) { l->cap = l->cap ? l->cap * 2 : 8; l->v = (Stmt**)realloc(l->v, l->cap * sizeof(Stmt*)); }
  l->v[l->n++] = s;
}
static Stmt* bk_new_stmt(int kind, int line) {
  Stmt* s = (Stmt*)calloc(1, sizeof(Stmt));
  s->kind = kind; s->line = line;
  return s;
}
static Expr* bk_new_expr(int kind) {
  Expr* e = (Expr*)calloc(1, sizeof(Expr));
  e->kind = kind;
  return e;
}
static void bk_add_idx(Expr*** arr, int* n, int* cap, Expr* e) {
  if (*n == *cap) { *cap = *cap ? *cap * 2 : 4; *arr = (Expr**)realloc(*arr, *cap * sizeof(Expr*)); }
  (*arr)[(*n)++] = e;
}

/* ======================================================================
 * 構築状態
 * ==================================================================== */

static StmtList* bk_cur = NULL;
static StmtList* bk_list_stack[BK_MAXLIST];
static int bk_list_depth = 0;
static Stmt* bk_open[BK_MAXLIST];
static int bk_open_depth = 0;
static int bk_block_depth = 0;
static int bk_paren_depth = 0;

static void bk_push_list(void) {
  if (bk_list_depth >= BK_MAXLIST) bk_error("block nesting too deep");
  bk_list_stack[bk_list_depth++] = bk_cur;
  bk_cur = bk_new_list();
}
static StmtList* bk_pop_list(void) {
  StmtList* l = bk_cur;
  bk_cur = bk_list_stack[--bk_list_depth];
  return l;
}
static void bk_open_push(Stmt* s) {
  if (bk_open_depth >= BK_MAXLIST) bk_error("block nesting too deep");
  bk_open[bk_open_depth++] = s;
}
static Stmt* bk_open_pop(void) { return bk_open[--bk_open_depth]; }
static Stmt* bk_open_top(void) { return bk_open[bk_open_depth - 1]; }

/* 数式ビルダ */
static Expr* bk_expr = NULL;
static Expr* bk_left = NULL;
static Expr* bk_left_stack[BK_MAXLIST];
static int bk_op_stack[BK_MAXLIST];
static int bk_left_depth = 0;
static int bk_op_kind = 0;
static int bk_unary_kind = 0;
static int bk_unary_stack[BK_MAXLIST];
static int bk_unary_nops[BK_MAXLIST];
static int bk_unary_ops[BK_MAXLIST][8];
static int bk_unary_depth = 0;
static char bk_name[BK_NAME];
static char bk_target_name[BK_NAME];
static char bk_for_name[BK_NAME];
/* 式の中の識別子名と配列参照の構築状態 (入れ子添字でも壊れないように) */
static char bk_expr_name[BK_NAME];
static int  bk_expr_had_array = 0;
typedef struct {
  char name[BK_NAME];
  Expr** idx; int nidx, capidx;
} BkExprCtx;
static BkExprCtx bk_expr_ctx[BK_MAXLIST];
static int bk_expr_ctx_depth = 0;
static int bk_target_is_str = 0;
static Expr** bk_idx = NULL;
static int bk_nidx = 0, bk_capidx = 0;
static int bk_have_array = 0;

static Expr* bk_mkbin(int op, Expr* l, Expr* r) {
  Expr* e = bk_new_expr(EX_BIN);
  e->op = op; e->l = l; e->r = r;
  return e;
}

/* ---------- 数式アクション ---------- */

void BkExprNum(void) { bk_expr = bk_new_expr(EX_NUM); bk_expr->num = strtod(tok, NULL); }
void BkExprStr(void) { bk_expr = bk_new_expr(EX_STR); bk_expr->str = strdup(tok); }
void BkExprRnd(void) { bk_expr = bk_new_expr(EX_RND); }
void BkExprInkey(void) { bk_expr = bk_new_expr(EX_INKEY); }
void BkExprVar(void) { bk_expr = bk_new_expr(EX_VAR); bk_expr->name = strdup(tok); }

void BkExprName(void) {
  strncpy(bk_expr_name, tok, BK_NAME - 1);
  bk_expr_name[BK_NAME - 1] = '\0';
  bk_expr_had_array = 0;
}
void BkExprArrayBegin(void) {
  if (bk_expr_ctx_depth >= BK_MAXLIST) bk_error("subscript nesting too deep");
  BkExprCtx* c = &bk_expr_ctx[bk_expr_ctx_depth++];
  strncpy(c->name, bk_expr_name, BK_NAME - 1);
  c->name[BK_NAME - 1] = '\0';
  c->idx = bk_idx; c->nidx = bk_nidx; c->capidx = bk_capidx;
  bk_expr_had_array = 1;   /* この識別子は配列参照として確定 */
  bk_idx = NULL; bk_nidx = 0; bk_capidx = 0;
}
void BkExprIndex(void) { bk_add_idx(&bk_idx, &bk_nidx, &bk_capidx, bk_expr); }
void BkExprArrayEnd(void) {
  BkExprCtx* c = &bk_expr_ctx[bk_expr_ctx_depth - 1];
  Expr* e = bk_new_expr(EX_ARR);
  e->name = strdup(c->name);
  e->nidx = bk_nidx;
  e->idx = (Expr**)malloc((bk_nidx ? bk_nidx : 1) * sizeof(Expr*));
  for (int i = 0; i < bk_nidx; i++) e->idx[i] = bk_idx[i];
  bk_expr = e;
  free(bk_idx);
  bk_idx = c->idx; bk_nidx = c->nidx; bk_capidx = c->capidx;
  bk_expr_ctx_depth--;
  bk_expr_had_array = 1;   /* 添字内の識別子で 0 にされても配列参照として確定 */
}
void BkExprFinishName(void) {
  if (!bk_expr_had_array) {
    Expr* e = bk_new_expr(EX_VAR);
    e->name = strdup(bk_expr_name);
    bk_expr = e;
  }
}

void BkLeftSet(void) {
  bk_left_stack[bk_left_depth] = bk_left;
  bk_op_stack[bk_left_depth] = bk_op_kind;
  bk_left_depth++;
  bk_left = bk_expr;
}
void BkLeftRestore(void) {
  bk_left_depth--;
  bk_left = bk_left_stack[bk_left_depth];
  bk_op_kind = bk_op_stack[bk_left_depth];
}
void BkOpSet(void) { /* マッチャが bk_op_kind を設定済み */ }
void BkCombine(void) { bk_expr = bk_mkbin(bk_op_kind, bk_left, bk_expr); bk_left = bk_expr; }
void BkUnarySet(void) { /* BkUnaryOp が bk_unary_kind を設定する */ }
void BkUnaryApply(void) {
  int d = bk_unary_depth - 1;
  if (d >= 0) {
    for (int i = bk_unary_nops[d] - 1; i >= 0; i--) {
      Expr* e = bk_new_expr(EX_UN);
      e->op = bk_unary_ops[d][i]; e->l = bk_expr;
      bk_expr = e;
    }
    bk_unary_kind = bk_unary_stack[d];
    bk_unary_depth--;
  } else {
    bk_unary_kind = 0;
  }
}

/* ---------- 文アクション ---------- */

void BkNoop(void) { }

void BkClrStmt(void) {
  Stmt* s = bk_new_stmt(NK_CLR, tok_line);
  bk_list_add(bk_cur, s);
}

void BkSleepEnd(void) {
  Stmt* s = bk_new_stmt(NK_SLEEP, tok_line);
  s->e = bk_expr;
  bk_list_add(bk_cur, s);
}

void BkIfBegin(void) {
  Stmt* s = bk_new_stmt(NK_IF, tok_line);
  bk_list_add(bk_cur, s);
  bk_open_push(s);
  bk_push_list();
  bk_block_depth++;
}
static int bk_if_else_stack[BK_MAXLIST];
void BkIfCond(void) { bk_open_top()->e = bk_expr; }
void BkIfThen(void) { bk_if_else_stack[bk_open_depth - 1] = 0; }
void BkIfElse(void) {
  Stmt* s = bk_open_top();
  s->body = bk_pop_list();
  bk_push_list();
  bk_if_else_stack[bk_open_depth - 1] = 1;
}
void BkIfEnd(void) {
  Stmt* s = bk_open_pop();
  StmtList* last = bk_pop_list();
  if (bk_if_else_stack[bk_open_depth]) s->body2 = last;
  else                                 s->body = last;
  bk_block_depth--;
}

void BkWhileBegin(void) {
  Stmt* s = bk_new_stmt(NK_WHILE, tok_line);
  bk_list_add(bk_cur, s);
  bk_open_push(s);
  bk_push_list();
  bk_block_depth++;
}
void BkWhileCond(void) { bk_open_top()->e = bk_expr; }
void BkWhileEnd(void) {
  Stmt* s = bk_open_pop();
  s->body = bk_pop_list();
  bk_block_depth--;
}

void BkForBegin(void) {
  Stmt* s = bk_new_stmt(NK_FOR, tok_line);
  bk_list_add(bk_cur, s);
  bk_open_push(s);
  bk_push_list();
  bk_block_depth++;
}
void BkForVar(void) {
  strncpy(bk_for_name, tok, BK_NAME - 1);
  bk_for_name[BK_NAME - 1] = '\0';
  if (bk_open_depth > 0) bk_open_top()->name = strdup(tok);
  bk_name[0] = '\0';
}
void BkForStart(void) { bk_open_top()->start = bk_expr; }
void BkForLimit(void) { bk_open_top()->limit = bk_expr; }
void BkForStep(void) { bk_open_top()->step = bk_expr; }
void BkForEnd(void) {
  Stmt* s = bk_open_pop();
  if (!s->name) s->name = strdup(bk_for_name);
  s->body = bk_pop_list();
  bk_block_depth--;
}

void BkDimName(void) {
  strncpy(bk_name, tok, BK_NAME - 1);
  bk_name[BK_NAME - 1] = '\0';
  free(bk_idx); bk_idx = NULL; bk_nidx = 0; bk_capidx = 0;
  bk_have_array = 1;
}
void BkDimOpen(void) { free(bk_idx); bk_idx = NULL; bk_nidx = 0; bk_capidx = 0; }
void BkDimClose(void) {
  Stmt* s = bk_new_stmt(NK_DIM, tok_line);
  s->name = strdup(bk_name);
  s->is_str = bk_str_ends_with_dollar(bk_name);
  s->nidx = bk_nidx;
  s->idx = (Expr**)malloc((bk_nidx ? bk_nidx : 1) * sizeof(Expr*));
  for (int i = 0; i < bk_nidx; i++) s->idx[i] = bk_idx[i];
  bk_list_add(bk_cur, s);
  bk_have_array = 0;
  bk_idx = NULL; bk_nidx = 0; bk_capidx = 0;   /* AST へ所有権を移す */
}

void BkPrintBegin(void) { bk_name[0] = '\0'; }
void BkPrintItem(void) {
  Stmt* s = bk_open_top();
  if (s->nitems == s->capitems) { s->capitems = s->capitems ? s->capitems * 2 : 8; s->items = (BkPItem*)realloc(s->items, s->capitems * sizeof(BkPItem)); }
  s->items[s->nitems].e = bk_expr;
  s->items[s->nitems].comma = 0;
  s->nitems++;
}
void BkPrintSep(int comma) {
  Stmt* s = bk_open_top();
  if (s->nitems > 0) s->items[s->nitems - 1].comma = comma;
}
void BkPrintEnd(void) { Stmt* s = bk_open_pop(); bk_list_add(bk_cur, s); }

void BkTargetName(void) {
  Stmt* s = bk_new_stmt(NK_ASSIGN, tok_line);
  bk_open_push(s);
  strncpy(bk_target_name, tok, BK_NAME - 1);
  bk_target_name[BK_NAME - 1] = '\0';
  bk_target_is_str = bk_str_ends_with_dollar(bk_target_name);
  strncpy(bk_name, bk_target_name, BK_NAME - 1);
  bk_name[BK_NAME - 1] = '\0';
  bk_have_array = 0;
  free(bk_idx); bk_idx = NULL; bk_nidx = 0; bk_capidx = 0;
}
void BkTargetArrayBegin(void) { bk_have_array = 1; free(bk_idx); bk_idx = NULL; bk_nidx = 0; bk_capidx = 0; }
void BkTargetArrayEnd(void) {
  Stmt* s = bk_open_top();
  s->nidx = bk_nidx;
  s->idx = (Expr**)malloc((bk_nidx ? bk_nidx : 1) * sizeof(Expr*));
  for (int i = 0; i < bk_nidx; i++) s->idx[i] = bk_idx[i];
  bk_idx = NULL; bk_nidx = 0; bk_capidx = 0;   /* AST へ所有権を移す */
}
void BkAssignEnd(void) {
  Stmt* s = bk_open_pop();
  s->name = strdup(bk_target_name);
  s->is_str = bk_target_is_str;
  s->e = bk_expr;
  bk_list_add(bk_cur, s);
}

/* PRINT / 代入ターゲット用のノードを開始するアクション */
void BkPrintStart(void) {
  Stmt* s = bk_new_stmt(NK_PRINT, tok_line);
  bk_open_push(s);
}
void BkTargetStart(void) {
  Stmt* s = bk_new_stmt(NK_ASSIGN, tok_line);
  bk_open_push(s);
}
void BkInputEnd(void) {
  Stmt* s = bk_new_stmt(NK_INPUT, tok_line);
  s->name = strdup(tok);
  s->is_str = bk_str_ends_with_dollar(tok);
  bk_list_add(bk_cur, s);
}

/* ======================================================================
 * トークナイザ
 * ==================================================================== */

enum { TK_KW, TK_ID, TK_STRID, TK_NUM, TK_STR, TK_SYM };
typedef struct { char* text; int line; long pos; int kind; } Tok;
static Tok* toks = NULL;
static int ntoks = 0, tokcap = 0;

static const char* bk_keywords[] = {
  "rem", "end", "endif", "if", "then", "else", "while", "wend",
  "for", "to", "step", "next", "print", "input", "dim", "let",
  "and", "or", "not", "rnd", "inkey", "clr", "sleep", NULL
};
static int bk_is_kw(const char* s) {
  for (int i = 0; bk_keywords[i]; i++) if (strcasecmp(s, bk_keywords[i]) == 0) return 1;
  return 0;
}

static void bk_tok_add(const char* text, int line, long pos, int kind) {
  if (ntoks == tokcap) { tokcap = tokcap ? tokcap * 2 : 256; toks = (Tok*)realloc(toks, tokcap * sizeof(Tok)); }
  toks[ntoks].text = strdup(text);
  toks[ntoks].line = line;
  toks[ntoks].pos = pos;
  toks[ntoks].kind = kind;
  ntoks++;
}

static int bk_read_token(char* buf, int sz, int* out_line, long* out_pos, int* out_kind) {
  int c;
  for (;;) {
    c = fgetc(RdFp);
    if (c == EOF) return 0;
    if (c == '\n') { bk_line++; continue; }
    if (isspace(c)) continue;
    break;
  }
  *out_line = bk_line;
  *out_pos = ftell(RdFp) - 1;

  if (c == '\'' || c == '"') {
    int q = c, i = 0;
    for (;;) {
      int ch = fgetc(RdFp);
      if (ch == EOF) break;
      if (ch == q) {
        int c2 = fgetc(RdFp);
        if (c2 == q) { if (i < sz - 1) buf[i++] = (char)q; continue; }
        if (c2 != EOF) ungetc(c2, RdFp);
        break;
      }
      if (ch == '\\') {
        int e = fgetc(RdFp);
        if (e == EOF) break;
        char v = (char)e;
        if (e == 'n') v = '\n'; else if (e == 't') v = '\t'; else if (e == 'r') v = '\r';
        else if (e == 'e') v = '\x1b';   /* ESC */
        if (i < sz - 1) buf[i++] = v;
        continue;
      }
      if (i < sz - 1) buf[i++] = (char)ch;
    }
    buf[i] = '\0'; *out_kind = TK_STR; return 1;
  }
  if (c == '<' || c == '>') {
    buf[0] = (char)c; buf[1] = '\0';
    int c2 = fgetc(RdFp);
    if ((c == '<' && (c2 == '=' || c2 == '>')) || (c == '>' && c2 == '=')) { buf[1] = (char)c2; buf[2] = '\0'; }
    else if (c2 != EOF) ungetc(c2, RdFp);
    *out_kind = TK_SYM; return 1;
  }
  if (strchr("+-*/=(),;", c)) { buf[0] = (char)c; buf[1] = '\0'; *out_kind = TK_SYM; return 1; }
  if (isdigit(c) || c == '.') {
    int i = 0;
    if (i < sz - 1) buf[i++] = (char)c;
    for (;;) {
      int ch = fgetc(RdFp);
      if (ch == EOF) break;
      if (isdigit(ch) || ch == '.') { if (i < sz - 1) buf[i++] = (char)ch; continue; }
      if (ch == 'e' || ch == 'E') {
        if (i < sz - 1) buf[i++] = (char)ch;
        int s = fgetc(RdFp);
        if (s == '+' || s == '-') { if (i < sz - 1) buf[i++] = (char)s; }
        else if (s != EOF) ungetc(s, RdFp);
        continue;
      }
      ungetc(ch, RdFp); break;
    }
    buf[i] = '\0'; *out_kind = TK_NUM; return 1;
  }
  if (isalpha(c) || c == '_') {
    int i = 0;
    if (i < sz - 1) buf[i++] = (char)c;
    for (;;) {
      int ch = fgetc(RdFp);
      if (ch == EOF) break;
      if (isalnum(ch) || ch == '_') { if (i < sz - 1) buf[i++] = (char)ch; continue; }
      if (ch == '$') { if (i < sz - 1) buf[i++] = (char)ch; break; }
      ungetc(ch, RdFp); break;
    }
    buf[i] = '\0';
    if (strcasecmp(buf, "rem") == 0) {
      int ch; do { ch = fgetc(RdFp); } while (ch != EOF && ch != '\n');
    }
    *out_kind = strchr(buf, '$') ? TK_STRID : (bk_is_kw(buf) ? TK_KW : TK_ID);
    return 1;
  }
  buf[0] = (char)c; buf[1] = '\0'; *out_kind = TK_SYM; return 1;
}

static void bk_read_all_tokens(void) {
  char buf[BK_TOKLEN];
  int line, kind; long pos;
  while (bk_read_token(buf, sizeof buf, &line, &pos, &kind)) bk_tok_add(buf, line, pos, kind);
}

/* ======================================================================
 * パーサ用カーソル
 * ==================================================================== */

static int ip = 0;

static void bk_sync(void) {
  if (ip >= ntoks) fseek(RdFp, 0, SEEK_END);
  else fseek(RdFp, toks[ip].pos, SEEK_SET);
}
static int bk_peek(int off) {
  int j = ip + off;
  if (j >= ntoks) return -1;
  tok = toks[j].text; tok_line = toks[j].line; tok_kind = toks[j].kind;
  return 0;
}
static int bk_next(void) {
  if (ip >= ntoks) return -1;
  tok = toks[ip].text; tok_line = toks[ip].line; tok_kind = toks[ip].kind;
  ip++;
  bk_sync();
  return 0;
}
static int bk_match_kw(const char* kw) {
  if (bk_peek(0) != 0) return -1;
  if (tok_kind != TK_KW || strcasecmp(tok, kw) != 0) return -1;
  return bk_next();
}
static int bk_match_sym(const char* s) {
  if (bk_peek(0) != 0) return -1;
  if (tok_kind != TK_SYM || strcmp(tok, s) != 0) return -1;
  return bk_next();
}

/* ---------- トークン・マッチャ ---------- */

int BkRem(void)     { return bk_match_kw("rem"); }
int BkIf(void)      { return bk_match_kw("if"); }
int BkThen(void)    { return bk_match_kw("then"); }
int BkElse(void)    { return bk_match_kw("else"); }
int BkWhile(void)   { return bk_match_kw("while"); }
int BkWend(void)    { return bk_match_kw("wend"); }
int BkFor(void)     { return bk_match_kw("for"); }
int BkTo(void)      { return bk_match_kw("to"); }
int BkStep(void)    { return bk_match_kw("step"); }
int BkNext(void)    { return bk_match_kw("next"); }
int BkPrint(void)   { return bk_match_kw("print"); }
int BkInput(void)   { return bk_match_kw("input"); }
int BkDim(void)     { return bk_match_kw("dim"); }
int BkLet(void)     { return bk_match_kw("let"); }

int BkRnd(void) {
  /* rnd / rnd() の両方を許す (0 引数) */
  if (bk_match_kw("rnd") != 0) return -1;
  if (bk_peek(0) == 0 && tok_kind == TK_SYM && strcmp(tok, "(") == 0) {
    long save = ftell(RdFp);
    int ip_save = ip;
    bk_next();  /* ( */
    if (bk_peek(0) == 0 && tok_kind == TK_SYM && strcmp(tok, ")") == 0) {
      bk_next();  /* ) */
      return 0;
    }
    /* 空でない括弧は rnd ではない (配列等へ戻す) */
    fseek(RdFp, save, SEEK_SET);
    ip = ip_save;
    bk_sync();
  }
  return 0;
}
int BkInkey(void) {
  /* inkey / inkey() の両方を許す (0 引数) */
  if (bk_match_kw("inkey") != 0) return -1;
  if (bk_peek(0) == 0 && tok_kind == TK_SYM && strcmp(tok, "(") == 0) {
    long save = ftell(RdFp);
    int ip_save = ip;
    bk_next();  /* ( */
    if (bk_peek(0) == 0 && tok_kind == TK_SYM && strcmp(tok, ")") == 0) {
      bk_next();  /* ) */
      return 0;
    }
    fseek(RdFp, save, SEEK_SET);
    ip = ip_save;
    bk_sync();
  }
  return 0;
}
int BkClr(void)     { return bk_match_kw("clr"); }
int BkSleep(void)   { return bk_match_kw("sleep"); }

int BkEnd(void) {
  if (bk_block_depth > 0) return -1;
  if (bk_peek(0) != 0) return -1;
  if (tok_kind != TK_KW || strcasecmp(tok, "end") != 0) return -1;
  if (bk_peek(1) == 0 && tok_kind == TK_KW && strcasecmp(tok, "if") == 0) {
    /* "end if" は BkEndIf に任せる */
    return -1;
  }
  return bk_next();
}

int BkEndIf(void) {
  if (bk_peek(0) != 0) return -1;
  if (tok_kind != TK_KW) return -1;
  if (strcasecmp(tok, "endif") == 0) return bk_next();
  if (strcasecmp(tok, "end") != 0) return -1;
  if (bk_peek(1) != 0 || tok_kind != TK_KW || strcasecmp(tok, "if") != 0) return -1;
  bk_next();  /* end */
  bk_next();  /* if */
  return 0;
}

int BkOpenParen(void) {
  if (bk_match_sym("(") != 0) return -1;
  bk_paren_depth++;
  return 0;
}
int BkCloseParen(void) {
  if (bk_match_sym(")") != 0) return -1;
  if (bk_paren_depth > 0) bk_paren_depth--;
  return 0;
}
int BkComma(void) {
  if (bk_paren_depth <= 0) return -1;
  return bk_match_sym(",");
}
int BkPrintComma(void) {
  if (bk_paren_depth != 0) return -1;
  return bk_match_sym(",");
}
int BkSemi(void) {
  if (bk_paren_depth != 0) return -1;
  return bk_match_sym(";");
}
int BkAssign(void) { return bk_match_sym("="); }

int BkCmpOp(void) {
  if (bk_peek(0) != 0) return -1;
  if (tok_kind != TK_SYM) return -1;
  if (strcmp(tok, "==") == 0) bk_op_kind = OP_EQ;
  else if (strcmp(tok, "<>") == 0) bk_op_kind = OP_NE;
  else if (strcmp(tok, "<=") == 0) bk_op_kind = OP_LE;
  else if (strcmp(tok, ">=") == 0) bk_op_kind = OP_GE;
  else if (strcmp(tok, "<") == 0) bk_op_kind = OP_LT;
  else if (strcmp(tok, ">") == 0) bk_op_kind = OP_GT;
  else if (strcmp(tok, "=") == 0) bk_op_kind = OP_EQ;
  else return -1;
  return bk_next();
}
int BkAddOp(void) {
  if (bk_peek(0) != 0) return -1;
  if (tok_kind == TK_SYM && strcmp(tok, "+") == 0) bk_op_kind = OP_ADD;
  else if (tok_kind == TK_SYM && strcmp(tok, "-") == 0) bk_op_kind = OP_SUB;
  else if (tok_kind == TK_KW && strcasecmp(tok, "or") == 0) bk_op_kind = OP_OR;
  else return -1;
  return bk_next();
}
int BkMulOp(void) {
  if (bk_peek(0) != 0) return -1;
  if (tok_kind == TK_SYM && strcmp(tok, "*") == 0) bk_op_kind = OP_MUL;
  else if (tok_kind == TK_SYM && strcmp(tok, "/") == 0) bk_op_kind = OP_DIV;
  else if (tok_kind == TK_KW && strcasecmp(tok, "and") == 0) bk_op_kind = OP_AND;
  else return -1;
  return bk_next();
}
int BkUnaryOp(void) {
  int ops[8], n = 0;
  for (;;) {
    if (bk_peek(0) != 0) break;
    int op = 0;
    if (tok_kind == TK_SYM && strcmp(tok, "+") == 0) op = OP_ADD;
    else if (tok_kind == TK_SYM && strcmp(tok, "-") == 0) op = OP_SUB;
    else if (tok_kind == TK_KW && strcasecmp(tok, "not") == 0) op = OP_NOT;
    if (!op || n >= 8) break;
    ops[n++] = op;
    bk_next();
  }
  if (bk_unary_depth >= BK_MAXLIST) return -1;
  int d = bk_unary_depth++;
  bk_unary_stack[d] = bk_unary_kind;
  bk_unary_nops[d] = n;
  for (int i = 0; i < n; i++) bk_unary_ops[d][i] = ops[i];
  bk_unary_kind = n ? ops[0] : 0;
  /* bk_op_kind は比較/二項演算子専用。ここで上書きすると
     右辺が単項のみのとき (例: if k = -1) 比較が二項演算化する。 */
  return n ? 0 : -1;
}
int BkUnaryStart(void) {
  if (bk_peek(0) != 0) return -1;
  if (tok_kind == TK_NUM || tok_kind == TK_STR || tok_kind == TK_ID ||
      tok_kind == TK_STRID) return 0;
  if (tok_kind == TK_KW && (strcasecmp(tok, "not") == 0 ||
      strcasecmp(tok, "rnd") == 0 || strcasecmp(tok, "inkey") == 0)) return 0;
  if (tok_kind == TK_SYM && (strcmp(tok, "+") == 0 || strcmp(tok, "-") == 0 ||
      strcmp(tok, "(") == 0)) return 0;
  return -1;
}
int BkNumber(void) {
  if (bk_peek(0) != 0) return -1;
  if (tok_kind != TK_NUM) return -1;
  return bk_next();
}
int BkString(void) {
  if (bk_peek(0) != 0) return -1;
  if (tok_kind != TK_STR) return -1;
  return bk_next();
}
int BkIdent(void) {
  if (bk_peek(0) != 0) return -1;
  if (tok_kind != TK_ID) return -1;
  return bk_next();
}
int BkStrIdent(void) {
  if (bk_peek(0) != 0) return -1;
  if (tok_kind != TK_STRID) return -1;
  return bk_next();
}
int BkIdentAny(void) {
  if (bk_peek(0) != 0) return -1;
  if (tok_kind != TK_ID && tok_kind != TK_STRID) return -1;
  return bk_next();
}
int BkAssignTarget(void) {
  bk_peek(0);
  if (tok_kind == TK_KW && strcasecmp(tok, "let") == 0) bk_next();
  bk_peek(0);
  if (tok_kind != TK_ID && tok_kind != TK_STRID) return -1;
  return bk_next();
}

/* ======================================================================
 * 実行器
 * ==================================================================== */

static Value bk_eval(Expr* e);

static void bk_exec_list(StmtList* l);

static size_t bk_flat_index(BkArr* a, Expr** idx, int nidx) {
  if (nidx > a->ndim) bk_error("too many subscripts");
  size_t k = 0, mul = 1;
  for (int d = 0; d < a->ndim; d++) {
    long i = 0;
    if (d < nidx) { Value v = bk_eval(idx[d]); i = (long)(v.t == V_NUM ? v.num : 0); }
    if (i < 0) i = 0;
    if (i >= a->dims[d]) i = a->dims[d] - 1;
    k += (size_t)i * mul;
    mul *= (size_t)a->dims[d];
  }
  return k;
}

static Value bk_eval(Expr* e) {
  if (!e) return bk_num(0);
  switch (e->kind) {
    case EX_NUM: return bk_num(e->num);
    case EX_STR: return bk_strval(e->str);
    case EX_RND: return bk_num(bk_rnd());
    case EX_INKEY: return bk_num(bk_inkey());
    case EX_VAR: {
      BkVar* v = bk_get_var(e->name);
      if (v->is_str) return bk_strval(v->str);
      return bk_num(v->num);
    }
    case EX_ARR: {
      BkArr* a = bk_find_arr(e->name);
      if (!a) bk_error("array not dimensioned: %s", e->name);
      size_t i = bk_flat_index(a, e->idx, e->nidx);
      if (a->is_str) return bk_strval(a->strs[i] ? a->strs[i] : "");
      return bk_num(a->nums[i]);
    }
    case EX_UN: {
      Value v = bk_eval(e->l);
      if (e->op == OP_NOT) return bk_num(!bk_truth(v));
      if (e->op == OP_SUB) return bk_num(-(v.t == V_NUM ? v.num : atof(v.str)));
      return v;
    }
    case EX_BIN: {
      Value a = bk_eval(e->l), b = bk_eval(e->r);
      int op = e->op;
      if (op == OP_ADD && (a.t == V_STR || b.t == V_STR)) {
        char sa[64], sb[64];
        const char* pa = (a.t == V_STR) ? a.str : (snprintf(sa, sizeof sa, "%g", a.num), sa);
        const char* pb = (b.t == V_STR) ? b.str : (snprintf(sb, sizeof sb, "%g", b.num), sb);
        size_t n = strlen(pa) + strlen(pb) + 1;
        char* r = (char*)malloc(n);
        strcpy(r, pa); strcat(r, pb);
        Value v = bk_strval(r); free(r); return v;
      }
      double x = (a.t == V_NUM) ? a.num : atof(a.str);
      double y = (b.t == V_NUM) ? b.num : atof(b.str);
      switch (op) {
        case OP_ADD: return bk_num(x + y);
        case OP_SUB: return bk_num(x - y);
        case OP_MUL: return bk_num(x * y);
        case OP_DIV: return bk_num(y == 0 ? 0 : x / y);
        case OP_LT:  return bk_num(x < y);
        case OP_GT:  return bk_num(x > y);
        case OP_LE:  return bk_num(x <= y);
        case OP_GE:  return bk_num(x >= y);
        case OP_EQ:  return bk_num(x == y);
        case OP_NE:  return bk_num(x != y);
        case OP_AND: return bk_num(bk_truth(a) && bk_truth(b));
        case OP_OR:  return bk_num(bk_truth(a) || bk_truth(b));
        default:     return bk_num(0);
      }
    }
  }
  return bk_num(0);
}

static void bk_assign(Stmt* s, Value val) {
  if (s->nidx > 0) {
    BkArr* a = bk_find_arr(s->name);
    if (!a) bk_error("array not dimensioned: %s", s->name);
    size_t i = bk_flat_index(a, s->idx, s->nidx);
    if (a->is_str) { free(a->strs[i]); a->strs[i] = strdup(val.t == V_STR ? val.str : ""); }
    else a->nums[i] = (val.t == V_NUM) ? val.num : atof(val.str);
    return;
  }
  BkVar* v = bk_get_var(s->name);
  if (v->is_str) { free(v->str); v->str = strdup(val.t == V_STR ? val.str : ""); }
  else v->num = (val.t == V_NUM) ? val.num : atof(val.str);
}

static void bk_exec_stmt(Stmt* s) {
  bk_line = s->line;
  switch (s->kind) {
    case NK_ASSIGN: bk_assign(s, bk_eval(s->e)); break;
    case NK_DIM: {
      if (bk_find_arr(s->name)) bk_error("array already dimensioned: %s", s->name);
      if (s->nidx == 0 || s->nidx > BK_MAXDIM) bk_error("bad array dimensions");
      BkArr* a = &bk_arrs[bk_narrs++];
      a->name = strdup(s->name);
      a->is_str = s->is_str;
      a->ndim = s->nidx;
      size_t total = 1;
      for (int i = 0; i < s->nidx; i++) {
        Value v = bk_eval(s->idx[i]);
        long d = (long)(v.t == V_NUM ? v.num : atof(v.str));
        if (d < 0) d = 0;
        a->dims[i] = (int)d + 1;
        total *= (size_t)a->dims[i];
      }
      a->total = total;
      a->nums = (double*)calloc(total ? total : 1, sizeof(double));
      a->strs = (char**)calloc(total ? total : 1, sizeof(char*));
      for (size_t i = 0; i < a->total; i++) a->strs[i] = strdup("");
      break;
    }
    case NK_PRINT: {
      for (int i = 0; i < s->nitems; i++) {
        Value v = bk_eval(s->items[i].e);
        if (v.t == V_STR) printf("%s", v.str);
        else printf("%g", v.num);
        if (s->items[i].comma) printf(" ");
      }
      printf("\n");
      break;
    }
    case NK_INPUT: {
      BkVar* v = bk_get_var(s->name);
      if (v->is_str) {
        char buf[4096];
        if (fgets(buf, sizeof buf, stdin)) {
          buf[strcspn(buf, "\n")] = '\0';
          free(v->str); v->str = strdup(buf);
        }
      } else {
        double d = 0;
        if (scanf("%lf", &d) == 1) v->num = d;
      }
      break;
    }
    case NK_CLR:
      printf("\033[2J\033[H");
      fflush(stdout);
      break;
    case NK_SLEEP:
      bk_sleep(bk_eval(s->e).num);
      break;
    case NK_IF: {
      if (bk_truth(bk_eval(s->e))) bk_exec_list(s->body);
      else if (s->body2) bk_exec_list(s->body2);
      break;
    }
    case NK_WHILE: {
      while (bk_truth(bk_eval(s->e))) bk_exec_list(s->body);
      break;
    }
    case NK_FOR: {
      BkVar* v = bk_get_var(s->name);
      double start = bk_eval(s->start).num;
      double limit = bk_eval(s->limit).num;
      double step = s->step ? bk_eval(s->step).num : 1;
      if (step == 0) step = 1;
      v->num = start;
      for (;;) {
        if (step >= 0 ? v->num > limit : v->num < limit) break;
        bk_exec_list(s->body);
        v->num += step;
      }
      break;
    }
  }
}

static void bk_exec_list(StmtList* l) {
  if (!l) return;
  for (int i = 0; i < l->n; i++) bk_exec_stmt(l->v[i]);
}

static void bk_exec_root(StmtList* l) {
  if (!l) return;
  for (int i = 0; i < l->n; ) {
    Stmt* s = l->v[i];
    bk_line = s->line;
    if (setjmp(bk_jmp) != 0) {
      int L = s->line;
      while (i < l->n && l->v[i]->line == L) i++;
      continue;
    }
    bk_exec_stmt(s);
    i++;
  }
}

/* ======================================================================
 * ドライバ
 * ==================================================================== */

static int bk_repl_mode = 0;

static void bk_run_buffer(char* buf, size_t len) {
  FILE* f = fmemopen(buf, len, "r");

  bk_line = 1;
  if (setjmp(bk_jmp) != 0) {
    fclose(f); RdFp = NULL; return;
  }
  if (!f) return;
  RdFp = f;
  ntoks = 0;
  bk_read_all_tokens();

  ip = 0;
  bk_list_depth = 0;
  bk_open_depth = 0;
  bk_left_depth = 0;
  bk_unary_depth = 0;
  bk_block_depth = 0;
  bk_paren_depth = 0;
  bk_expr_ctx_depth = 0;
  bk_expr_had_array = 0;
  free(bk_idx); bk_idx = NULL; bk_nidx = 0; bk_capidx = 0;
  bk_cur = bk_new_list();
  bk_sync();
  program();
  if (ErrorFlg) {
    if (!bk_repl_mode) {
      ErrorStopBest(NwccGetErrorMsg());
    } else {
      NwccRecoverReport();
      NwccResetErrors();
    }
    fclose(f);
    RdFp = NULL;
    return;
  }
  bk_exec_root(bk_cur);

  fclose(f);
  RdFp = NULL;   /* nwcclex 側の fclose(RdFp) を回避 */
}

/* REPL の継続判定: if/while/for が閉じるまで入力を継続する */
static int bk_input_complete(const char* s, size_t len) {
  int depth = 0;
  size_t i = 0;
  while (i < len) {
    char c = s[i];
    if (c == '\'' || c == '"') {
      char q = c; i++;
      while (i < len && s[i] != q) { if (s[i] == '\\') i++; i++; }
      i++; continue;
    }
    if (isalpha(c) || c == '_') {
      size_t j = i;
      while (j < len && (isalnum((unsigned char)s[j]) || s[j] == '_' || s[j] == '$')) j++;
      size_t n = j - i;
      char w[64]; size_t m = n < 63 ? n : 63;
      memcpy(w, s + i, m); w[m] = '\0';
      if (strcasecmp(w, "if") == 0 || strcasecmp(w, "while") == 0 || strcasecmp(w, "for") == 0) depth++;
      else if (strcasecmp(w, "wend") == 0 || strcasecmp(w, "next") == 0 || strcasecmp(w, "endif") == 0) { if (depth > 0) depth--; }
      else if (strcasecmp(w, "end") == 0) {
        size_t k = j; while (k < len && isspace((unsigned char)s[k])) k++;
        if (k + 1 < len && (s[k] == 'I' || s[k] == 'i') && (s[k+1] == 'F' || s[k+1] == 'f')) { /* end if */ }
        if (depth > 0) depth--;
      }
      i = j; continue;
    }
    i++;
  }
  return depth <= 0;
}

static char* bk_slurp(FILE* fp, size_t* out_len) {
  size_t cap = 4096, len = 0;
  char* buf = (char*)malloc(cap);
  for (;;) {
    if (len + 1 >= cap) { cap *= 2; buf = (char*)realloc(buf, cap); }
    size_t n = fread(buf + len, 1, cap - len - 1, fp);
    if (n == 0) break;
    len += n;
  }
  buf[len] = '\0';
  *out_len = len;
  return buf;
}

void BkMain(void) {
  bk_jmp_ok = 1;
  bk_rng_init();
  bk_repl_mode = (RdFp == stdin);

  if (!bk_repl_mode) {
    size_t len = 0;
    char* buf = bk_slurp(RdFp, &len);
    fclose(RdFp);
    RdFp = NULL;
    if (buf && len > 0) bk_run_buffer(buf, len);
    free(buf);
    return;
  }

  printf("tiny-basic  (REPL: 終わるには EOF / Ctrl-D)\n");
  char* buf = NULL;
  size_t len = 0, cap = 0;
  for (;;) {
    printf("> ");
    fflush(stdout);
    char* line = NULL;
    size_t lcap = 0;
    ssize_t n = getline(&line, &lcap, stdin);
    if (n < 0) { free(line); break; }
    if (len + (size_t)n + 1 > cap) { cap = (len + (size_t)n + 1) * 2; buf = (char*)realloc(buf, cap); }
    memcpy(buf + len, line, (size_t)n);
    len += (size_t)n;
    buf[len] = '\0';
    free(line);
    if (bk_input_complete(buf, len)) {
      bk_run_buffer(buf, len);
      len = 0;
      if (buf) buf[0] = '\0';
    }
  }
  if (len > 0) bk_run_buffer(buf, len);
  free(buf);
  printf("\n");
}

#endif /* BK_RUNTIME_C */
