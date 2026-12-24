#include <stdio.h>
#include <ctype.h>
#include <string.h>
#include <stdlib.h>
#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <map>
#include "nwcc.h"
#include "nwcclex.h"
extern int Program();
extern int Block();
extern int Declarations();
extern int Compound();
extern int Statement();
extern int Assignment();
extern int IfStmt();
extern int WhileStmt();
extern int WriteStmt();
extern int WritelnStmt();
extern int Empty();
extern int Expr();
extern int SimpleExpr();
extern int Term();
extern int Factor();
 
int IsVarStart(void);
int Compound(void);
int IfStmt(void);
int WhileStmt(void);
int WriteStmt(void);
int WritelnStmt(void);
int Assignment(void);
void ParseStatement(void);
void ParsePascalString(char* buf, int bufsz);
void ParseWriteStmt(int nl);
int Expr(void);
int PNum(void);
int FNUM(void);
int VarRef(void);
int IsAssignStart(void);
int PaBound(long* out);

/* ---- 配列サポート: Pascal の array[lo..hi] を C の int[hi-lo+1] に変換 ---- */
typedef struct {
  char name[256];
  long lo;
  long hi;
} PasArray;

static PasArray g_pas_arrays[256];
static int g_pas_narrays = 0;

PasArray* PaFind(const char* name);
void PaAdd(const char* name, long lo, long hi);

PasArray* PaFind(const char* name) {
  int i;
  for (i = 0; i < g_pas_narrays; i++)
    if (strcmp(g_pas_arrays[i].name, name) == 0) return &g_pas_arrays[i];
  return NULL;
}

void PaAdd(const char* name, long lo, long hi) {
  if (g_pas_narrays >= 256) ErrorStop("too many arrays");
  strncpy(g_pas_arrays[g_pas_narrays].name, name, 255);
  g_pas_arrays[g_pas_narrays].name[255] = '\0';
  g_pas_arrays[g_pas_narrays].lo = lo;
  g_pas_arrays[g_pas_narrays].hi = hi;
  g_pas_narrays++;
}

int PaBound(long* out) {
  long save;
  int sign = 1;
  SkipSpace();
  save = FilePointSave();
  if (COMP("-") == 0) sign = -1;
  else FilePointResume(save);
  SkipSpace();
  if (NUM() != 0) ErrorStop("array bound must be an integer");
  *out = sign * atol(TOKEN);
  return 0;
}

/* 変数参照 / 添字付き参照をそのまま C に出力する (式の読み取りと代入先の両方で使用) */
int VarRef(void) {
  char name[256];
  long save;
  PasArray* a;
  if (ID() != 0) return -1;
  strncpy(name, TOKEN, 255);
  name[255] = '\0';
  SkipSpace();
  save = FilePointSave();
  if (COMP("[") == 0) {
    a = PaFind(name);
    fprintf(pr, "%s[(", name);
    Expr();
    fprintf(pr, ") - (%ld)]", a ? a->lo : 0);
    SkipSpace();
    if (COMP("]") != 0) ErrorStop("']' expected");
    return 0;
  }
  FilePointResume(save);
  fprintf(pr, "%s", name);
  return 0;
}

int IsAssignStart(void) {
  long save = FilePointSave();
  int c;
  SkipSpace();
  if (ID() != 0) { FilePointResume(save); return 0; }
  SkipSpace();
  c = GetChar();
  if (c == '[') {
    int depth = 1;
    while (depth > 0 && c != EOF) {
      c = GetChar();
      if (c == '[') depth++;
      else if (c == ']') depth--;
    }
    SkipSpace();
    c = GetChar();
  }
  if (c != ':') { FilePointResume(save); return 0; }
  c = GetChar();
  if (c != '=') { FilePointResume(save); return 0; }
  FilePointResume(save);
  return 1;
}


int PNum(void) {
  /* 小数リテラル: nwcclex の FNUM を使い TOKEN に格納する */
  if (FNUM() != 0) return -1;
  return 0;
}

int IsVarStart(void) {
  long save = FilePointSave();
  SkipSpace();
  int c = GetChar();
  if (!isalpha(c) && c != '_') {
    FilePointResume(save);
    return 0;
  }
  for (;;) {
    while (isalnum(c) || c == '_') {
      c = GetChar();
    }
    while (isspace(c)) c = GetChar();
    if (c == ',') {
      c = GetChar();
      while (isspace(c)) c = GetChar();
      if (!isalpha(c) && c != '_') {
        FilePointResume(save);
        return 0;
      }
      continue;
    }
    break;
  }
  int ok = (c == ':');
  FilePointResume(save);
  return ok;
}

