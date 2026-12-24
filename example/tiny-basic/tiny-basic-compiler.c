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
 
#define _GNU_SOURCE
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>

int FNUM(void);

static FILE* realpr = NULL;
static FILE* declf = NULL;
static FILE* bodyf = NULL;
static char* declbuf = NULL;
static char* bodybuf = NULL;
static size_t declsize = 0;
static size_t bodysize = 0;

#define MAXVARS 4096
static char* varnames[MAXVARS];
static int varcount = 0;

static int is_declared(const char* name) {
  int i;
  for (i = 0; i < varcount; i++) {
    if (strcmp(varnames[i], name) == 0) return 1;
  }
  return 0;
}

static void mark_declared(const char* name) {
  if (varcount < MAXVARS) {
    varnames[varcount] = strdup(name);
    varcount++;
  }
}

static void mangle_name(char* dst, const char* src) {
  int i = 0, j = 0;
  while (src[i]) {
    if (src[i] == '$') {
      dst[j++] = '_'; dst[j++] = 's'; dst[j++] = 't'; dst[j++] = 'r';
    } else {
      dst[j++] = src[i];
    }
    i++;
  }
  dst[j] = '\0';
}

static int last_ident_is_str = 0;

static void parse_identifier(char* buf) {
  SkipSpace();
  if (ID() != 0) { buf[0] = '\0'; last_ident_is_str = 0; return; }
  strcpy(buf, TOKEN);
  last_ident_is_str = 0;
  SkipSpace();
  long save = FilePointSave();
  int c = GetChar();
  if (c == '$') {
    last_ident_is_str = 1;
    strcat(buf, "$");
  } else {
    FilePointResume(save);
  }
}

static void skip_to_eol(void) {
  int c;
  do { c = GetChar(); } while (c != '\n' && c != EOF);
}

/* case-insensitive keyword match (COMP is case-sensitive) */
static int COMPKW(const char* Pt)
{
  long TelSav = FilePointSave();
  int c;
  SkipSpace();
  while (*Pt) {
    c = GetChar();
    if (c == EOF) { FilePointResume(TelSav); return -1; }
    if (tolower((unsigned char)c) != tolower((unsigned char)*Pt)) {
      FilePointResume(TelSav);
      return -1;
    }
    Pt++;
  }
  c = GetChar();
  if (c != EOF) UnGetChar(c);
  if (isalpha(c) || c == '_') {
    FilePointResume(TelSav);
    return -1;
  }
  return 0;
}

static int peek_keyword(const char* kw) {
  long save = FilePointSave();
  SkipSpace();
  int r = (COMPKW(kw) == 0);
  FilePointResume(save);
  return r;
}

static void ensure_var(const char* name, int is_str) {
  char mangled[512];
  mangle_name(mangled, name);
  if (is_declared(mangled)) return;
  mark_declared(mangled);
  FILE* tmp = pr;
  pr = declf;
  if (is_str) fprintf(pr, "  char* %s = NULL;\n", mangled);
  else fprintf(pr, "  double %s = 0;\n", mangled);
  pr = tmp;
}

static char* strconcat(const char* a, const char* b) {
  size_t la = strlen(a), lb = strlen(b);
  char* r = (char*)malloc(la + lb + 1);
  memcpy(r, a, la);
  memcpy(r + la, b, lb + 1);
  return r;
}

static int parse_expr(void);
static int parse_num_expr(void);
static int parse_str_expr(void);
static void parse_num_simple(void);
static int parse_num_term(void);
static int parse_num_factor(void);
static void parse_str_factor(void);

static int peek_string_factor(void) {
  SkipSpace();
  long save = FilePointSave();
  int c = GetChar();
  if (c == '\'' || c == '"') { FilePointResume(save); return 1; }
  if (isalpha(c) || c == '_') {
    while (isalnum(c) || c == '_') c = GetChar();
    int r = (c == '$');
    FilePointResume(save);
    return r;
  }
  FilePointResume(save);
  return 0;
}

static int parse_expr(void) {
  SkipSpace();
  long save = FilePointSave();
  int isStr = peek_string_factor();
  FilePointResume(save);
  if (isStr) return parse_str_expr();
  return parse_num_expr();
}

