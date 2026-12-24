/*
 * nwc lexical code operation
 *
 *			(c) H.Niwa 1993
 */

#ifndef __NWCCLEX_H
#define __NWCCLEX_H

#include <stdio.h>

#ifndef MAXPATHLEN
#define MAXPATHLEN  (4096)
#endif

extern int  NwccCommitCount;
extern int  NwccErrorCount;
extern int  NwccTrace;
extern int  NwccTraceTokens;
extern int  NwccTraceBacktrack;
extern int  NwccCoverage;
extern int  NwccCheckOnly;
extern int  NwccArgc;
extern char** NwccArgv;
extern int  NwccIsRepl;

extern long NwccTokPos;
extern int  NwccTokLine;
extern int  NwccTokCol;
extern void NwccPosLineCol(long pos, int* line, int* col);
extern void NwccSetTokPos(long pos);
extern void NwccTraceTok(const char* kind);
extern const char* NwccRuleName(void);
extern int  NwccRuleLine(void);
extern int  NwccRuleCol(void);
extern void NwccCoverRegister(const char* name);
extern void NwccCoverCount(const char* name);
extern void NwccCoverDump(void);
extern void NwccTraceBacktrackStep(const char* what, long pos);
extern void ErrorStopBest(const char* msg);
extern void NwccRecoverReport(void);
extern void NwccRecoverSkipTo(const char* first, ...);
extern void NwccSourceSwapped(void);

extern void NwccCommit(void);
extern void NwccResetErrors(void);
extern void NwccNoteError(const char* msg);
extern void NwccOverrideError(const char* msg);
extern const char* NwccGetErrorMsg(void);
extern void NwccResetLexerConfig(void);
extern void NwccAddLineComment(const char* s);
extern void NwccAddBlockComment(const char* start, const char* end);
extern void NwccAddKeyword(const char* s);
extern int  NwccIsKeyword(const char* s);
extern void NwccSetSpaceChars(const char* s);
extern int  NwccIsSpaceChar(int c);
extern void NwccDepthEnter(void);
extern void NwccDepthLeave(void);
extern void NwccTraceEnter(const char* name);
extern void NwccTraceLeave(const char* name);
extern char NwccInputFileName[];

typedef struct NwccCtx { void* user; } NwccCtx;
extern NwccCtx* NwccGetCtx(void);
extern void NwccSetCtx(NwccCtx* ctx);
extern NwccCtx* NwccNewCtx(void* user);

typedef struct NwccSlice { char* ptr; int len; } NwccSlice;
extern NwccSlice NwccSliceFromToken(void);
extern void NwccSliceFree(NwccSlice* s);

/* ---- common language-building helpers ---- */
typedef enum {
	NWCC_EXPR_NUM = 0,
	NWCC_EXPR_VAR,
	NWCC_EXPR_UNARY,
	NWCC_EXPR_BINARY
} NwccExprKind;

typedef struct NwccExprNode {
	int kind;
	double num;
	char* name;
	struct NwccExprNode* left;
	struct NwccExprNode* right;
} NwccExprNode;

typedef struct NwccSourceHooks {
	void (*init)(void* ud);
	int  (*need_more)(const char* buf, size_t len, void* ud);
	void (*run)(char* buf, size_t len, void* ud);
	void* ud;
	const char* banner;
	const char* prompt;
} NwccSourceHooks;

extern int   NwccKeyword(const char* kw);
extern int   NwccKeywordPeek(const char* kw);
extern int   NwccOpMatch(const char* const* ops);
extern int   NwccOpPeek(const char* const* ops);
extern char* NwccReadAll(FILE* fp, size_t* out_len);
extern void  NwccRunSource(NwccSourceHooks* hooks);
extern void  NwccTermRaw(void);
extern void  NwccTermRestore(void);
extern double NwccInkey(void);
extern void  NwccSleep(double sec);
extern double NwccRandom(void);
extern void  NwccClrScreen(void);

extern NwccExprNode* NwccExprRoot(void);
extern void  NwccExprReset(void);
extern void  NwccExprAtomNum(void);
extern void  NwccExprAtomValue(double v);
extern void  NwccExprAtomVar(void);
extern void  NwccExprLeftSet(void);
extern void  NwccExprLeftRestore(void);
extern void  NwccExprSetOp(const char* op);
extern void  NwccExprCombine(void);
extern int   NwccExprUnaryRoom(void);
extern void  NwccExprUnaryPush(const char* op);
extern void  NwccExprUnaryWrap(void);
extern void  NwccExprVarsClear(void);
extern void  NwccExprVarSet(const char* name, double value);
extern int   NwccExprVarGet(const char* name, double* out);
extern double NwccExprValue(const NwccExprNode* n, int* err);
extern double NwccExprEvalRoot(int* err);

extern char OutputFileName[];

extern int HEXNUM(void);
extern int BINNUM(void);
extern int OP(void);
extern void NwccAddOperator(const char* s);

#define	TOKEN_LEN	4096

extern const char* MESG;

extern long FilePointSave();
extern void FilePointResume(long tellpt);
extern int  NotSkipSpCOMP(const char* Pt);
extern int  COMP(const char* Pt);
extern int  LineNumber();
extern void ErrorStop(const char* fmt, ...);
extern void ErrorStopMsg(const char* msg);
extern void UNTIL(const char* s);
extern void SKIP(const char* s);
extern int  NotSkipSpNOT(const char* s);
extern int  NOT(const char* s);
extern int  C();
extern int  Eof();
extern int  NotEof();
extern int  N();
extern int  J();
extern int  A();
extern int  AN();
extern int  SPACE();
extern int  JA();
extern int  ANY();
extern int  WRD();
extern int  NUM();
extern int  ID();
extern int  CSTRINGS();
extern int  STRINGS();
extern int  CR();

void SetToken(int c);
void SkipSpace();

extern int NwccDepth;

#ifdef __cplusplus
struct NwccDepthGuard {
	NwccDepthGuard() {
		if (++NwccDepth > 32768) ErrorStop("too deep nesting ");
	}
	~NwccDepthGuard() { --NwccDepth; }
};

struct NwccRuleTrace {
	const char* name;
	NwccRuleTrace(const char* n) : name(n) {
		if (NwccTrace) fprintf(stderr, "> %s\n", name);
	}
	~NwccRuleTrace() {
		if (NwccTrace) fprintf(stderr, "< %s\n", name);
	}
};
#endif

#endif  /* __NWCCLEX_H */