int ParseDeclarations(void) {
  char names[64][256];
  int nnames, ni, k;
  long lo, hi;
  for (;;) {
    SkipSpace();
    if (!IsVarStart()) break;
    nnames = 0;
    for (;;) {
      if (ID() != 0) ErrorStop("identifier expected");
      if (nnames < 64) {
        strncpy(names[nnames], TOKEN, 255);
        names[nnames][255] = '\0';
      }
      nnames++;
      SkipSpace();
      long save = FilePointSave();
      if (COMP(",") == 0) {
        /* continue */
      } else {
        FilePointResume(save);
        break;
      }
    }
    SkipSpace();
    if (COMP(":") != 0) ErrorStop("':' expected");
    SkipSpace();
    if (ID() != 0) ErrorStop("type expected");
    if (strcmp(TOKEN, "array") == 0) {
      SkipSpace();
      if (COMP("[") != 0) ErrorStop("'[' expected");
      PaBound(&lo);
      SkipSpace();
      if (COMP("..") != 0) ErrorStop("'..' expected");
      PaBound(&hi);
      if (hi < lo) ErrorStop("array upper bound below lower bound");
      SkipSpace();
      if (COMP("]") != 0) ErrorStop("']' expected");
      SkipSpace();
      if (COMP("of") != 0) ErrorStop("'of' expected");
      SkipSpace();
      if (ID() != 0) ErrorStop("element type expected");
      for (k = 0; k < nnames && k < 64; k++) {
        PaAdd(names[k], lo, hi);
        fprintf(pr, "  int %s[%ld];\n", names[k], hi - lo + 1);
      }
    } else {
      for (k = 0; k < nnames && k < 64; k++)
        fprintf(pr, "  int %s;\n", names[k]);
    }
    SkipSpace();
    if (COMP(";") != 0) ErrorStop("';' expected");
  }
  return 0;
}

int PeekKeyword(const char* kw) {
  long save = FilePointSave();
  SkipSpace();
  int r = (COMP(kw) == 0);
  FilePointResume(save);
  return r;
}

void ParseStatement(void) {
  SkipSpace();
  if (PeekKeyword("begin")) {
    Compound();
    return;
  }
  if (PeekKeyword("if")) {
    IfStmt();
    return;
  }
  if (PeekKeyword("while")) {
    WhileStmt();
    return;
  }
  if (PeekKeyword("writeln")) {
    ParseWriteStmt(1);
    return;
  }
  if (PeekKeyword("write")) {
    ParseWriteStmt(0);
    return;
  }
  if (PeekKeyword("clr")) {
    COMP("clr");
    fprintf(pr, "  printf(\"\\033[2J\\033[H\"); fflush(stdout);\n");
    return;
  }
  if (PeekKeyword("sleep")) {
    COMP("sleep");
    fprintf(pr, "  _bk_sleep(");
    Expr();
    fprintf(pr, ");\n");
    return;
  }
  if (PeekKeyword("flush")) {
    COMP("flush");
    fprintf(pr, "  fflush(stdout);\n");
    return;
  }
  if (IsAssignStart()) {
    Assignment();
    return;
  }
  fprintf(pr, "  ;\n");
}

void ParsePascalString(char* buf, int bufsz) {
  SkipSpace();
  int c = GetChar();
  if (c != '\'') ErrorStop("string expected");
  int i = 0;
  for (;;) {
    c = GetChar();
    if (c == EOF) ErrorStop("unterminated string");
    if (c == '\'') {
      long save = FilePointSave();
      int c2 = GetChar();
      if (c2 == '\'') {
        if (i < bufsz - 2) { buf[i++] = '\\'; buf[i++] = '\''; }
      } else {
        FilePointResume(save);
        break;
      }
    } else {
      if (c == '\\') {
        long s3 = FilePointSave();
        int nx = GetChar();
        if (nx == 'e') {
          /* Pascal の \e -> 生成 C の \033 (ESC) */
          if (i < bufsz - 5) { buf[i++] = '\\'; buf[i++] = '0'; buf[i++] = '3'; buf[i++] = '3'; }
        } else {
          FilePointResume(s3);
          if (i < bufsz - 2) { buf[i++] = '\\'; buf[i++] = '\\'; }
        }
      } else if (c == '"') {
        if (i < bufsz - 2) { buf[i++] = '\\'; buf[i++] = '"'; }
      } else {
        if (i < bufsz - 1) buf[i++] = (char)c;
      }
    }
  }
  buf[i] = '\0';
}

void ParseWriteStmt(int nl) {
  SkipSpace();
  if (nl) {
    if (COMP("writeln") != 0) ErrorStop("writeln expected");
  } else {
    if (COMP("write") != 0) ErrorStop("write expected");
  }
  SkipSpace();
  if (COMP("(") != 0) ErrorStop("'(' expected");
  SkipSpace();
  long save = FilePointSave();
  int c = GetChar();
  FilePointResume(save);
  if (c == '\'') {
    char buf[4096];
    ParsePascalString(buf, sizeof(buf));
    if (nl) fprintf(pr, "  printf(\"%%s\\n\", \"%s\");\n", buf);
    else fprintf(pr, "  printf(\"%%s\", \"%s\");\n", buf);
  } else {
    if (nl) fprintf(pr, "  printf(\"%%g\\n\", (double)(");
    else fprintf(pr, "  printf(\"%%g\", (double)(");
    Expr();
    fprintf(pr, "));\n");
  }
  SkipSpace();
  if (COMP(")") != 0) ErrorStop("')' expected");
}