static int parse_num_expr(void) {
  parse_num_simple();
  SkipSpace();
  long save = FilePointSave();
  int op = 0;
  if (COMP("=") == 0) op = 1;
  else if (COMP("<>") == 0) op = 2;
  else if (COMP("<=") == 0) op = 3;
  else if (COMP(">=") == 0) op = 4;
  else if (COMP("<") == 0) op = 5;
  else if (COMP(">") == 0) op = 6;
  if (op) {
    switch (op) {
      case 1: fprintf(pr, " == "); break;
      case 2: fprintf(pr, " != "); break;
      case 3: fprintf(pr, " <= "); break;
      case 4: fprintf(pr, " >= "); break;
      case 5: fprintf(pr, " < "); break;
      case 6: fprintf(pr, " > "); break;
    }
    parse_num_simple();
  } else {
    FilePointResume(save);
  }
  return 0;
}

static void parse_num_simple(void) {
  SkipSpace();
  long save = FilePointSave();
  if (COMP("+") == 0) fprintf(pr, "+");
  else if (COMP("-") == 0) fprintf(pr, "-");
  else FilePointResume(save);
  parse_num_term();
  for (;;) {
    SkipSpace();
    save = FilePointSave();
    if (COMP("+") == 0) fprintf(pr, " + ");
    else if (COMP("-") == 0) fprintf(pr, " - ");
    else if (peek_keyword("OR")) {
      COMPKW("OR");
      fprintf(pr, " || ");
    } else {
      FilePointResume(save);
      break;
    }
    parse_num_term();
  }
}

static int parse_num_term(void) {
  parse_num_factor();
  for (;;) {
    SkipSpace();
    long save = FilePointSave();
    if (COMP("*") == 0) fprintf(pr, " * ");
    else if (COMP("/") == 0) fprintf(pr, " / ");
    else if (peek_keyword("AND")) {
      COMPKW("AND");
      fprintf(pr, " && ");
    } else {
      FilePointResume(save);
      break;
    }
    parse_num_factor();
  }
  return 0;
}

static int parse_num_factor(void) {
  SkipSpace();
  long save = FilePointSave();
  if (COMP("(") == 0) {
    fprintf(pr, "(");
    parse_num_expr();
    SkipSpace();
    if (COMP(")") != 0) ErrorStop("')' expected");
    fprintf(pr, ")");
    return 0;
  }
  if (COMP("-") == 0) { fprintf(pr, "-"); return parse_num_factor(); }
  if (COMP("+") == 0) { return parse_num_factor(); }
  if (COMPKW("NOT") == 0) {
    fprintf(pr, "!");
    return parse_num_factor();
  }
  if (COMPKW("RND") == 0) {
    /* rnd / rnd() : 0 引数乱数 */
    SkipSpace();
    long s3 = FilePointSave();
    if (COMP("(") == 0) {
      if (COMP(")") != 0) ErrorStop("rnd takes no arguments");
    } else {
      FilePointResume(s3);
    }
    fprintf(pr, "_bk_rnd()");
    return 0;
  }
  if (COMPKW("INKEY") == 0) {
    /* inkey / inkey() : 0 引数キー入力 */
    SkipSpace();
    long s4 = FilePointSave();
    if (COMP("(") == 0) {
      if (COMP(")") != 0) ErrorStop("inkey takes no arguments");
    } else {
      FilePointResume(s4);
    }
    fprintf(pr, "_bk_inkey()");
    return 0;
  }
  save = FilePointSave();
  if (FNUM() == 0) {
    fprintf(pr, "%s", TOKEN);
    return 0;
  }
  FilePointResume(save);
  char name[256];
  parse_identifier(name);
  if (!name[0]) ErrorStop("factor expected");
  if (last_ident_is_str) ErrorStop("string in numeric expression");
  char mangled[512];
  mangle_name(mangled, name);
  SkipSpace();
  save = FilePointSave();
  if (COMP("(") == 0) {
    fprintf(pr, "%s[", mangled);
    int first = 1;
    for (;;) {
      if (!first) fprintf(pr, "][");
      first = 0;
      fprintf(pr, "(long)(");
      int t = parse_expr();
      if (t != 0) ErrorStop("numeric index expected");
      fprintf(pr, ")");
      SkipSpace();
      long s2 = FilePointSave();
      if (COMP(",") == 0) { /* continue */ }
      else { FilePointResume(s2); break; }
    }
    if (COMP(")") != 0) ErrorStop("')' expected");
    fprintf(pr, "]");
  } else {
    FilePointResume(save);
    ensure_var(mangled, 0);
    fprintf(pr, "%s", mangled);
  }
  return 0;
}

