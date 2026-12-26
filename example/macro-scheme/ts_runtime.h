#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#ifndef TS_RUNTIME_H
#define TS_RUNTIME_H

/* nwcc ランタイム (RdFp / ErrorFlg / FilePointSave ...) の宣言 */
#include "nwcc.h"
#include "nwcclex.h"

#include <math.h>
#include <setjmp.h>
#include <stdarg.h>

/* ------------------------------------------------------------------
 * 値と環境 -- ts_parser.c と ts_runtime.c で共有する型
 * ------------------------------------------------------------------ */
typedef struct Val Val;
typedef struct Env Env;

typedef enum {
  V_NIL, V_BOOL, V_NUM, V_SYM, V_STR, V_CHAR, V_PAIR, V_VEC, V_PROC, V_PORT, V_VOID, V_EOF
} VType;

struct Val {
  VType type;
  union {
    int b;
    double n;
    char* s;
    int ch;
    struct { Val* car; Val* cdr; } p;
    struct { int len; Val** items; } v;
    struct { int is_prim; int is_macro; Val* (*prim)(Val*, Env*); Val* params; Val* body; Env* env; char* name; } proc;
    FILE* port;
  } u;
};

struct Env {
  char** names;
  Val** vals;
  int n;
  int cap;
  Env* parent;
};

/* 共有グローバル (定義は ts_runtime.c) */
extern Val* VNIL;
extern Val* VTRUE;
extern Val* VFALSE;
extern Val* VVOID;
extern Env* ts_global_env;
extern FILE* ts_in;
extern FILE* ts_out;
extern jmp_buf ts_jmp;
extern int ts_throwing;
extern int ts_eof;

/* ts_runtime.c が提供し ts_parser.c から使う関数 */
Val* mkstr(const char* s);
Val* mkchar(int c);
Val* mknum(double n);
Val* mksym(const char* s);
Val* mkvec(int n);
Val* mkpair(Val* a, Val* b);
int is_nil(Val* v);
void ts_error(const char* fmt, ...);
Val* ts_eval(Val* expr, Env* env);
void ts_write_val(Val* v, FILE* f, int display);
void init_constants(void);
Env* make_env(Env* parent);

/* ガベージコレクション (ts_runtime.c) と ts_parser.c 側のルート走査 */
void ts_gc_set_stack_bottom(void* addr);
void ts_parser_gc_scan(void (*visit)(void*));
void install_prims(Env* env);
Val* prim_load(Val* args, Env* env);
int ts_paren_depth(const char* s);
int ts_blank_line(const char* s);

/* 旧ドライバ (互換用) */
void RunScheme(void);

#endif  /* TS_RUNTIME_H */