const char* InputSuffix="pas";
const char* OutputSuffix="c";
int NwccMain()
{
extern int Program();
NwccResetLexerConfig();
NwccResetErrors();
ErrorFlg=Program();
if(ErrorFlg) ErrorStopBest(NwccGetErrorMsg());
return NwccErrorCount > 0 ? 1 : 0;
}

int Program()
{
NwccDepthEnter();
NwccTraceEnter("Program");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("program");
MESG="\"program\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
extern int ID();
ErrorFlg = ID();
MESG="ID is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_1; }
ErrorFlg = COMP(";");
MESG="\";\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_1; }
NwccCommit();

             fprintf(pr, "#include <stdio.h>\n#include <stdint.h>\n");
             fprintf(pr, "#include <time.h>\n#include <errno.h>\n");
             fprintf(pr, "#include <unistd.h>\n#include <sys/select.h>\n");
             fprintf(pr, "#include <sys/time.h>\n#include <termios.h>\n");
             fprintf(pr, "#include <stdlib.h>\n#include <signal.h>\n");
             fprintf(pr, "static uint64_t _bk_rng = 0x9e3779b97f4a7c15ULL;\n");
             fprintf(pr, "static double _bk_rnd(void) {\n");
             fprintf(pr, "  uint64_t z = (_bk_rng += ");
             fprintf(pr, "0x9e3779b97f4a7c15ULL);\n");
             fprintf(pr, "  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;\n");
             fprintf(pr, "  z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;\n");
             fprintf(pr, "  z = z ^ (z >> 31);\n");
             fprintf(pr, "  return (double)(z >> 11) * (1.0 / ");
             fprintf(pr, "9007199254740992.0);\n");
             fprintf(pr, "}\nstatic void _bk_sleep(double sec) {\n");
             fprintf(pr, "  struct timespec ts;\n  long long ns;\n");
             fprintf(pr, "  if (!(sec > 0)) return;\n");
             fprintf(pr, "  ns = (long long)(sec * 1000000000.0);\n");
             fprintf(pr, "  if (ns < 0) ns = 0;\n");
             fprintf(pr, "  ts.tv_sec = (time_t)(ns / 1000000000LL);\n");
             fprintf(pr, "  ts.tv_nsec = (long)(ns %% 1000000000LL);\n");
             fprintf(pr, "  while (nanosleep(&ts, &ts) != 0 && errno == ");
             fprintf(pr, "EINTR) { }\n");
             fprintf(pr, "}\n/* キーエコー抑止: inkey 初回呼び出しで raw にし、終了時に元へ戻す。 */\n");
             fprintf(pr, "static struct termios _bk_term_orig;\n");
             fprintf(pr, "static int _bk_term_ready = 0;\n");
             fprintf(pr, "static void _bk_term_restore(void) {\n");
             fprintf(pr, "  if (_bk_term_ready) {\n");
             fprintf(pr, "    tcsetattr(0, TCSANOW, &_bk_term_orig);\n");
             fprintf(pr, "    _bk_term_ready = 0;\n  }\n");
             fprintf(pr, "}\nstatic void _bk_term_sigint(int sig) {\n");
             fprintf(pr, "  (void)sig;\n  _bk_term_restore();\n");
             fprintf(pr, "  signal(SIGINT, SIG_DFL);\n  raise(SIGINT);\n");
             fprintf(pr, "}\nstatic void _bk_term_raw(void) {\n");
             fprintf(pr, "  struct termios t;\n");
             fprintf(pr, "  if (_bk_term_ready || !isatty(0)) return;\n");
             fprintf(pr, "  if (tcgetattr(0, &_bk_term_orig) != 0) return;\n");
             fprintf(pr, "  t = _bk_term_orig;\n");
             fprintf(pr, "  t.c_lflag &= ~(tcflag_t)(ICANON | ECHO);\n");
             fprintf(pr, "  t.c_cc[VMIN] = 0;\n  t.c_cc[VTIME] = 0;\n");
             fprintf(pr, "  if (tcsetattr(0, TCSANOW, &t) == 0) {\n");
             fprintf(pr, "    _bk_term_ready = 1;\n");
             fprintf(pr, "    atexit(_bk_term_restore);\n");
             fprintf(pr, "    signal(SIGINT, _bk_term_sigint);\n  }\n");
             fprintf(pr, "}\nstatic double _bk_inkey(void) {\n");
             fprintf(pr, "  int fd = 0;\n  fd_set rds;\n");
             fprintf(pr, "  struct timeval tv;\n  struct termios oldt, t;\n");
             fprintf(pr, "  int have_old = 0;\n  unsigned char c = 0;\n");
             fprintf(pr, "  ssize_t r = -1;\n  _bk_term_raw();\n");
             fprintf(pr, "  if (isatty(fd) && tcgetattr(fd, &oldt) == 0) {\n");
             fprintf(pr, "    t = oldt;\n");
             fprintf(pr, "    t.c_lflag &= ~(tcflag_t)(ICANON | ECHO);\n");
             fprintf(pr, "    t.c_cc[VMIN] = 0;\n    t.c_cc[VTIME] = 0;\n");
             fprintf(pr, "    if (tcsetattr(fd, TCSANOW, &t) == 0) have_old ");
             fprintf(pr, "= 1;\n");
             fprintf(pr, "  }\n  FD_ZERO(&rds);\n");
             fprintf(pr, "  FD_SET(fd, &rds);\n  tv.tv_sec = 0;\n");
             fprintf(pr, "  tv.tv_usec = 0;\n");
             fprintf(pr, "  if (select(fd + 1, &rds, NULL, NULL, &tv) > 0) ");
             fprintf(pr, "r = read(fd, &c, 1);\n");
             fprintf(pr, "  if (have_old) tcsetattr(fd, TCSANOW, &oldt);\n");
             fprintf(pr, "  return r == 1 ? (double)c : -1.0;\n}\n");
             fprintf(pr, "int main(void)\n{\n");
             fprintf(pr, "  _bk_rng ^= (uint64_t)time(NULL);\n");
          
extern int Block();
ErrorFlg = Block();
MESG="Block is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_1; }
ErrorFlg = COMP(".");
MESG="\".\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_1; }
NwccCommit();
 fprintf(pr, "  return 0;\n}\n"); 
}
_nwcc_seq_end_1: ;
}
NwccDepthLeave();
NwccTraceLeave("Program");
return ErrorFlg;
}