static void parse_str_factor(void) {
  SkipSpace();
  long save = FilePointSave();
  int c = GetChar();
  FilePointResume(save);
  if (c == '\'' || c == '"') {
    fprintf(pr, "");
    /* emit as C string literal */
    /* reuse basic string reader */
    SkipSpace();
    c = GetChar();
    if (c != '\'' && c != '"') ErrorStop("string literal expected");
    int quote = c;
    fprintf(pr, "\"");
    for (;;) {
      c = GetChar();
      if (c == EOF) ErrorStop("unterminated string");
      if (c == quote) {
        long s2 = FilePointSave();
        int c2 = GetChar();
        if (c2 == quote) {
          if (quote == '\'') fprintf(pr, "'");
          else fprintf(pr, "\"");
        } else {
          FilePointResume(s2);
          break;
        }
      } else {
        if (c == '\\') {
          /* \e は ESC。それ以外はインタプリタと同じく \x -> x */
          int nx = GetChar();
          if (nx == 'e') fprintf(pr, "\\033");
          else if (nx == '"') fprintf(pr, "\\\"");
          else if (nx == '\n') fprintf(pr, "\\n");
          else if (nx == '\\') fprintf(pr, "\\\\");
          else if (nx != EOF) fputc(nx, pr);
        }
        else if (c == '"') fprintf(pr, "\\\"");
        else if (c == '\n') fprintf(pr, "\\n");
        else fputc(c, pr);
      }
    }
    fprintf(pr, "\"");
    return;
  }
  if (isalpha(c) || c == '_') {
    char name[256];
    parse_identifier(name);
    if (!name[0]) ErrorStop("identifier expected");
    if (!last_ident_is_str) ErrorStop("numeric in string expression");
    char mangled[512];
    mangle_name(mangled, name);
    SkipSpace();
    save = FilePointSave();
    if (COMP("(") == 0) {
      fprintf(pr, "%s[", mangled);
      int first = 1;
      for (;;) {
        if (!first) fprintf(pr, "][");
        first = 0;
        fprintf(pr, "(long)(");
        int t = parse_expr();
        if (t != 0) ErrorStop("numeric index expected");
        fprintf(pr, ")");
        SkipSpace();
        long s2 = FilePointSave();
        if (COMP(",") == 0) { /* continue */ }
        else { FilePointResume(s2); break; }
      }
      if (COMP(")") != 0) ErrorStop("')' expected");
      fprintf(pr, "]");
    } else {
      FilePointResume(save);
      ensure_var(mangled, 1);
      fprintf(pr, "%s", mangled);
    }
    return;
  }
  if (c == '(') {
    COMP("(");
    parse_str_expr();
    SkipSpace();
    if (COMP(")") != 0) ErrorStop("')' expected");
    return;
  }
  ErrorStop("string factor expected");
}

static int parse_str_expr(void) {
  fprintf(pr, "({ char _tmp[4096]; _tmp[0] = 0; strcat(_tmp, ");
  parse_str_factor();
  fprintf(pr, ");");
  for (;;) {
    SkipSpace();
    long save = FilePointSave();
    if (COMP("+") == 0) {
      fprintf(pr, " strcat(_tmp, ");
      parse_str_factor();
      fprintf(pr, ");");
    } else {
      FilePointResume(save);
      break;
    }
  }
  fprintf(pr, " _tmp; })");
  return 1;
}

static void parse_dim(void) {
  if (COMPKW("DIM") != 0) ErrorStop("DIM expected");
  for (;;) {
    char name[256];
    parse_identifier(name);
    if (!name[0]) ErrorStop("variable expected");
    int is_str = last_ident_is_str;
    char mangled[512];
    mangle_name(mangled, name);
    SkipSpace();
    if (COMP("(") != 0) ErrorStop("'(' expected");
    fprintf(pr, "  %s %s[", is_str ? "char*" : "double", mangled);
    int first = 1;
    for (;;) {
      if (!first) fprintf(pr, "][");
      first = 0;
      fprintf(pr, "(long)(");
      int t = parse_expr();
      if (t != 0) ErrorStop("numeric size expected");
      fprintf(pr, ")+1");
      SkipSpace();
      long s2 = FilePointSave();
      if (COMP(",") == 0) { /* continue */ }
      else { FilePointResume(s2); break; }
    }
    if (COMP(")") != 0) ErrorStop("')' expected");
    fprintf(pr, "] = {0};\n");
    mark_declared(mangled);
    SkipSpace();
    long s2 = FilePointSave();
    if (COMP(",") == 0) { /* next array */ }
    else { FilePointResume(s2); break; }
  }
}

static void parse_input(void) {
  if (COMPKW("INPUT") != 0) ErrorStop("INPUT expected");
  SkipSpace();
  char name[256];
  parse_identifier(name);
  if (!name[0]) ErrorStop("variable expected");
  int is_str = last_ident_is_str;
  char mangled[512];
  mangle_name(mangled, name);
  SkipSpace();
  long save = FilePointSave();
  if (COMP("(") == 0) {
    ErrorStop("array input not supported");
  } else {
    FilePointResume(save);
  }
  if (is_str) {
    ensure_var(mangled, 1);
    fprintf(pr, "  { char _buf[4096]; if (fgets(_buf, sizeof(_buf), stdin)) { _buf[strcspn(_buf, \"\\n\")] = 0; %s = strdup(_buf); } }\n", mangled);
  } else {
    ensure_var(mangled, 0);
    fprintf(pr, "  scanf(\"%%lf\", &%s);\n", mangled);
  }
}

static void parse_print(void) {
  if (COMPKW("PRINT") != 0) ErrorStop("PRINT expected");
  fprintf(pr, "  ");
  int first = 1;
  for (;;) {
    SkipSpace();
    if (peek_keyword("REM") || peek_keyword("END") || peek_keyword("WEND") ||
        peek_keyword("NEXT") || peek_keyword("ELSE") || peek_keyword("ENDIF") ||
        peek_keyword("TO") || peek_keyword("STEP") || peek_keyword("IF") ||
        peek_keyword("LET") || peek_keyword("DIM") || peek_keyword("FOR") ||
        peek_keyword("WHILE") || peek_keyword("INPUT") || peek_keyword("CLR") ||
        peek_keyword("SLEEP")) break;
    if (Eof() == 0) break;
    if (!first) {
      long save = FilePointSave();
      if (COMP(",") == 0) {
        fprintf(pr, "printf(\" \");\n  ");
      } else if (COMP(";") == 0) {
        /* no space */
      } else {
        FilePointResume(save);
        break;
      }
    }
    first = 0;
    long save = FilePointSave();
    int isStr = peek_string_factor();
    FilePointResume(save);
    if (isStr) fprintf(pr, "printf(\"%%s\", ");
    else fprintf(pr, "printf(\"%%g\", ");
    int t = parse_expr();
    (void)t;
    fprintf(pr, ");\n  ");
  }
  fprintf(pr, "printf(\"\\n\");\n");
}

static void parse_block(void);
static void ParseStatement(void);

static void parse_if(void) {
  if (COMPKW("IF") != 0) ErrorStop("IF expected");
  fprintf(pr, "  if (");
  int t = parse_expr();
  if (t != 0) ErrorStop("numeric condition expected");
  fprintf(pr, ") {\n");
  if (COMPKW("THEN") != 0) ErrorStop("THEN expected");
  parse_block();
  SkipSpace();
  if (peek_keyword("ELSE")) {
    COMPKW("ELSE");
    fprintf(pr, "  } else {\n");
    parse_block();
  }
  SkipSpace();
  if (peek_keyword("END")) {
    COMPKW("END");
    SkipSpace();
    long save = FilePointSave();
    if (COMPKW("IF") != 0) FilePointResume(save);
  } else if (peek_keyword("ENDIF")) {
    COMPKW("ENDIF");
  } else {
    ErrorStop("END IF expected");
  }
  fprintf(pr, "  }\n");
}

static void parse_while(void) {
  if (COMPKW("WHILE") != 0) ErrorStop("WHILE expected");
  fprintf(pr, "  while (");
  int t = parse_expr();
  if (t != 0) ErrorStop("numeric condition expected");
  fprintf(pr, ") {\n");
  parse_block();
  if (!peek_keyword("WEND")) ErrorStop("WEND expected");
  COMPKW("WEND");
  fprintf(pr, "  }\n");
}