int Block()
{
NwccDepthEnter();
NwccTraceEnter("Block");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int Declarations();
ErrorFlg = Declarations();
MESG="Declarations is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
extern int Compound();
ErrorFlg = Compound();
MESG="Compound is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_2; }
}
_nwcc_seq_end_2: ;
}
NwccDepthLeave();
NwccTraceLeave("Block");
return ErrorFlg;
}

int Declarations()
{
NwccDepthEnter();
NwccTraceEnter("Declarations");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
{
long _nwcc_opt_pos = FilePointSave();
unsigned long _nwcc_opt_commit = NwccCommitCount;
ErrorFlg = 0; MESG = NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("var");
MESG="\"var\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 ParseDeclarations(); 
}
_nwcc_seq_end_4: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_opt_commit) {
NwccTraceBacktrackStep("optional", _nwcc_opt_pos);
FilePointResume(_nwcc_opt_pos);
ErrorFlg = 0; MESG = NULL;
}
}
if(!ErrorFlg){
}
_nwcc_seq_end_3: ;
}
NwccDepthLeave();
NwccTraceLeave("Declarations");
return ErrorFlg;
}

int Compound()
{
NwccDepthEnter();
NwccTraceEnter("Compound");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("begin");
MESG="\"begin\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 fprintf(pr, "  {\n"); 
extern int Statement();
ErrorFlg = Statement();
MESG="Statement is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_5; }
{
int _nwcc_loop_hard_fail = 0;
for (;;) {
long _nwcc_loop_pos = FilePointSave();
unsigned long _nwcc_loop_commit = NwccCommitCount;
ErrorFlg = 0; MESG = NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP(";");
MESG="\";\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
extern int Statement();
ErrorFlg = Statement();
MESG="Statement is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_6; }
}
_nwcc_seq_end_6: ;
}
if (ErrorFlg) {
 if (NwccCommitCount == _nwcc_loop_commit) {
  NwccTraceBacktrackStep("loop", _nwcc_loop_pos);
  FilePointResume(_nwcc_loop_pos);
  ErrorFlg = 0; MESG = NULL;
 } else {
  _nwcc_loop_hard_fail = 1;
 }
 break;
}
if (FilePointSave() == _nwcc_loop_pos)
 ErrorStop("endless loop occured");
}
if (!_nwcc_loop_hard_fail) { ErrorFlg = 0; MESG = NULL; }
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_5; }
ErrorFlg = COMP("end");
MESG="\"end\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_5; }
NwccCommit();
 fprintf(pr, "  }\n"); 
}
_nwcc_seq_end_5: ;
}
NwccDepthLeave();
NwccTraceLeave("Compound");
return ErrorFlg;
}

int Statement()
{
NwccDepthEnter();
NwccTraceEnter("Statement");
NwccCommit();
 ParseStatement(); 
ErrorFlg = 0;
MESG=NULL;
NwccDepthLeave();
NwccTraceLeave("Statement");
return ErrorFlg;
}