static void parse_for(void) {
  if (COMPKW("FOR") != 0) ErrorStop("FOR expected");
  char name[256];
  parse_identifier(name);
  if (!name[0]) ErrorStop("variable expected");
  if (last_ident_is_str) ErrorStop("FOR variable must be numeric");
  char mangled[512];
  mangle_name(mangled, name);
  ensure_var(mangled, 0);
  if (COMP("=") != 0) ErrorStop("'=' expected");
  fprintf(pr, "  { double _start = ");
  int t = parse_expr();
  if (t != 0) ErrorStop("numeric expected");
  if (COMPKW("TO") != 0) ErrorStop("TO expected");
  fprintf(pr, ";\n  double _end = ");
  t = parse_expr();
  if (t != 0) ErrorStop("numeric expected");
  fprintf(pr, ";\n  double _step = ");
  SkipSpace();
  long save = FilePointSave();
  if (peek_keyword("STEP")) {
    COMPKW("STEP");
    parse_expr();
  } else {
    FilePointResume(save);
    fprintf(pr, "1");
  }
  fprintf(pr, ";\n  for (%s = _start; ; %s += _step) {\n    if (_step >= 0 ? %s > _end : %s < _end) break;\n", mangled, mangled, mangled, mangled);
  parse_block();
  if (peek_keyword("NEXT")) {
    COMPKW("NEXT");
    SkipSpace();
    long s2 = FilePointSave();
    char tmp[256];
    parse_identifier(tmp);
    if (!tmp[0]) FilePointResume(s2);
  }
  fprintf(pr, "  }\n  }\n");
}

static void parse_block(void) {
  for (;;) {
    SkipSpace();
    if (Eof() == 0) break;
    if (peek_keyword("ELSE") || peek_keyword("END") || peek_keyword("WEND") ||
        peek_keyword("NEXT") || peek_keyword("ENDIF")) break;
    ParseStatement();
  }
}

static void ParseStatement(void) {
  SkipSpace();
  if (peek_keyword("REM")) { skip_to_eol(); return; }
  if (peek_keyword("DIM")) { parse_dim(); return; }
  if (peek_keyword("IF")) { parse_if(); return; }
  if (peek_keyword("WHILE")) { parse_while(); return; }
  if (peek_keyword("FOR")) { parse_for(); return; }
  if (peek_keyword("PRINT")) { parse_print(); return; }
  if (peek_keyword("INPUT")) { parse_input(); return; }
  if (peek_keyword("CLR")) {
    COMPKW("CLR");
    fprintf(pr, "  printf(\"\\033[2J\\033[H\"); fflush(stdout);\n");
    return;
  }
  if (peek_keyword("SLEEP")) {
    COMPKW("SLEEP");
    fprintf(pr, "  _bk_sleep(");
    int t = parse_expr();
    (void)t;
    fprintf(pr, ");\n");
    return;
  }
  if (peek_keyword("END")) { skip_to_eol(); return; }
  if (peek_keyword("LET")) { COMPKW("LET"); }
  char name[256];
  parse_identifier(name);
  if (!name[0]) return;
  int is_str = last_ident_is_str;
  char mangled[512];
  mangle_name(mangled, name);
  SkipSpace();
  long save = FilePointSave();
  if (COMP("(") == 0) {
    /* array assignment */
    fprintf(pr, "  %s", mangled);
    for (;;) {
      fprintf(pr, "[(long)(");
      int t = parse_expr();
      if (t != 0) ErrorStop("numeric index expected");
      fprintf(pr, ")]");
      SkipSpace();
      long s2 = FilePointSave();
      if (COMP(",") == 0) { /* continue */ }
      else { FilePointResume(s2); break; }
    }
    if (COMP(")") != 0) ErrorStop("')' expected");
    if (COMP("=") != 0) ErrorStop("'=' expected");
    fprintf(pr, " = ");
    if (is_str) fprintf(pr, "strdup(");
    int t = parse_expr();
    (void)t;
    if (is_str) fprintf(pr, ")");
    fprintf(pr, ";\n");
  } else {
    FilePointResume(save);
    ensure_var(mangled, is_str);
    fprintf(pr, "  %s = ", mangled);
    if (COMP("=") != 0) ErrorStop("'=' expected");
    if (is_str) fprintf(pr, "strdup(");
    int t = parse_expr();
    (void)t;
    if (is_str) fprintf(pr, ")");
    fprintf(pr, ";\n");
  }
}