int Assignment()
{
NwccDepthEnter();
NwccTraceEnter("Assignment");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int VarRef();
ErrorFlg = VarRef();
MESG="VarRef is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
ErrorFlg = COMP(":=");
MESG="\":=\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_7; }
NwccCommit();
 fprintf(pr, " = "); 
extern int Expr();
ErrorFlg = Expr();
MESG="Expr is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_7; }
NwccCommit();
 fprintf(pr, ";\n"); 
}
_nwcc_seq_end_7: ;
}
NwccDepthLeave();
NwccTraceLeave("Assignment");
return ErrorFlg;
}

int IfStmt()
{
NwccDepthEnter();
NwccTraceEnter("IfStmt");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("if");
MESG="\"if\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 fprintf(pr, "  if ("); 
extern int Expr();
ErrorFlg = Expr();
MESG="Expr is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_8; }
ErrorFlg = COMP("then");
MESG="\"then\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_8; }
NwccCommit();
 fprintf(pr, ") {\n"); 
extern int Statement();
ErrorFlg = Statement();
MESG="Statement is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_8; }
{
long _nwcc_opt_pos = FilePointSave();
unsigned long _nwcc_opt_commit = NwccCommitCount;
ErrorFlg = 0; MESG = NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("else");
MESG="\"else\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 fprintf(pr, "  } else {\n"); 
extern int Statement();
ErrorFlg = Statement();
MESG="Statement is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_9; }
}
_nwcc_seq_end_9: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_opt_commit) {
NwccTraceBacktrackStep("optional", _nwcc_opt_pos);
FilePointResume(_nwcc_opt_pos);
ErrorFlg = 0; MESG = NULL;
}
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_8; }
NwccCommit();
 fprintf(pr, "  }\n"); 
}
_nwcc_seq_end_8: ;
}
NwccDepthLeave();
NwccTraceLeave("IfStmt");
return ErrorFlg;
}

int WhileStmt()
{
NwccDepthEnter();
NwccTraceEnter("WhileStmt");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("while");
MESG="\"while\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 fprintf(pr, "  while ("); 
extern int Expr();
ErrorFlg = Expr();
MESG="Expr is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_10; }
ErrorFlg = COMP("do");
MESG="\"do\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_10; }
NwccCommit();
 fprintf(pr, ") {\n"); 
extern int Statement();
ErrorFlg = Statement();
MESG="Statement is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_10; }
NwccCommit();
 fprintf(pr, "  }\n"); 
}
_nwcc_seq_end_10: ;
}
NwccDepthLeave();
NwccTraceLeave("WhileStmt");
return ErrorFlg;
}

int WriteStmt()
{
NwccDepthEnter();
NwccTraceEnter("WriteStmt");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("write");
MESG="\"write\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
ErrorFlg = COMP("(");
MESG="\"(\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_11; }
extern int STRINGS();
ErrorFlg = STRINGS();
MESG="STRINGS is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_11; }
NwccCommit();
 fprintf(pr, "  printf(\"%%s\", \"%s\");\n", TOKEN); 
ErrorFlg = COMP(")");
MESG="\")\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_11; }
}
_nwcc_seq_end_11: ;
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("write");
MESG="\"write\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
ErrorFlg = COMP("(");
MESG="\"(\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_12; }
NwccCommit();
 fprintf(pr, "  printf(\"%%g\", (double)("); 
extern int Expr();
ErrorFlg = Expr();
MESG="Expr is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_12; }
ErrorFlg = COMP(")");
MESG="\")\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_12; }
NwccCommit();
 fprintf(pr, "));\n"); 
}
_nwcc_seq_end_12: ;
}
}
NwccDepthLeave();
NwccTraceLeave("WriteStmt");
return ErrorFlg;
}

int WritelnStmt()
{
NwccDepthEnter();
NwccTraceEnter("WritelnStmt");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("writeln");
MESG="\"writeln\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
ErrorFlg = COMP("(");
MESG="\"(\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_13; }
extern int STRINGS();
ErrorFlg = STRINGS();
MESG="STRINGS is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_13; }
NwccCommit();
 fprintf(pr, "  printf(\"%%s\\n\", \"%s\");\n", TOKEN); 
ErrorFlg = COMP(")");
MESG="\")\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_13; }
}
_nwcc_seq_end_13: ;
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("writeln");
MESG="\"writeln\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
ErrorFlg = COMP("(");
MESG="\"(\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_14; }
NwccCommit();
 fprintf(pr, "  printf(\"%%g\\n\", (double)("); 
extern int Expr();
ErrorFlg = Expr();
MESG="Expr is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_14; }
ErrorFlg = COMP(")");
MESG="\")\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_14; }
NwccCommit();
 fprintf(pr, "));\n"); 
}
_nwcc_seq_end_14: ;
}
}
NwccDepthLeave();
NwccTraceLeave("WritelnStmt");
return ErrorFlg;
}

int Empty()
{
NwccDepthEnter();
NwccTraceEnter("Empty");
NwccCommit();
 fprintf(pr, "  ;\n"); 
ErrorFlg = 0;
MESG=NULL;
NwccDepthLeave();
NwccTraceLeave("Empty");
return ErrorFlg;
}

int Expr()
{
NwccDepthEnter();
NwccTraceEnter("Expr");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int SimpleExpr();
ErrorFlg = SimpleExpr();
MESG="SimpleExpr is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
{
long _nwcc_opt_pos = FilePointSave();
unsigned long _nwcc_opt_commit = NwccCommitCount;
ErrorFlg = 0; MESG = NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("=");
MESG="\"=\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 fprintf(pr, " == "); 
}
_nwcc_seq_end_17: ;
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("<>");
MESG="\"<>\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 fprintf(pr, " != "); 
}
_nwcc_seq_end_18: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("<=");
MESG="\"<=\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 fprintf(pr, " <= "); 
}
_nwcc_seq_end_19: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP(">=");
MESG="\">=\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 fprintf(pr, " >= "); 
}
_nwcc_seq_end_20: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("<");
MESG="\"<\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 fprintf(pr, " < "); 
}
_nwcc_seq_end_21: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP(">");
MESG="\">\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 fprintf(pr, " > "); 
}
_nwcc_seq_end_22: ;
}
}
if (ErrorFlg) {
}
if(!ErrorFlg){
extern int SimpleExpr();
ErrorFlg = SimpleExpr();
MESG="SimpleExpr is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_16; }
}
_nwcc_seq_end_16: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_opt_commit) {
NwccTraceBacktrackStep("optional", _nwcc_opt_pos);
FilePointResume(_nwcc_opt_pos);
ErrorFlg = 0; MESG = NULL;
}
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_15; }
}
_nwcc_seq_end_15: ;
}
NwccDepthLeave();
NwccTraceLeave("Expr");
return ErrorFlg;
}

int SimpleExpr()
{
NwccDepthEnter();
NwccTraceEnter("SimpleExpr");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
{
long _nwcc_opt_pos = FilePointSave();
unsigned long _nwcc_opt_commit = NwccCommitCount;
ErrorFlg = 0; MESG = NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("+");
MESG="\"+\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 fprintf(pr, "+"); 
}
_nwcc_seq_end_24: ;
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("-");
MESG="\"-\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 fprintf(pr, "-"); 
}
_nwcc_seq_end_25: ;
}
}
if (ErrorFlg && NwccCommitCount == _nwcc_opt_commit) {
NwccTraceBacktrackStep("optional", _nwcc_opt_pos);
FilePointResume(_nwcc_opt_pos);
ErrorFlg = 0; MESG = NULL;
}
}
if(!ErrorFlg){
extern int Term();
ErrorFlg = Term();
MESG="Term is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_23; }
{
int _nwcc_loop_hard_fail = 0;
for (;;) {
long _nwcc_loop_pos = FilePointSave();
unsigned long _nwcc_loop_commit = NwccCommitCount;
ErrorFlg = 0; MESG = NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("+");
MESG="\"+\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 fprintf(pr, " + "); 
}
_nwcc_seq_end_27: ;
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("-");
MESG="\"-\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 fprintf(pr, " - "); 
}
_nwcc_seq_end_28: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("or");
MESG="\"or\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 fprintf(pr, " || "); 
}
_nwcc_seq_end_29: ;
}
}
if (ErrorFlg) {
}
if(!ErrorFlg){
extern int Term();
ErrorFlg = Term();
MESG="Term is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_26; }
}
_nwcc_seq_end_26: ;
}
if (ErrorFlg) {
 if (NwccCommitCount == _nwcc_loop_commit) {
  NwccTraceBacktrackStep("loop", _nwcc_loop_pos);
  FilePointResume(_nwcc_loop_pos);
  ErrorFlg = 0; MESG = NULL;
 } else {
  _nwcc_loop_hard_fail = 1;
 }
 break;
}
if (FilePointSave() == _nwcc_loop_pos)
 ErrorStop("endless loop occured");
}
if (!_nwcc_loop_hard_fail) { ErrorFlg = 0; MESG = NULL; }
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_23; }
}
_nwcc_seq_end_23: ;
}
NwccDepthLeave();
NwccTraceLeave("SimpleExpr");
return ErrorFlg;
}