const char* InputSuffix="bas";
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
NwccCommit();

             realpr = pr;
             declf = open_memstream(&declbuf, &declsize);
             bodyf = open_memstream(&bodybuf, &bodysize);
             pr = bodyf;
             /* statements follow */
          
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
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
extern int NotEof();
ErrorFlg = NotEof();
MESG="NotEof is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 ParseStatement(); 
}
_nwcc_seq_end_2: ;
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
if(!ErrorFlg){
extern int Eof();
ErrorFlg = Eof();
MESG="Eof is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_1; }
NwccCommit();

             fflush(declf);
             fflush(bodyf);
             fprintf(realpr, "#include <stdio.h>\n#include <math.h>\n#include <string.h>\n#include <stdlib.h>\n#include <stdint.h>\n#include <time.h>\n#include <errno.h>\n#include <unistd.h>\n#include <sys/select.h>\n#include <sys/time.h>\n#include <termios.h>\n#include <signal.h>\nstatic char* strconcat(const char* a, const char* b) {\n  size_t la = strlen(a), lb = strlen(b);\n  char* r = (char*)malloc(la + lb + 1);\n  memcpy(r, a, la);\n  memcpy(r + la, b, lb + 1);\n  return r;\n}\nstatic uint64_t _bk_rng = 0x9e3779b97f4a7c15ULL;\nstatic double _bk_rnd(void) {\n  uint64_t z = (_bk_rng += 0x9e3779b97f4a7c15ULL);\n  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;\n  z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;\n  z = z ^ (z >> 31);\n  return (double)(z >> 11) * (1.0 / 9007199254740992.0);\n}\nstatic void _bk_sleep(double sec) {\n  struct timespec ts;\n  long long ns;\n  if (!(sec > 0)) return;\n  ns = (long long)(sec * 1000000000.0);\n  if (ns < 0) ns = 0;\n  ts.tv_sec = (time_t)(ns / 1000000000LL);\n  ts.tv_nsec = (long)(ns % 1000000000LL);\n  while (nanosleep(&ts, &ts) != 0 && errno == EINTR) { }\n}\n/* キーエコー抑止: inkey 初回呼び出しで raw にし、終了時に元へ戻す。 */\nstatic struct termios _bk_term_orig;\nstatic int _bk_term_ready = 0;\nstatic void _bk_term_restore(void) {\n  if (_bk_term_ready) {\n    tcsetattr(0, TCSANOW, &_bk_term_orig);\n    _bk_term_ready = 0;\n  }\n}\nstatic void _bk_term_sigint(int sig) {\n  (void)sig;\n  _bk_term_restore();\n  signal(SIGINT, SIG_DFL);\n  raise(SIGINT);\n}\nstatic void _bk_term_raw(void) {\n  struct termios t;\n  if (_bk_term_ready || !isatty(0)) return;\n  if (tcgetattr(0, &_bk_term_orig) != 0) return;\n  t = _bk_term_orig;\n  t.c_lflag &= ~(tcflag_t)(ICANON | ECHO);\n  t.c_cc[VMIN] = 0;\n  t.c_cc[VTIME] = 0;\n  if (tcsetattr(0, TCSANOW, &t) == 0) {\n    _bk_term_ready = 1;\n    atexit(_bk_term_restore);\n    signal(SIGINT, _bk_term_sigint);\n  }\n}\nstatic double _bk_inkey(void) {\n  int fd = 0;\n  fd_set rds;\n  struct timeval tv;\n  struct termios oldt, t;\n  int have_old = 0;\n  unsigned char c = 0;\n  ssize_t r = -1;\n  _bk_term_raw();\n  if (isatty(fd) && tcgetattr(fd, &oldt) == 0) {\n    t = oldt;\n    t.c_lflag &= ~(tcflag_t)(ICANON | ECHO);\n    t.c_cc[VMIN] = 0;\n    t.c_cc[VTIME] = 0;\n    if (tcsetattr(fd, TCSANOW, &t) == 0) have_old = 1;\n  }\n  FD_ZERO(&rds);\n  FD_SET(fd, &rds);\n  tv.tv_sec = 0;\n  tv.tv_usec = 0;\n  if (select(fd + 1, &rds, NULL, NULL, &tv) > 0) r = read(fd, &c, 1);\n  if (have_old) tcsetattr(fd, TCSANOW, &oldt);\n  if (r == 1) return (double)c;\n  return -1.0;\n}\n");
             fprintf(realpr, "%s", declbuf);
             fprintf(realpr, "int main(void)\n{\n"
               "_bk_rng ^= (uint64_t)time(NULL);\n"
               "  if (!(_bk_rng & 0xffffffffffffffffULL)) _bk_rng = 0x9e3779b97f4a7c15ULL;\n");
             fprintf(realpr, "%s", bodybuf);
             fprintf(realpr, "  return 0;\n}\n");
             pr = realpr;
          
}
_nwcc_seq_end_1: ;
}
NwccDepthLeave();
NwccTraceLeave("Program");
return ErrorFlg;
}

static void NwccCoverRegisterAll(void)
{
    NwccCoverRegister("Program");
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