int Term()
{
NwccDepthEnter();
NwccTraceEnter("Term");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int Factor();
ErrorFlg = Factor();
MESG="Factor is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
{
int _nwcc_loop_hard_fail = 0;
for (;;) {
long _nwcc_loop_pos = FilePointSave();
unsigned long _nwcc_loop_commit = NwccCommitCount;
ErrorFlg = 0; MESG = NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("*");
MESG="\"*\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 fprintf(pr, " * "); 
}
_nwcc_seq_end_32: ;
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("div");
MESG="\"div\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 fprintf(pr, " / "); 
}
_nwcc_seq_end_33: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("mod");
MESG="\"mod\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 fprintf(pr, " %% "); 
}
_nwcc_seq_end_34: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("and");
MESG="\"and\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 fprintf(pr, " && "); 
}
_nwcc_seq_end_35: ;
}
}
if (ErrorFlg) {
}
if(!ErrorFlg){
extern int Factor();
ErrorFlg = Factor();
MESG="Factor is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_31; }
}
_nwcc_seq_end_31: ;
}
if (ErrorFlg) {
 if (NwccCommitCount == _nwcc_loop_commit) {
  NwccTraceBacktrackStep("loop", _nwcc_loop_pos);
  FilePointResume(_nwcc_loop_pos);
  ErrorFlg = 0; MESG = NULL;
 } else {
  _nwcc_loop_hard_fail = 1;
 }
 break;
}
if (FilePointSave() == _nwcc_loop_pos)
 ErrorStop("endless loop occured");
}
if (!_nwcc_loop_hard_fail) { ErrorFlg = 0; MESG = NULL; }
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_30; }
}
_nwcc_seq_end_30: ;
}
NwccDepthLeave();
NwccTraceLeave("Term");
return ErrorFlg;
}

int Factor()
{
NwccDepthEnter();
NwccTraceEnter("Factor");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("not");
MESG="\"not\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 fprintf(pr, "!("); 
extern int Factor();
ErrorFlg = Factor();
MESG="Factor is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_36; }
NwccCommit();
 fprintf(pr, ")"); 
}
_nwcc_seq_end_36: ;
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("true");
MESG="\"true\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 fprintf(pr, "1"); 
}
_nwcc_seq_end_37: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("false");
MESG="\"false\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 fprintf(pr, "0"); 
}
_nwcc_seq_end_38: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("rnd");
MESG="\"rnd\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 fprintf(pr, "_bk_rnd()"); 
}
_nwcc_seq_end_39: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("inkey");
MESG="\"inkey\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 fprintf(pr, "_bk_inkey()"); 
}
_nwcc_seq_end_40: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
extern int VarRef();
ErrorFlg = VarRef();
MESG="VarRef is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
}
_nwcc_seq_end_41: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
extern int PNum();
ErrorFlg = PNum();
MESG="PNum is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 fprintf(pr, "%s", TOKEN); 
}
_nwcc_seq_end_42: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
extern int NUM();
ErrorFlg = NUM();
MESG="NUM is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 fprintf(pr, "%s", TOKEN); 
}
_nwcc_seq_end_43: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("(");
MESG="\"(\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 fprintf(pr, "("); 
extern int Expr();
ErrorFlg = Expr();
MESG="Expr is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_44; }
NwccCommit();
 fprintf(pr, ")"); 
ErrorFlg = COMP(")");
MESG="\")\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_44; }
}
_nwcc_seq_end_44: ;
}
}
NwccDepthLeave();
NwccTraceLeave("Factor");
return ErrorFlg;
}

static void NwccCoverRegisterAll(void)
{
    NwccCoverRegister("Program");
    NwccCoverRegister("Block");
    NwccCoverRegister("Declarations");
    NwccCoverRegister("Compound");
    NwccCoverRegister("Statement");
    NwccCoverRegister("Assignment");
    NwccCoverRegister("IfStmt");
    NwccCoverRegister("WhileStmt");
    NwccCoverRegister("WriteStmt");
    NwccCoverRegister("WritelnStmt");
    NwccCoverRegister("Empty");
    NwccCoverRegister("Expr");
    NwccCoverRegister("SimpleExpr");
    NwccCoverRegister("Term");
    NwccCoverRegister("Factor");
}

#if defined(__GNUC__)
extern int NwccScaffoldCommand(int argc, char** argv) __attribute__((weak));
#endif
static void NwccUsage(const char* argv0)
{
    fprintf(stderr, " %s <source> [-o <output>] [--trace] [--trace-tokens] [--trace-backtrack] [--coverage] [--check] \n", argv0);
}

int main(int argc, char** argv)
{
    const char* inpath = NULL;
    const char* outpath = NULL;
    const char* base;
    const char* dot;
    size_t base_len, out_len;
    int first;
    int i;
    int rc;

    NwccArgc = argc;
    NwccArgv = argv;

    if (argc >= 2 && (strcmp(argv[1], "new") == 0 || strcmp(argv[1], "--runtime-dir") == 0 || strcmp(argv[1], "--cflags") == 0 || strcmp(argv[1], "fmt") == 0 || strcmp(argv[1], "test") == 0)) {
#if defined(__GNUC__)
        if (NwccScaffoldCommand != NULL) return NwccScaffoldCommand(argc, argv);
#endif
        fprintf(stderr, "%s is not supported by this parser \n", argv[1]);
        return 1;
    }

    if (strcmp(InputSuffix, OutputSuffix) == 0) {
        fprintf(stderr, "input/output suffix error %s == %s \n", InputSuffix, OutputSuffix);
        exit(1);
    }

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-o") == 0) {
            if (i + 1 >= argc) { NwccUsage(argv[0]); exit(1); }
            outpath = argv[++i];
        } else if (strcmp(argv[i], "--trace") == 0) {
            NwccTrace = 1;
        } else if (strcmp(argv[i], "--trace-tokens") == 0) {
            NwccTraceTokens = 1;
        } else if (strcmp(argv[i], "--trace-backtrack") == 0) {
            NwccTraceBacktrack = 1;
        } else if (strcmp(argv[i], "--coverage") == 0) {
            NwccCoverage = 1;
        } else if (strcmp(argv[i], "--check") == 0) {
            NwccCheckOnly = 1;
        } else if (strcmp(argv[i], "-") == 0) {
            if (inpath != NULL) { NwccUsage(argv[0]); exit(1); }
            inpath = "-";
        } else if (argv[i][0] == '-' && argv[i][1] != '\0') {
            fprintf(stderr, "unknown option : %s \n", argv[i]);
            NwccUsage(argv[0]);
            exit(1);
        } else {
            if (inpath != NULL) { NwccUsage(argv[0]); exit(1); }
            inpath = argv[i];
        }
    }

    if (inpath == NULL) {
        if (OutputSuffix[0] == '\0') {
            RdFp = stdin;
            strncpy(NwccInputFileName, "<stdin>", MAXPATHLEN);
            pr = stdout;
            NwccIsRepl = 1;
            NwccMain();
            return 0;
        }
        NwccUsage(argv[0]);
        exit(1);
    }

    if (strcmp(inpath, "-") == 0) {
        FILE* tmp = tmpfile();
        int ch;
        if (tmp == NULL) {
            fprintf(stderr, "cannot create temporary file \n");
            exit(1);
        }
        while ((ch = fgetc(stdin)) != EOF) fputc(ch, tmp);
        rewind(tmp);
        RdFp = tmp;
    } else {
        if (strlen(inpath) > MAXPATHLEN) {
            fprintf(stderr, "input file name too long : %s \n", inpath);
            exit(1);
        }
        if ((RdFp = fopen(inpath, "rb")) == NULL) {
            fprintf(stderr, "not File : %s \n", inpath);
            exit(1);
        }
        first = fgetc(RdFp);
        if (first == EOF && ferror(RdFp)) {
            fprintf(stderr, "can't read input File : %s \n", inpath);
            fclose(RdFp);
            exit(1);
        }
        if (first != EOF) ungetc(first, RdFp);
    }

    if (strcmp(inpath, "-") == 0) {
        strncpy(NwccInputFileName, "<stdin>", MAXPATHLEN);
    } else {
        strncpy(NwccInputFileName, inpath, MAXPATHLEN);
    }
    NwccInputFileName[MAXPATHLEN] = '\0';
    if (NwccCheckOnly) {
        OutputFileName[0] = '\0';
        if ((pr = tmpfile()) == NULL) {
            fprintf(stderr, "cannot create temporary file \n");
            exit(1);
        }
    } else if (outpath != NULL) {
        if (strcmp(outpath, "-") == 0) {
            pr = stdout;
        } else {
            if (strlen(outpath) > MAXPATHLEN) {
                fprintf(stderr, "output file name too long : %s \n", outpath);
                if (RdFp != stdin) fclose(RdFp);
                exit(1);
            }
            strncpy(OutputFileName, outpath, MAXPATHLEN);
            OutputFileName[MAXPATHLEN] = '\0';
            if ((pr = fopen(OutputFileName, "w")) == NULL) {
                fprintf(stderr, "Can't open output File : %s \n", OutputFileName);
                if (RdFp != stdin) fclose(RdFp);
                exit(1);
            }
        }
    } else if (strcmp(inpath, "-") == 0 || OutputSuffix[0] == '\0') {
        pr = stdout;
    } else {
        base = inpath + strlen(inpath);
        while (base > inpath && base[-1] != '/') base--;
        dot = strrchr(base, '.');
        if (dot == NULL || strcmp(dot + 1, InputSuffix) != 0) {
            fprintf(stderr, "input file must be *.%s : %s \n", InputSuffix, inpath);
            fclose(RdFp);
            exit(1);
        }
        base_len = (size_t)(dot - inpath) + 1;
        out_len = strlen(OutputSuffix);
        if (base_len + out_len > MAXPATHLEN) {
            fprintf(stderr, "output file name too long : %s \n", inpath);
            fclose(RdFp);
            exit(1);
        }
        memcpy(OutputFileName, inpath, base_len);
        memcpy(OutputFileName + base_len, OutputSuffix, out_len + 1);
        if ((pr = fopen(OutputFileName, "w")) == NULL) {
            fprintf(stderr, "Can't open output File : %s \n", OutputFileName);
            fclose(RdFp);
            exit(1);
        }
    }

    NwccCoverRegisterAll();
    rc = NwccMain();
    if (NwccCoverage) NwccCoverDump();
    if (pr != NULL && pr != stdout) fclose(pr);
    if (RdFp != NULL && RdFp != stdin) fclose(RdFp);
    return rc;
}
