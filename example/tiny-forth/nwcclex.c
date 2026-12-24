#include <stdio.h>
#include <ctype.h>
#include <string.h>
#include <stdlib.h>
#include "nwcc.h"
#include "nwcclex.h"
extern int ANY();
extern int WRD();
extern int NUM();
extern int ID();
extern int NwccExpr();
extern int NwccExprOr();
extern int NwccExprOrOp();
extern int NwccExprAnd();
extern int NwccExprAndOp();
extern int NwccExprCmp();
extern int NwccExprCmpOp();
extern int NwccExprAdd();
extern int NwccExprAddOp();
extern int NwccExprMul();
extern int NwccExprMulOp();
extern int NwccExprUnary();
extern int NwccExprUnaryOp();
extern int NwccExprPrimary();

/* NWCC_NO_ACTION_COMMIT */

#include	<stdio.h>
#include	<string.h>
#include	<stdarg.h>
#include	<stdlib.h>
#include	<time.h>

#if (defined(__unix__) || defined(__APPLE__)) && !defined(__STRICT_ANSI__)
#include	<errno.h>
#include	<unistd.h>
#include	<signal.h>
#include	<sys/types.h>
#include	<sys/select.h>
#include	<sys/time.h>
#include	<termios.h>
#endif


char	TOKEN[TOKEN_LEN];
int	tokenPt = 0;
int	Char;

int	ErrorFlg = 0;
FILE	*RdFp,*pr;
const   char	*MESG = NULL;

int	EndFlg = 0;
int	NwccDepth = 0;

char	OutputFileName[MAXPATHLEN+1];

extern	const char* InputSuffix;
extern  const char* OutputSuffix;

/* ---- backtracking / lookahead / diagnostics support ---- */
int	NwccCommitCount = 0;
int	NwccErrorCount = 0;
int	NwccTrace = 0;
int	NwccTraceTokens = 0;
int	NwccTraceBacktrack = 0;
int	NwccCoverage = 0;
int	NwccCheckOnly = 0;
int	NwccArgc = 0;
char**	NwccArgv = NULL;
int	NwccIsRepl = 0;
long	NwccBestPos = -1;
char	NwccBestMsg[8192] = {0};
char	NwccExpected[4096] = {0};
char	NwccBestRules[512] = {0};
static int NwccBestOverride = 0;
char	NwccInputFileName[MAXPATHLEN+1] = {0};

/* ---- source position tracking: pushback buffer, line map, token positions ---- */
#define NWCC_PUSHBACK_MAX 64
static int  NwccPushback[NWCC_PUSHBACK_MAX];
static int  NwccPushbackLen = 0;

long NwccTokPos = 0;
int  NwccTokLine = 1;
int  NwccTokCol = 1;

static int   NwccPosEpoch = 0;
static FILE* NwccLineMapFp = NULL;
static long  NwccLineMapSize = -1;
static int   NwccLineMapEpoch = -1;
static int   NwccLineMapValid = 0;
static long* NwccLineStarts = NULL;
static size_t NwccLineCount = 0;
static size_t NwccLineCap = 0;

static void NwccSnapshotRules(char* out, size_t cap);
static int NwccRuleStackLen;
static int NwccRuleStackOver = 0;
static const char* NwccRuleStack[512];
static long NwccRulePosStack[512];
static int NwccRuleHasTok[512];
static void NwccMarkRuleTokens(long pos);

static void NwccPosInvalidate(void)
{
	NwccPosEpoch++;
	NwccLineMapFp = NULL;
	NwccLineMapSize = -1;
	NwccLineMapEpoch = -1;
	NwccLineMapValid = 0;
}

static int NwccGetC(void)
{
	if (NwccPushbackLen > 0) {
		return NwccPushback[--NwccPushbackLen];
	}
	return fgetc(RdFp);
}

static void NwccUnGetC(int c)
{
	if (c == EOF) return;
	if (NwccPushbackLen < NWCC_PUSHBACK_MAX) {
		NwccPushback[NwccPushbackLen++] = c;
	} else {
		ungetc(c, RdFp);
	}
}

static void NwccLineMapEnsure(void)
{
	long cur, sz;
	int c;

	if (RdFp == NULL) return;
	cur = ftell(RdFp);
	if (cur < 0) { NwccLineMapValid = 0; return; }
	if (NwccLineMapFp == RdFp && NwccLineMapEpoch == NwccPosEpoch) {
		if (fseek(RdFp, 0, SEEK_END) != 0) { fseek(RdFp, cur, SEEK_SET); NwccLineMapValid = 0; return; }
		sz = ftell(RdFp);
		fseek(RdFp, cur, SEEK_SET);
		if (sz == NwccLineMapSize) { NwccLineMapValid = 1; return; }
	}
	if (fseek(RdFp, 0, SEEK_END) != 0) { fseek(RdFp, cur, SEEK_SET); NwccLineMapValid = 0; return; }
	sz = ftell(RdFp);
	if (fseek(RdFp, 0, SEEK_SET) != 0) { fseek(RdFp, cur, SEEK_SET); NwccLineMapValid = 0; return; }
	NwccLineCount = 0;
	NwccLineMapValid = 0;
	if (NwccLineStarts == NULL) {
		NwccLineCap = 64;
		NwccLineStarts = (long*)malloc(NwccLineCap * sizeof(long));
		if (NwccLineStarts == NULL) { fseek(RdFp, cur, SEEK_SET); return; }
	}
	NwccLineStarts[NwccLineCount++] = 0;
	for (;;) {
		c = fgetc(RdFp);
		if (c == EOF) break;
		if (c == '\n') {
			if (NwccLineCount == NwccLineCap) {
				size_t ncap = NwccLineCap * 2;
				long* ns = (long*)realloc(NwccLineStarts, ncap * sizeof(long));
				if (ns == NULL) { fseek(RdFp, cur, SEEK_SET); return; }
				NwccLineStarts = ns;
				NwccLineCap = ncap;
			}
			NwccLineStarts[NwccLineCount++] = ftell(RdFp);
		}
	}
	fseek(RdFp, cur, SEEK_SET);
	NwccLineMapFp = RdFp;
	NwccLineMapSize = sz;
	NwccLineMapEpoch = NwccPosEpoch;
	NwccLineMapValid = 1;
}

void NwccPosLineCol(long pos, int* outline, int* outcol)
{
	size_t lo, hi, mid;

	if (outline) *outline = 1;
	if (outcol) *outcol = 1;
	if (RdFp == NULL || pos < 0) return;
	NwccLineMapEnsure();
	if (!NwccLineMapValid || NwccLineCount == 0) {
		if (outcol) *outcol = (int)pos + 1;
		return;
	}
	lo = 0;
	hi = NwccLineCount;
	while (lo + 1 < hi) {
		mid = lo + (hi - lo) / 2;
		if (NwccLineStarts[mid] <= pos) lo = mid;
		else hi = mid;
	}
	if (outline) *outline = (int)lo + 1;
	if (outcol) *outcol = (int)(pos - NwccLineStarts[lo]) + 1;
}

void NwccSetTokPos(long pos)
{
	NwccTokPos = pos;
	NwccPosLineCol(pos, &NwccTokLine, &NwccTokCol);
	NwccMarkRuleTokens(pos);
}

static void NwccMarkRuleTokens(long pos)
{
	int i;

	for (i = 0; i < NwccRuleStackLen && i < 512; i++) {
		if (!NwccRuleHasTok[i]) {
			NwccRuleHasTok[i] = 1;
			NwccRulePosStack[i] = pos;
		}
	}
}

void NwccTraceTok(const char* kind)
{
	if (NwccTraceTokens) {
		fprintf(stderr, "tok %s %s @%d:%d\n", kind, TOKEN, NwccTokLine, NwccTokCol);
	}
}

void NwccSourceSwapped(void)
{
	NwccPushbackLen = 0;
	NwccPosInvalidate();
	NwccRuleStackOver = 0;
	NwccRuleStackLen = 0;
}

void NwccCommit(void)
{
	NwccCommitCount++;
}

void NwccResetErrors(void)
{
	NwccBestPos = -1;
	NwccErrorCount = 0;
	NwccBestMsg[0] = '\0';
	NwccExpected[0] = '\0';
	NwccBestRules[0] = '\0';
	NwccBestOverride = 0;
	NwccCommitCount = 0;
	ErrorFlg = 0;
	MESG = NULL;
	NwccPushbackLen = 0;
	NwccRuleStackOver = 0;
	NwccRuleStackLen = 0;
	NwccPosInvalidate();
}

static void NwccAppendExpectation(const char* msg)
{
	char item[256];
	size_t n;
	const char* p;
	const char* suffix = " is missing";
	size_t sl = strlen(suffix);

	if (msg == NULL) return;
	n = strlen(msg);
	while (n > 0 && (msg[n - 1] == ' ' || msg[n - 1] == '\t')) n--;
	if (n < sl || strncmp(msg + n - sl, suffix, sl) != 0) return;
	n -= sl;
	while (n > 0 && (msg[n - 1] == ' ' || msg[n - 1] == '\t')) n--;
	if (n == 0 || n >= sizeof(item)) return;
	memcpy(item, msg, n);
	item[n] = '\0';
	if (NwccExpected[0] != '\0') {
		p = NwccExpected;
		while (*p) {
			const char* sep = strchr(p, '\x1f');
			size_t len = sep ? (size_t)(sep - p) : strlen(p);
			if (len == n && strncmp(p, item, n) == 0) return;
			if (!sep) break;
			p = sep + 1;
		}
		if (strlen(NwccExpected) + 1 < sizeof(NwccExpected))
			strcat(NwccExpected, "\x1f");
	}
	if (strlen(NwccExpected) + n < sizeof(NwccExpected))
		strcat(NwccExpected, item);
}

void NwccNoteError(const char* msg)
{
	long pos;

	if (msg == NULL || msg[0] == '\0') {
		return;
	}
	pos = (RdFp != NULL) ? FilePointSave() : 0;
	if (pos > NwccBestPos) {
		NwccBestPos = pos;
		snprintf(NwccBestMsg, sizeof(NwccBestMsg), "%s", msg);
		NwccExpected[0] = '\0';
		NwccBestOverride = 0;
		NwccSnapshotRules(NwccBestRules, sizeof(NwccBestRules));
		NwccAppendExpectation(msg);
	} else if (pos == NwccBestPos && pos >= 0 && !NwccBestOverride) {
		NwccAppendExpectation(msg);
	}
}

void NwccOverrideError(const char* msg)
{
	long pos;

	if (msg == NULL || msg[0] == '\0') {
		return;
	}
	pos = (RdFp != NULL) ? FilePointSave() : 0;
	if (pos >= NwccBestPos) {
		NwccBestPos = pos;
		snprintf(NwccBestMsg, sizeof(NwccBestMsg), "%s", msg);
		NwccExpected[0] = '\0';
		NwccBestOverride = 1;
		NwccSnapshotRules(NwccBestRules, sizeof(NwccBestRules));
	}
}

const char* NwccGetErrorMsg(void)
{
	static char NwccErrCompose[8192];

	if (NwccBestMsg[0] != '\0') {
		size_t n = strlen(NwccBestMsg);
		size_t used = 0;
		const char* p;

		while (n > 0 && (NwccBestMsg[n - 1] == ' ' || NwccBestMsg[n - 1] == '\t')) n--;
		if (n >= sizeof(NwccErrCompose)) n = sizeof(NwccErrCompose) - 1;
		memcpy(NwccErrCompose, NwccBestMsg, n);
		used = n;
		NwccErrCompose[used] = '\0';
		if (strchr(NwccExpected, '\x1f') != NULL) {
			if (used + 20 < sizeof(NwccErrCompose)) {
				strcpy(NwccErrCompose + used, " (expected one of: ");
				used = strlen(NwccErrCompose);
				p = NwccExpected;
				while (*p && used + 4 < sizeof(NwccErrCompose)) {
					const char* sep = strchr(p, '\x1f');
					size_t len = sep ? (size_t)(sep - p) : strlen(p);
					if (used + len + 3 >= sizeof(NwccErrCompose)) break;
					memcpy(NwccErrCompose + used, p, len);
					used += len;
					NwccErrCompose[used] = '\0';
					if (sep != NULL) {
						strcpy(NwccErrCompose + used, ", ");
						used += 2;
					}
					if (!sep) break;
					p = sep + 1;
				}
				if (used + 2 < sizeof(NwccErrCompose)) {
					NwccErrCompose[used++] = ')';
					NwccErrCompose[used] = '\0';
				}
			}
		}
		if (NwccBestRules[0] != '\0' && used + 12 < sizeof(NwccErrCompose)) {
			snprintf(NwccErrCompose + used, sizeof(NwccErrCompose) - used,
			         " [rule: %s]", NwccBestRules);
		}
		return NwccErrCompose;
	}
	if (MESG != NULL && MESG[0] != '\0') {
		return MESG;
	}
	return "Syntax Error ";
}

#define NWCC_MAX_LINE_COMMENTS 8
#define NWCC_LINE_COMMENT_LEN 16
char NwccLineCommentBuf[NWCC_MAX_LINE_COMMENTS][NWCC_LINE_COMMENT_LEN];
int NwccNLineComments = 0;

void NwccAddLineComment(const char* s)
{
	size_t n;

	if (s == NULL || s[0] == '\0') {
		return;
	}
	if (NwccNLineComments >= NWCC_MAX_LINE_COMMENTS) {
		return;
	}
	n = strlen(s);
	if (n >= NWCC_LINE_COMMENT_LEN) {
		n = NWCC_LINE_COMMENT_LEN - 1;
	}
	memcpy(NwccLineCommentBuf[NwccNLineComments], s, n);
	NwccLineCommentBuf[NwccNLineComments][n] = '\0';
	NwccNLineComments++;
}

#define NWCC_MAX_BLOCK_COMMENTS 4
char NwccBlockCommentStart[NWCC_MAX_BLOCK_COMMENTS][NWCC_LINE_COMMENT_LEN];
char NwccBlockCommentEnd[NWCC_MAX_BLOCK_COMMENTS][NWCC_LINE_COMMENT_LEN];
int NwccNBlockComments = 0;

void NwccAddBlockComment(const char* start, const char* end)
{
	size_t n;

	if (start == NULL || end == NULL || start[0] == '\0' || end[0] == '\0') return;
	if (NwccNBlockComments >= NWCC_MAX_BLOCK_COMMENTS) return;
	n = strlen(start);
	if (n >= NWCC_LINE_COMMENT_LEN) n = NWCC_LINE_COMMENT_LEN - 1;
	memcpy(NwccBlockCommentStart[NwccNBlockComments], start, n);
	NwccBlockCommentStart[NwccNBlockComments][n] = '\0';
	n = strlen(end);
	if (n >= NWCC_LINE_COMMENT_LEN) n = NWCC_LINE_COMMENT_LEN - 1;
	memcpy(NwccBlockCommentEnd[NwccNBlockComments], end, n);
	NwccBlockCommentEnd[NwccNBlockComments][n] = '\0';
	NwccNBlockComments++;
}

#define NWCC_MAX_KEYWORDS 128
char NwccKeywordBuf[NWCC_MAX_KEYWORDS][32];
int NwccNKeywords = 0;

#define NWCC_MAX_OPERATORS 64
char NwccOperatorBuf[NWCC_MAX_OPERATORS][16];
int NwccNOperators = 0;

void NwccAddOperator(const char* s)
{
	size_t n;

	if (s == NULL || s[0] == '\0') return;
	if (NwccNOperators >= NWCC_MAX_OPERATORS) return;
	n = strlen(s);
	if (n >= 16) n = 15;
	memcpy(NwccOperatorBuf[NwccNOperators], s, n);
	NwccOperatorBuf[NwccNOperators][n] = '\0';
	NwccNOperators++;
}

void NwccAddKeyword(const char* s)
{
	size_t n;

	if (s == NULL || s[0] == '\0') return;
	if (NwccNKeywords >= NWCC_MAX_KEYWORDS) return;
	n = strlen(s);
	if (n >= 32) n = 31;
	memcpy(NwccKeywordBuf[NwccNKeywords], s, n);
	NwccKeywordBuf[NwccNKeywords][n] = '\0';
	NwccNKeywords++;
}

int NwccIsKeyword(const char* s)
{
	int i;

	if (s == NULL) return 0;
	for (i = 0; i < NwccNKeywords; i++) {
		if (strcmp(s, NwccKeywordBuf[i]) == 0) return 1;
	}
	return 0;
}

unsigned char NwccSpaceTable[256];
int NwccSpaceConfigured = 0;

void NwccSetSpaceChars(const char* s)
{
	int i;

	for (i = 0; i < 256; i++) NwccSpaceTable[i] = 0;
	if (s != NULL) {
		for (; *s; s++) NwccSpaceTable[(unsigned char)*s] = 1;
	}
	NwccSpaceConfigured = 1;
}

int NwccIsSpaceChar(int c)
{
	if (c < 0 || c > 255) return 0;
	if (!NwccSpaceConfigured) return isspace((unsigned char)c) ? 1 : 0;
	return NwccSpaceTable[(unsigned char)c] ? 1 : 0;
}

void NwccResetLexerConfig(void)
{
	NwccNLineComments = 0;
	NwccNBlockComments = 0;
	NwccNKeywords = 0;
	NwccNOperators = 0;
	NwccSpaceConfigured = 0;
}


/* ---- depth / trace / context / token value helpers ---- */
void NwccDepthEnter(void)
{
	if (++NwccDepth > 32768) ErrorStop("too deep nesting ");
}

void NwccDepthLeave(void)
{
	if (NwccDepth > 0) NwccDepth--;
}

void NwccTraceEnter(const char* name)
{
	if (NwccRuleStackLen < (int)(sizeof(NwccRuleStack) / sizeof(NwccRuleStack[0]))) {
		NwccRuleStack[NwccRuleStackLen] = name;
		NwccRulePosStack[NwccRuleStackLen] = FilePointSave();
		NwccRuleHasTok[NwccRuleStackLen] = 0;
		NwccRuleStackLen++;
	} else {
		NwccRuleStackOver++;
	}
	if (NwccCoverage) NwccCoverCount(name);
	if (NwccTrace) fprintf(stderr, "> %s\n", name);
}

void NwccTraceLeave(const char* name)
{
	if (NwccRuleStackOver > 0) NwccRuleStackOver--;
	else if (NwccRuleStackLen > 0) NwccRuleStackLen--;
	if (NwccTrace) fprintf(stderr, "< %s\n", name);
}

static void NwccSnapshotRules(char* out, size_t cap)
{
	size_t used = 0;
	int i, n = 0;

	if (cap == 0) return;
	out[0] = '\0';
	for (i = NwccRuleStackLen - 1; i >= 0 && n < 8; i--, n++) {
		const char* nm = NwccRuleStack[i] ? NwccRuleStack[i] : "?";
		size_t len = strlen(nm);
		if (n > 0 && used + 4 < cap) {
			strcpy(out + used, " <- ");
			used += 4;
		}
		if (used + len >= cap) break;
		memcpy(out + used, nm, len);
		used += len;
		out[used] = '\0';
	}
}

const char* NwccRuleName(void)
{
	if (NwccRuleStackLen <= 0) return "";
	return NwccRuleStack[NwccRuleStackLen - 1] ? NwccRuleStack[NwccRuleStackLen - 1] : "";
}

int NwccRuleLine(void)
{
	int line = 1, col = 1;
	if (NwccRuleStackLen <= 0) return 0;
	NwccPosLineCol(NwccRulePosStack[NwccRuleStackLen - 1], &line, &col);
	return line;
}

int NwccRuleCol(void)
{
	int line = 1, col = 1;
	if (NwccRuleStackLen <= 0) return 0;
	NwccPosLineCol(NwccRulePosStack[NwccRuleStackLen - 1], &line, &col);
	return col;
}

/* ---- coverage tracking ---------------------------------------------------- */
#define NWCC_COVER_MAX 1024
static char NwccCoverNames[NWCC_COVER_MAX][64];
static long NwccCoverHits[NWCC_COVER_MAX];
static int  NwccCoverN = 0;

void NwccCoverRegister(const char* name)
{
	int i;

	if (name == NULL || name[0] == '\0') return;
	for (i = 0; i < NwccCoverN; i++) {
		if (strcmp(NwccCoverNames[i], name) == 0) return;
	}
	if (NwccCoverN >= NWCC_COVER_MAX) return;
	snprintf(NwccCoverNames[NwccCoverN], sizeof(NwccCoverNames[0]), "%s", name);
	NwccCoverHits[NwccCoverN] = 0;
	NwccCoverN++;
}

void NwccCoverCount(const char* name)
{
	int i;

	if (name == NULL) return;
	for (i = 0; i < NwccCoverN; i++) {
		if (strcmp(NwccCoverNames[i], name) == 0) {
			NwccCoverHits[i]++;
			return;
		}
	}
}

void NwccCoverDump(void)
{
	int i;

	fprintf(stderr, "coverage: %d rules\n", NwccCoverN);
	for (i = 0; i < NwccCoverN; i++) {
		fprintf(stderr, "  %-24s %ld\n", NwccCoverNames[i], NwccCoverHits[i]);
	}
	fprintf(stderr, "uncovered:");
	for (i = 0; i < NwccCoverN; i++) {
		if (NwccCoverHits[i] == 0) fprintf(stderr, " %s", NwccCoverNames[i]);
	}
	fprintf(stderr, "\n");
}

void NwccTraceBacktrackStep(const char* what, long pos)
{
	int line = 1, col = 1;

	if (!NwccTraceBacktrack) return;
	NwccPosLineCol(pos, &line, &col);
	fprintf(stderr, "backtrack %s @%d:%d\n", what ? what : "?", line, col);
}

static NwccCtx NwccDefaultCtx = {0};
static NwccCtx* NwccActiveCtx = NULL;

NwccCtx* NwccGetCtx(void)
{
	if (NwccActiveCtx == NULL) return &NwccDefaultCtx;
	return NwccActiveCtx;
}

void NwccSetCtx(NwccCtx* ctx)
{
	NwccActiveCtx = ctx;
}

NwccCtx* NwccNewCtx(void* user)
{
	NwccCtx* ctx = (NwccCtx*)malloc(sizeof(NwccCtx));
	if (ctx != NULL) ctx->user = user;
	return ctx;
}

NwccSlice NwccSliceFromToken(void)
{
	NwccSlice sl;
	size_t len = strlen(TOKEN);
	sl.len = (int)len;
	sl.ptr = (char*)malloc(len + 1);
	if (sl.ptr != NULL) {
		memcpy(sl.ptr, TOKEN, len + 1);
	} else {
		sl.len = 0;
	}
	return sl;
}

void NwccSliceFree(NwccSlice* s)
{
	if (s != NULL) {
		free(s->ptr);
		s->ptr = NULL;
		s->len = 0;
	}
}

/* ---- common language-building helpers ------------------------------------ */

/* Case-insensitive keyword match at the current position (after SkipSpace). */
static int NwccKeywordAt(const char* kw)
{
	size_t i, n;
	unsigned char last;

	if (kw == NULL || kw[0] == '\0') return -1;
	n = strlen(kw);
	for (i = 0; i < n; i++) {
		int c = NwccGetC();
		if (c == EOF || tolower((unsigned char)c) != tolower((unsigned char)kw[i]))
			return -1;
	}
	last = (unsigned char)kw[n - 1];
	if (isalnum(last) || last == '_') {
		int c = NwccGetC();
		if (c != EOF) {
			if (isalnum((unsigned char)c) || c == '_') return -1;
			NwccUnGetC(c);
		}
	}
	return 0;
}

int NwccKeyword(const char* kw)
{
	long save;

	if (kw == NULL || kw[0] == '\0') return -1;
	save = FilePointSave();
	SkipSpace();
	if (NwccKeywordAt(kw) != 0) {
		FilePointResume(save);
		return -1;
	}
	strncpy(TOKEN, kw, TOKEN_LEN - 1);
	TOKEN[TOKEN_LEN - 1] = '\0';
	return 0;
}

int NwccKeywordPeek(const char* kw)
{
	long save;
	int r;

	if (kw == NULL || kw[0] == '\0') return -1;
	save = FilePointSave();
	SkipSpace();
	r = NwccKeywordAt(kw);
	FilePointResume(save);
	return r;
}

/* Case-sensitive operator match at the current position. */
static int NwccOpAt(const char* op, size_t* out_len)
{
	size_t i, n;
	unsigned char last;

	if (op == NULL || op[0] == '\0') return -1;
	n = strlen(op);
	for (i = 0; i < n; i++) {
		int c = NwccGetC();
		if (c == EOF || (char)c != op[i]) return -1;
	}
	last = (unsigned char)op[n - 1];
	if (isalnum(last) || last == '_') {
		int c = NwccGetC();
		if (c != EOF) {
			if (isalnum((unsigned char)c) || c == '_') return -1;
			NwccUnGetC(c);
		}
	}
	if (out_len != NULL) *out_len = n;
	return 0;
}

static const char* NwccOpsFind(const char* const* ops, long base, size_t* out_len)
{
	const char* best = NULL;
	size_t bestlen = 0;
	int i;

	for (i = 0; ops[i] != NULL; i++) {
		size_t len = 0;
		FilePointResume(base);
		if (NwccOpAt(ops[i], &len) == 0 && len > bestlen) {
			best = ops[i];
			bestlen = len;
		}
	}
	FilePointResume(base);
	if (out_len != NULL) *out_len = bestlen;
	return best;
}

int NwccOpMatch(const char* const* ops)
{
	long save, base;
	size_t bestlen = 0;
	const char* best;

	if (ops == NULL || RdFp == NULL) return -1;
	save = FilePointSave();
	SkipSpace();
	base = FilePointSave();
	best = NwccOpsFind(ops, base, &bestlen);
	if (best == NULL) {
		FilePointResume(save);
		return -1;
	}
	FilePointResume(base + (long)bestlen);
	strncpy(TOKEN, best, TOKEN_LEN - 1);
	TOKEN[TOKEN_LEN - 1] = '\0';
	return 0;
}

int NwccOpPeek(const char* const* ops)
{
	long save, base;
	const char* best;
	size_t bestlen = 0;

	if (ops == NULL || RdFp == NULL) return -1;
	save = FilePointSave();
	SkipSpace();
	base = FilePointSave();
	best = NwccOpsFind(ops, base, &bestlen);
	FilePointResume(save);
	return best != NULL ? 0 : -1;
}

/* Read the whole stream into a malloc'ed buffer. */
char* NwccReadAll(FILE* fp, size_t* out_len)
{
	size_t cap = 4096, len = 0;
	char* buf;

	if (out_len != NULL) *out_len = 0;
	if (fp == NULL) return NULL;
	buf = (char*)malloc(cap);
	if (buf == NULL) return NULL;
	for (;;) {
		size_t n;
		if (len + 1 >= cap) {
			char* nb = (char*)realloc(buf, cap * 2);
			if (nb == NULL) { free(buf); return NULL; }
			buf = nb;
			cap *= 2;
		}
		n = fread(buf + len, 1, cap - len - 1, fp);
		if (n == 0) break;
		len += n;
	}
	buf[len] = '\0';
	if (out_len != NULL) *out_len = len;
	return buf;
}

/* Shared file/REPL driver used by interpreter examples. */
void NwccRunSource(NwccSourceHooks* hooks)
{
	char* buf;
	size_t len, cap;

	if (hooks == NULL) return;
	if (hooks->init != NULL) hooks->init(hooks->ud);

	if (RdFp != NULL && RdFp != stdin) {
		size_t n = 0;
		buf = NwccReadAll(RdFp, &n);
		fclose(RdFp);
		RdFp = NULL;
		if (buf != NULL && n > 0 && hooks->run != NULL)
			hooks->run(buf, n, hooks->ud);
		free(buf);
		return;
	}

	if (hooks->banner != NULL) fputs(hooks->banner, stdout);
	buf = NULL;
	len = 0;
	cap = 0;
	for (;;) {
		int c;

		if (hooks->prompt != NULL) {
			fputs(hooks->prompt, stdout);
			fflush(stdout);
		}
		while ((c = fgetc(stdin)) != EOF) {
			if (len + 2 > cap) {
				size_t ncap = cap ? cap * 2 : 1024;
				char* nb;
				while (ncap < len + 2) ncap *= 2;
				nb = (char*)realloc(buf, ncap);
				if (nb == NULL) { free(buf); return; }
				buf = nb;
				cap = ncap;
			}
			buf[len++] = (char)c;
			if (c == '\n') break;
		}
		if (buf != NULL) buf[len] = '\0';
		if (c == EOF && len == 0) break;
		if (hooks->need_more == NULL || !hooks->need_more(buf, len, hooks->ud)) {
			if (hooks->run != NULL) hooks->run(buf, len, hooks->ud);
			len = 0;
			if (buf != NULL) buf[0] = '\0';
		}
		if (c == EOF) break;
	}
	if (len > 0 && hooks->run != NULL) hooks->run(buf, len, hooks->ud);
	free(buf);
	fputs("\n", stdout);
}

/* Terminal helpers (raw mode, non-blocking key, sleep, screen clear, PRNG). */
#if (defined(__unix__) || defined(__APPLE__)) && !defined(__STRICT_ANSI__)
static struct termios NwccTermOrig;
static int NwccTermReady = 0;

void NwccTermRestore(void)
{
	if (NwccTermReady) {
		tcsetattr(STDIN_FILENO, TCSANOW, &NwccTermOrig);
		NwccTermReady = 0;
	}
}

static void NwccTermSigint(int sig)
{
	(void)sig;
	NwccTermRestore();
	signal(SIGINT, SIG_DFL);
	raise(SIGINT);
}

void NwccTermRaw(void)
{
	struct termios t;

	if (NwccTermReady || !isatty(STDIN_FILENO)) return;
	if (tcgetattr(STDIN_FILENO, &NwccTermOrig) != 0) return;
	t = NwccTermOrig;
	t.c_lflag &= ~(tcflag_t)(ICANON | ECHO);
	t.c_cc[VMIN] = 0;
	t.c_cc[VTIME] = 0;
	if (tcsetattr(STDIN_FILENO, TCSANOW, &t) == 0) {
		NwccTermReady = 1;
		atexit(NwccTermRestore);
		signal(SIGINT, NwccTermSigint);
	}
}

double NwccInkey(void)
{
	int fd = STDIN_FILENO;
	fd_set rds;
	struct timeval tv;
	struct termios oldt, t;
	int have_old = 0;
	unsigned char c = 0;
	long r = -1;

	NwccTermRaw();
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
	if (select(fd + 1, &rds, NULL, NULL, &tv) > 0)
		r = (long)read(fd, &c, 1);
	if (have_old) tcsetattr(fd, TCSANOW, &oldt);
	return r == 1 ? (double)c : -1.0;
}

void NwccSleep(double sec)
{
	struct timespec ts;
	long long ns;

	if (!(sec > 0.0)) return;
	ns = (long long)(sec * 1000000000.0);
	if (ns < 0) ns = 0;
	ts.tv_sec = (time_t)(ns / 1000000000LL);
	ts.tv_nsec = (long)(ns % 1000000000LL);
	while (nanosleep(&ts, &ts) != 0 && errno == EINTR) { }
}
#else
void NwccTermRestore(void) { }
void NwccTermRaw(void) { }
double NwccInkey(void) { return -1.0; }
void NwccSleep(double sec)
{
	clock_t start, now;

	if (!(sec > 0.0)) return;
	start = clock();
	do {
		now = clock();
	} while (now != (clock_t)-1 &&
	         (double)(now - start) / (double)CLOCKS_PER_SEC < sec);
}
#endif

static unsigned long long NwccRngState = 0;

double NwccRandom(void)
{
	unsigned long long z;

	if (NwccRngState == 0) {
		NwccRngState = 0x9e3779b97f4a7c15ULL;
#if defined(__unix__) || defined(__APPLE__)
		NwccRngState ^= (unsigned long long)time(NULL);
#endif
		NwccRngState ^= (unsigned long long)(unsigned long)&NwccRngState;
		if (NwccRngState == 0) NwccRngState = 0x9e3779b97f4a7c15ULL;
	}
	z = (NwccRngState += 0x9e3779b97f4a7c15ULL);
	z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
	z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
	z = z ^ (z >> 31);
	return (double)(z >> 11) * (1.0 / 9007199254740992.0);
}

void NwccClrScreen(void)
{
	fputs("\033[2J\033[H", stdout);
	fflush(stdout);
}

/* ---- reusable expression node builder / evaluator ----------------------- */
#define NWCC_EXPR_MAX_STACK 4096
#define NWCC_EXPR_MAX_UNARY 128

static NwccExprNode* NwccExprCur = NULL;
static NwccExprNode* NwccExprLeft = NULL;
static NwccExprNode* NwccExprLeftStack[NWCC_EXPR_MAX_STACK];
static const char* NwccExprOpStack[NWCC_EXPR_MAX_STACK];
static int NwccExprLeftDepth = 0;
static const char* NwccExprPendingOp = NULL;
static const char* NwccExprUnaryStack[NWCC_EXPR_MAX_STACK];
static int NwccExprUnaryDepth = 0;

static NwccExprNode* NwccExprNewNode(int kind)
{
	NwccExprNode* n = (NwccExprNode*)calloc(1, sizeof(NwccExprNode));
	if (n == NULL) ErrorStop("out of memory ");
	n->kind = kind;
	return n;
}

static char* NwccExprDup(const char* s)
{
	size_t len = strlen(s != NULL ? s : "");
	char* p = (char*)malloc(len + 1);
	if (p == NULL) ErrorStop("out of memory ");
	memcpy(p, s != NULL ? s : "", len + 1);
	return p;
}

static void NwccExprFreeTree(NwccExprNode* root)
{
	NwccExprNode** stack;
	size_t cap = 64, n = 0;

	if (root == NULL) return;
	stack = (NwccExprNode**)malloc(cap * sizeof(NwccExprNode*));
	if (stack == NULL) return;
	stack[n++] = root;
	while (n > 0) {
		NwccExprNode* p = stack[--n];
		if (p->left != NULL) {
			if (n == cap) {
				size_t ncap = cap * 2;
				NwccExprNode** ns = (NwccExprNode**)realloc(stack, ncap * sizeof(NwccExprNode*));
				if (ns == NULL) { free(stack); return; }
				stack = ns;
				cap = ncap;
			}
			stack[n++] = p->left;
		}
		if (p->right != NULL) {
			if (n == cap) {
				size_t ncap = cap * 2;
				NwccExprNode** ns = (NwccExprNode**)realloc(stack, ncap * sizeof(NwccExprNode*));
				if (ns == NULL) { free(stack); return; }
				stack = ns;
				cap = ncap;
			}
			stack[n++] = p->right;
		}
		free(p->name);
		free(p);
	}
	free(stack);
}

void NwccExprReset(void)
{
	NwccExprFreeTree(NwccExprCur);
	NwccExprCur = NULL;
	NwccExprLeft = NULL;
	NwccExprLeftDepth = 0;
	NwccExprPendingOp = NULL;
	NwccExprUnaryDepth = 0;
}

void NwccExprAtomNum(void)
{
	NwccExprNode* n = NwccExprNewNode(NWCC_EXPR_NUM);
	n->num = strtod(TOKEN, NULL);
	NwccExprCur = n;
	NwccCommit();
}

void NwccExprAtomValue(double v)
{
	NwccExprNode* n = NwccExprNewNode(NWCC_EXPR_NUM);
	n->num = v;
	NwccExprCur = n;
	NwccCommit();
}

void NwccExprAtomVar(void)
{
	NwccExprNode* n = NwccExprNewNode(NWCC_EXPR_VAR);
	n->name = NwccExprDup(TOKEN);
	NwccExprCur = n;
	NwccCommit();
}

void NwccExprLeftSet(void)
{
	if (NwccExprLeftDepth >= NWCC_EXPR_MAX_STACK)
		ErrorStop("expression nesting too deep ");
	NwccExprLeftStack[NwccExprLeftDepth] = NwccExprLeft;
	NwccExprOpStack[NwccExprLeftDepth] = NwccExprPendingOp;
	NwccExprLeftDepth++;
	NwccExprLeft = NwccExprCur;
	NwccCommit();
}

void NwccExprLeftRestore(void)
{
	if (NwccExprLeftDepth > 0) {
		NwccExprLeftDepth--;
		NwccExprLeft = NwccExprLeftStack[NwccExprLeftDepth];
		NwccExprPendingOp = NwccExprOpStack[NwccExprLeftDepth];
	}
	NwccCommit();
}

void NwccExprSetOp(const char* op)
{
	NwccExprPendingOp = op;
	NwccCommit();
}

void NwccExprCombine(void)
{
	NwccExprNode* n;

	if (NwccExprPendingOp == NULL) return;
	n = NwccExprNewNode(NWCC_EXPR_BINARY);
	n->name = NwccExprDup(NwccExprPendingOp);
	n->left = NwccExprLeft;
	n->right = NwccExprCur;
	NwccExprCur = n;
	NwccExprLeft = n;
	NwccCommit();
}

int NwccExprUnaryRoom(void)
{
	return NwccExprUnaryDepth < NWCC_EXPR_MAX_UNARY ? 1 : 0;
}

void NwccExprUnaryPush(const char* op)
{
	if (NwccExprUnaryDepth >= NWCC_EXPR_MAX_STACK)
		ErrorStop("expression nesting too deep ");
	NwccExprUnaryStack[NwccExprUnaryDepth++] = op;
	NwccCommit();
}

void NwccExprUnaryWrap(void)
{
	NwccExprNode* n;
	const char* op;

	if (NwccExprUnaryDepth <= 0) return;
	op = NwccExprUnaryStack[--NwccExprUnaryDepth];
	n = NwccExprNewNode(NWCC_EXPR_UNARY);
	n->name = NwccExprDup(op);
	n->left = NwccExprCur;
	NwccExprCur = n;
	NwccCommit();
}

NwccExprNode* NwccExprRoot(void)
{
	return NwccExprCur;
}

typedef struct NwccExprVar {
	char* name;
	double value;
} NwccExprVar;

static NwccExprVar* NwccExprVars = NULL;
static int NwccExprNvars = 0;
static int NwccExprVcap = 0;

void NwccExprVarsClear(void)
{
	int i;

	for (i = 0; i < NwccExprNvars; i++) free(NwccExprVars[i].name);
	free(NwccExprVars);
	NwccExprVars = NULL;
	NwccExprNvars = 0;
	NwccExprVcap = 0;
}

void NwccExprVarSet(const char* name, double value)
{
	int i;

	if (name == NULL || name[0] == '\0') return;
	for (i = 0; i < NwccExprNvars; i++) {
		if (strcmp(NwccExprVars[i].name, name) == 0) {
			NwccExprVars[i].value = value;
			return;
		}
	}
	if (NwccExprNvars >= NwccExprVcap) {
		int ncap = NwccExprVcap ? NwccExprVcap * 2 : 32;
		NwccExprVar* nv = (NwccExprVar*)realloc(NwccExprVars,
			(size_t)ncap * sizeof(NwccExprVar));
		if (nv == NULL) ErrorStop("out of memory ");
		NwccExprVars = nv;
		NwccExprVcap = ncap;
	}
	NwccExprVars[NwccExprNvars].name = NwccExprDup(name);
	NwccExprVars[NwccExprNvars].value = value;
	NwccExprNvars++;
}

int NwccExprVarGet(const char* name, double* out)
{
	int i;

	if (name == NULL) return 0;
	for (i = 0; i < NwccExprNvars; i++) {
		if (strcmp(NwccExprVars[i].name, name) == 0) {
			if (out != NULL) *out = NwccExprVars[i].value;
			return 1;
		}
	}
	return 0;
}

#define NWCC_EXPR_MAX_EVAL_DEPTH 4096

static double NwccExprEvalNode(const NwccExprNode* n, int* err, int depth)
{
	double a, b;
	const char* op;

	if (depth > NWCC_EXPR_MAX_EVAL_DEPTH) {
		if (err != NULL) *err = 1;
		return 0.0;
	}
	if (n == NULL) {
		if (err != NULL) *err = 1;
		return 0.0;
	}
	if (n->kind == NWCC_EXPR_NUM) return n->num;
	if (n->kind == NWCC_EXPR_VAR) {
		if (NwccExprVarGet(n->name, &a)) return a;
		if (err != NULL) *err = 1;
		return 0.0;
	}
	if (n->kind == NWCC_EXPR_UNARY) {
		a = NwccExprEvalNode(n->left, err, depth + 1);
		op = n->name != NULL ? n->name : "";
		if (strcmp(op, "-") == 0) return -a;
		if (strcmp(op, "+") == 0) return a;
		if (strcmp(op, "!") == 0 || strcmp(op, "not") == 0)
			return a == 0.0 ? 1.0 : 0.0;
		if (err != NULL) *err = 1;
		return 0.0;
	}
	if (n->kind == NWCC_EXPR_BINARY) {
		a = NwccExprEvalNode(n->left, err, depth + 1);
		b = NwccExprEvalNode(n->right, err, depth + 1);
		op = n->name != NULL ? n->name : "";
		if (strcmp(op, "+") == 0) return a + b;
		if (strcmp(op, "-") == 0) return a - b;
		if (strcmp(op, "*") == 0) return a * b;
		if (strcmp(op, "/") == 0 || strcmp(op, "div") == 0) {
			if (b == 0.0) {
				if (err != NULL) *err = 1;
				return 0.0;
			}
			return a / b;
		}
		if (strcmp(op, "%") == 0 || strcmp(op, "mod") == 0) {
			long long ia = (long long)a;
			long long ib = (long long)b;
			if (ib == 0) {
				if (err != NULL) *err = 1;
				return 0.0;
			}
			return (double)(ia % ib);
		}
		if (strcmp(op, "<") == 0) return a < b ? 1.0 : 0.0;
		if (strcmp(op, "<=") == 0) return a <= b ? 1.0 : 0.0;
		if (strcmp(op, ">") == 0) return a > b ? 1.0 : 0.0;
		if (strcmp(op, ">=") == 0) return a >= b ? 1.0 : 0.0;
		if (strcmp(op, "==") == 0 || strcmp(op, "=") == 0)
			return a == b ? 1.0 : 0.0;
		if (strcmp(op, "!=") == 0 || strcmp(op, "<>") == 0)
			return a != b ? 1.0 : 0.0;
		if (strcmp(op, "&&") == 0 || strcmp(op, "and") == 0)
			return (a != 0.0 && b != 0.0) ? 1.0 : 0.0;
		if (strcmp(op, "||") == 0 || strcmp(op, "or") == 0)
			return (a != 0.0 || b != 0.0) ? 1.0 : 0.0;
		if (err != NULL) *err = 1;
		return 0.0;
	}
	if (err != NULL) *err = 1;
	return 0.0;
}

double NwccExprValue(const NwccExprNode* n, int* err)
{
	if (err != NULL) *err = 0;
	return NwccExprEvalNode(n, err, 0);
}

double NwccExprEvalRoot(int* err)
{
	if (err != NULL) *err = 0;
	return NwccExprEvalNode(NwccExprCur, err, 0);
}

long FilePointSave()
{
	long p = ftell(RdFp);
	if (p < 0) return p;
	return p - NwccPushbackLen;
}

void FilePointResume(long tellpt)
{
	NwccPushbackLen = 0;
	fseek(RdFp, tellpt, 0);
}


void SkipComment(void)
{
	for (;;) {
		int ci;
		int matchedComment = 0;

		for (ci = 0; ci < NwccNLineComments; ci++) {
			const char* m = NwccLineCommentBuf[ci];
			int n, k, ok;
			char got[NWCC_LINE_COMMENT_LEN];

			if ((char)Char != m[0]) continue;
			n = (int)strlen(m);
			if (n <= 1) { matchedComment = 1; break; }
			ok = 0;
			for (k = 1; k < n; k++) {
				int c2 = NwccGetC();
				if (c2 == EOF || (char)c2 != m[k]) break;
				got[k - 1] = (char)c2;
			}
			if (k == n) ok = 1;
			if (ok) { matchedComment = 1; break; }
			for (k = k - 2; k >= 0; k--) NwccUnGetC((unsigned char)got[k]);
		}
		if (matchedComment) {
			int c;
			for (;;) {
				c = NwccGetC();
				if (c == '\n' || c == EOF) break;
			}
			if (c == EOF) { Char = EOF; return; }
			Char = NwccGetC();
			if (Char == EOF) return;
			continue;
		}

		for (ci = 0; ci < NwccNBlockComments; ci++) {
			const char* st = NwccBlockCommentStart[ci];
			const char* en = NwccBlockCommentEnd[ci];
			int n, k, ok, elen, mi;
			char got[NWCC_LINE_COMMENT_LEN];

			if ((char)Char != st[0]) continue;
			n = (int)strlen(st);
			if (n <= 1) {
				ok = 1;
			} else {
				ok = 0;
				for (k = 1; k < n; k++) {
					int c2 = NwccGetC();
					if (c2 == EOF || (char)c2 != st[k]) break;
					got[k - 1] = (char)c2;
				}
				if (k == n) ok = 1;
				if (!ok) {
					for (k = k - 2; k >= 0; k--)
						NwccUnGetC((unsigned char)got[k]);
				}
			}
			if (ok) {
				elen = (int)strlen(en);
				mi = 0;
				for (;;) {
					int c = NwccGetC();
					if (c == EOF) ErrorStop("unterminated comment ");
					if ((char)c == en[mi]) {
						mi++;
						if (mi == elen) break;
					} else if ((char)c == en[0]) {
						mi = 1;
					} else {
						mi = 0;
					}
				}
				Char = NwccGetC();
				if (Char == EOF) return;
				matchedComment = 1;
				break;
			}
		}
		if (matchedComment) continue;

		if (Char != '/') return;
		{
			int c = NwccGetC();
			if (c == '/') {
				for (;;) {
					c = NwccGetC();
					if (c == '\n' || c == EOF) break;
				}
				if (c == EOF) { Char = EOF; return; }
				Char = NwccGetC();
				if (Char == EOF) return;
				continue;
			} else if (c == '*') {
				int depth = 1;
				int prev = 0;
				while (depth > 0) {
					c = NwccGetC();
					if (c == EOF) ErrorStop("unterminated comment ");
					if (prev == '/' && c == '*') {
						depth++;
						prev = 0;
					} else if (prev == '*' && c == '/') {
						depth--;
						prev = 0;
					} else {
						prev = c;
					}
				}
				Char = NwccGetC();
				if (Char == EOF) return;
				continue;
			} else {
				if (c != EOF) NwccUnGetC(c);
				return;
			}
		}
	}
}

int GetChar()
{
	Char = NwccGetC();

	SkipComment();
	return Char;
}

void UnGetChar(int c)
{
	NwccUnGetC(c);
}

void PutChar(int Char)
{
	if(fputc(Char,pr) == EOF){
		ErrorStop("can't write file ");
	}
}

void SkipSpace()
{
	int c;

	do{
		c = GetChar();
	}while(NwccIsSpaceChar(c));
	UnGetChar(c);

}

int CHECK(const char* Pt)
{
	long	TelSav;
	int	r;

	TelSav = FilePointSave();
	r = COMP(Pt);
	FilePointResume(TelSav);
	return r;	
}


int NotSkipSpCOMP(const char* Pt)
{
	long	TelSav;
	int	c;

	if (Pt == NULL || *Pt == '\0') {
		return -1;
	}

	TelSav = FilePointSave();
	while (*Pt) {
		c = NwccGetC();
		if (c == EOF || (char)c != *Pt) {
			FilePointResume(TelSav);
			return -1;
		}
		Pt++;
	}
	return 0;
}

int COMP(const char* Pt)
{
	long	TelSav;
	int	r, c;
	size_t	len;
	unsigned char last;

	if (Pt == NULL || *Pt == '\0') {
		return -1;
	}

	TelSav = FilePointSave();

	SkipSpace();

	r = NotSkipSpCOMP(Pt);

	if (r != 0) {
		FilePointResume(TelSav);
		return r;
	}

	len = strlen(Pt);
	last = (unsigned char)Pt[len - 1];
	if (isalnum(last) || last == '_') {
		c = NwccGetC();
		if (c != EOF) {
			if (isalnum((unsigned char)c) || c == '_') {
				FilePointResume(TelSav);
				return -1;
			}
			NwccUnGetC(c);
		}
	}
	NwccSetTokPos(FilePointSave() >= (long)len ? FilePointSave() - (long)len : 0);
	if (NwccTraceTokens) fprintf(stderr, "tok lit %s @%d:%d\n", Pt, NwccTokLine, NwccTokCol);
	return 0;
}

int 	LineNumber()
{
	int line = 1;
	int col = 1;

	if (RdFp == NULL) return 1;
	NwccPosLineCol(FilePointSave(), &line, &col);
	return line;
}

static void ErrorStopExitAt(const char* msg, long where)
{
	int	LineNo = 1;
	int	ColNo = 1;
	long	pos;
	char	linebuf[256];
	int	nread = 0, i;

	if (msg == NULL || msg[0] == '\0') {
		msg = "Syntax Error ";
	}

	pos = where;
	if (pos < 0 && RdFp != NULL) pos = FilePointSave();
	if (RdFp != NULL && pos >= 0) {
		long line_start;
		int c;
		NwccPosLineCol(pos, &LineNo, &ColNo);
		line_start = pos - (long)(ColNo - 1);
		if (line_start < 0) line_start = 0;
		fseek(RdFp, line_start, SEEK_SET);
		while (nread < (int)sizeof(linebuf) - 1) {
			c = fgetc(RdFp);
			if (c == EOF || c == '\n') break;
			if (c == '\t') c = ' ';
			linebuf[nread++] = (char)c;
		}
		linebuf[nread] = '\0';
		fprintf(stderr, "# %d:%d : error... %s\n", LineNo, ColNo, msg);
		if (nread > 0) {
			int caret = ColNo - 1;
			if (caret > nread) caret = nread;
			fprintf(stderr, "    %s\n    ", linebuf);
			for (i = 0; i < caret; i++) fputc(' ', stderr);
			fprintf(stderr, "^\n");
		}
	} else {
		fprintf(stderr, "# %d : error... %s\n", LineNo, msg);
	}

	if (pr != NULL && pr != stdout) {
		fclose(pr);
	}
	pr = NULL;
	if (OutputFileName[0] != '\0') {
		remove(OutputFileName);
	}
	ErrorFlg = -1;
	exit(1);
}

static void ErrorStopExit(const char* msg)
{
	ErrorStopExitAt(msg, -1);
}

void ErrorStopBest(const char* msg)
{
	long pos = NwccBestPos;

	if (pos >= 0 && RdFp != NULL) {
		long cur = ftell(RdFp);
		if (cur >= 0 && fseek(RdFp, pos, SEEK_SET) == 0) {
			int c;
			while ((c = fgetc(RdFp)) != EOF && (c == ' ' || c == '\t' || c == '\r' || c == '\n')) pos++;
			fseek(RdFp, cur, SEEK_SET);
		}
	}
	ErrorStopExitAt(msg, pos);
}

/* Print the current error without exiting and clear the error state.
   Used by the RECOVER(...) grammar construct for multi-error parsing. */
void NwccRecoverReport(void)
{
	const char* msg = NwccGetErrorMsg();
	long pos = NwccBestPos;
	int LineNo = 1, ColNo = 1;

	if (RdFp != NULL) {
		long phys = ftell(RdFp);
		if (pos < 0) pos = FilePointSave();
		if (pos >= 0) {
			long line_start;
			char linebuf[256];
			int nread = 0, i, c;
			if (fseek(RdFp, pos, SEEK_SET) == 0) {
				while ((c = fgetc(RdFp)) != EOF && (c == ' ' || c == '\t' || c == '\r' || c == '\n')) pos++;
			}
			NwccPosLineCol(pos, &LineNo, &ColNo);
			line_start = pos - (long)(ColNo - 1);
			if (line_start < 0) line_start = 0;
			if (fseek(RdFp, line_start, SEEK_SET) == 0) {
				while (nread < (int)sizeof(linebuf) - 1) {
					c = fgetc(RdFp);
					if (c == EOF || c == '\n') break;
					if (c == '\t') c = ' ';
					linebuf[nread++] = (char)c;
				}
			}
			linebuf[nread] = '\0';
			fprintf(stderr, "# %d:%d : error... %s\n", LineNo, ColNo, msg);
			if (nread > 0) {
				int caret = ColNo - 1;
				if (caret > nread) caret = nread;
				fprintf(stderr, "    %s\n    ", linebuf);
				for (i = 0; i < caret; i++) fputc(' ', stderr);
				fprintf(stderr, "^\n");
			}
		} else {
			fprintf(stderr, "# %d : error... %s\n", LineNo, msg);
		}
		if (phys >= 0) fseek(RdFp, phys, SEEK_SET);
	} else {
		fprintf(stderr, "# %d : error... %s\n", LineNo, msg);
	}
	NwccErrorCount++;
	NwccBestPos = -1;
	NwccBestMsg[0] = '\0';
	NwccExpected[0] = '\0';
	NwccBestRules[0] = '\0';
	NwccBestOverride = 0;
	MESG = NULL;
}

/* Skip input until one of the terminator strings is found (and consume it).
   String literals ("..." / '...') are skipped so delimiters inside strings do
   not stop the scan.  Arguments are terminated by (const char*)NULL. */
void NwccRecoverSkipTo(const char* first, ...)
{
	const char* pats[32];
	size_t patlen[32];
	int np = 0;
	int i, c;
	char window[256];
	int wlen = 0, maxlen = 0;
	int in_str = 0, esc = 0;
	char q = 0;
	va_list ap;

	if (first != NULL && first[0] != '\0') {
		pats[np] = first;
		patlen[np] = strlen(first);
		np++;
	}
	va_start(ap, first);
	while (np < 32) {
		const char* p = va_arg(ap, const char*);
		if (p == NULL) break;
		if (p[0] == '\0') continue;
		pats[np] = p;
		patlen[np] = strlen(p);
		np++;
	}
	va_end(ap);
	for (i = 0; i < np; i++) {
		if ((int)patlen[i] > maxlen) maxlen = (int)patlen[i];
	}
	if (maxlen >= (int)sizeof(window)) maxlen = (int)sizeof(window) - 1;
	if (maxlen <= 0) return;

	while ((c = NwccGetC()) != EOF) {
		if (in_str) {
			if (esc) esc = 0;
			else if (c == '\\') esc = 1;
			else if (c == q) in_str = 0;
			continue;
		}
		if (c == '"' || c == '\'') {
			in_str = 1;
			q = (char)c;
			esc = 0;
			wlen = 0;
			continue;
		}
		if (maxlen > 0 && wlen >= maxlen) {
			memmove(window, window + wlen - (maxlen - 1), (size_t)(maxlen - 1));
			wlen = maxlen - 1;
		}
		if (wlen < (int)sizeof(window)) window[wlen++] = (char)c;
		for (i = 0; i < np; i++) {
			if (patlen[i] <= (size_t)wlen &&
			    memcmp(window + wlen - patlen[i], pats[i], patlen[i]) == 0) {
				return;
			}
		}
	}
}

void ErrorStop(const char* fmt, ...)
{
	va_list	argptr;
	char msg[1024];

	if (fmt == NULL) {
		fmt = "Syntax Error ";
	}

	va_start(argptr, fmt);
	vsnprintf(msg, sizeof(msg), fmt, argptr);
	va_end(argptr);

	ErrorStopExit(msg);
}

void ErrorStopMsg(const char* msg)
{
	ErrorStopExit(msg);
}

void	UNTIL(const char* s)
{
	const	char	*Pt;
	int	c;
	int	matchFlg = 0;
	long	tellsave;

	if (s == NULL || *s == '\0') {
		return;
	}

	while (matchFlg == 0) {
		c = NwccGetC();
		if (c == EOF) {
			ErrorStop("end of file while looking for \"%s\"", s);
		}
		if ((char)c != *s) {
			PutChar(c);
			continue;
		}

		Pt = s + 1;
		tellsave = FilePointSave() - 1;
		matchFlg = 1;
		while (*Pt) {
			c = NwccGetC();
			if (c == EOF) {
				ErrorStop("end of file while looking for \"%s\"", s);
			}
			if ((char)c != *Pt) {
				FilePointResume(tellsave);
				c = NwccGetC();
				PutChar(c);
				matchFlg = 0;
				break;
			}
			Pt++;
		}
	}
}

void	SKIP(const char* s)
{
	const	char	*Pt;
	int	c;

	if (s == NULL || *s == '\0') {
		return;
	}

	for (;;) {
		do {
			c = NwccGetC();
			if (c == EOF) {
				ErrorStop("end of file while looking for \"%s\"", s);
			}
		} while ((char)c != *s);

		Pt = s + 1;
		while (*Pt) {
			c = NwccGetC();
			if (c == EOF) {
				ErrorStop("end of file while looking for \"%s\"", s);
			}
			if ((char)c != *Pt) {
				break;
			}
			Pt++;
		}
		if (*Pt == '\0') {
			return;
		}
	}
}


int	NotSkipSpNOT(const char* s)
{
	long	TelSav;
	int	rc;

	TelSav = FilePointSave();
	rc = !NotSkipSpCOMP(s);
	FilePointResume(TelSav);
	return rc;
}

int	NOT(const char* s)
{
	long	TelSav;
	int	rc;

	TelSav = FilePointSave();
	rc = !COMP(s);
	FilePointResume(TelSav);
	return rc;
}

int C()
{
	Char = NwccGetC();

	return 0;
}


int	Eof()
{
	long TelSav = FilePointSave();
	int saveChar = Char;
	int c;

	do {
		c = GetChar();
	} while (c != EOF && NwccIsSpaceChar(c));

	Char = saveChar;
	FilePointResume(TelSav);

	return (c == EOF) ? 0 : -1;
}

int	NotEof()
{
	long TelSav = FilePointSave();
	int saveChar = Char;
	int c;

	do {
		c = GetChar();
	} while (c != EOF && NwccIsSpaceChar(c));

	Char = saveChar;
	FilePointResume(TelSav);

	return (c == EOF) ? -1 : 0;
}


int N()
{
	C();

	if (!isdigit(Char)) {
		UnGetChar(Char);
		return -1;
	}

	return 0;
}

int A()
{
	C();

	if (!isalpha(Char) && (Char != '_') ) {
		UnGetChar(Char);
		return -1;
	}

	return 0;
}

int AN()
{
	C();

	if (!isalnum(Char) && (Char != '_')) {
		UnGetChar(Char);
		return -1;
	}

	return 0;
}

int SPACE()
{
	C();

	if (!NwccIsSpaceChar(Char)) {
		UnGetChar(Char);
		return -1;
	}

	return 0;
}

void SetToken(int c)
{
	if (c < 0) {
		c = 0;
	}
	if (c & 0xff00) {
		if (tokenPt > TOKEN_LEN - 2) {
			ErrorStop("Too long token ");
		}
		TOKEN[tokenPt] = (char)((c >> 8) & 0xff);
		tokenPt++;
		TOKEN[tokenPt] = (char)(c & 0xff);
		tokenPt++;
	} else {
		if (tokenPt >= TOKEN_LEN) {
			ErrorStop("Too long token ");
		}
		TOKEN[tokenPt] = (char)c;
		tokenPt++;
	}
}



int FNUM()
{
	long	tellsave;
	int	saw_dot = 0;
	int	had_digit = 0;

	tellsave = FilePointSave();
	SkipSpace();
	NwccSetTokPos(FilePointSave());
	tokenPt = 0;

	C();
	if (Char == '.') {
		saw_dot = 1;
		SetToken(Char);
		C();
	} else if (!isdigit(Char)) {
		FilePointResume(tellsave);
		tokenPt = 0;
		TOKEN[0] = '\0';
		return -1;
	}

	while (isdigit(Char)) {
		had_digit = 1;
		SetToken(Char);
		C();
	}

	if (!saw_dot && Char == '.') {
		saw_dot = 1;
		SetToken(Char);
		C();
		while (isdigit(Char)) {
			had_digit = 1;
			SetToken(Char);
			C();
		}
	}

	if (!had_digit) {
		FilePointResume(tellsave);
		tokenPt = 0;
		TOKEN[0] = '\0';
		return -1;
	}

	if (Char == 'e' || Char == 'E') {
		SetToken(Char);
		C();
		if (Char == '+' || Char == '-') {
			SetToken(Char);
			C();
		}
		if (!isdigit(Char)) {
			FilePointResume(tellsave);
			tokenPt = 0;
			TOKEN[0] = '\0';
			return -1;
		}
		while (isdigit(Char)) {
			SetToken(Char);
			C();
		}
	}

	if (Char == '.') {
		FilePointResume(tellsave);
		tokenPt = 0;
		TOKEN[0] = '\0';
		return -1;
	}

	if (Char != EOF) {
		UnGetChar(Char);
	}
	SetToken('\0');
	NwccTraceTok("FNUM");
	return 0;
}

int STRINGS()
{
	char	qt;
	int	c;

	SkipSpace();
	NwccSetTokPos(FilePointSave());
	tokenPt = 0;

	C();
	if ((Char != '"') && (Char != '\'')) {
		UnGetChar(Char);
		return -1;
	}
	qt = Char;

	for (;;) {
		c = NwccGetC();
		if (c == EOF) {
			ErrorStop("unterminated string ");
		}
		if (c == qt) {
			Char = c;
			SetToken(0);
			NwccTraceTok("STRINGS");
			return 0;
		}
		SetToken(c);
	}
}


int HEXNUM(void)
{
	long tellsave;
	int c;
	int ndig = 0;

	tellsave = FilePointSave();
	SkipSpace();
	NwccSetTokPos(FilePointSave());
	tokenPt = 0;
	c = NwccGetC();
	if (c != '0') { FilePointResume(tellsave); tokenPt = 0; TOKEN[0] = '\0'; return -1; }
	SetToken(c);
	c = NwccGetC();
	if (c != 'x' && c != 'X') { FilePointResume(tellsave); tokenPt = 0; TOKEN[0] = '\0'; return -1; }
	SetToken(c);
	for (;;) {
		c = NwccGetC();
		if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')) {
			SetToken(c);
			ndig++;
		} else if (c == '_' && ndig > 0) {
			SetToken(c);
		} else {
			break;
		}
	}
	if (ndig == 0) { FilePointResume(tellsave); tokenPt = 0; TOKEN[0] = '\0'; return -1; }
	if (c != EOF) NwccUnGetC(c);
	SetToken('\0');
	NwccTraceTok("HEXNUM");
	return 0;
}

int BINNUM(void)
{
	long tellsave;
	int c;
	int ndig = 0;

	tellsave = FilePointSave();
	SkipSpace();
	NwccSetTokPos(FilePointSave());
	tokenPt = 0;
	c = NwccGetC();
	if (c != '0') { FilePointResume(tellsave); tokenPt = 0; TOKEN[0] = '\0'; return -1; }
	SetToken(c);
	c = NwccGetC();
	if (c != 'b' && c != 'B') { FilePointResume(tellsave); tokenPt = 0; TOKEN[0] = '\0'; return -1; }
	SetToken(c);
	for (;;) {
		c = NwccGetC();
		if (c == '0' || c == '1') {
			SetToken(c);
			ndig++;
		} else if (c == '_' && ndig > 0) {
			SetToken(c);
		} else {
			break;
		}
	}
	if (ndig == 0) { FilePointResume(tellsave); tokenPt = 0; TOKEN[0] = '\0'; return -1; }
	if (c != EOF) NwccUnGetC(c);
	SetToken('\0');
	NwccTraceTok("BINNUM");
	return 0;
}

int CSTRINGS(void)
{
	char	qt;
	int	c;

	SkipSpace();
	NwccSetTokPos(FilePointSave());
	tokenPt = 0;

	C();
	if ((Char != '"') && (Char != '\'')) {
		UnGetChar(Char);
		tokenPt = 0;
		TOKEN[0] = '\0';
		return -1;
	}
	qt = Char;

	for (;;) {
		c = NwccGetC();
		if (c == EOF) {
			ErrorStop("unterminated string ");
		}
		if (c == qt) {
			Char = c;
			SetToken(0);
			NwccTraceTok("CSTRINGS");
			return 0;
		}
		if (c == '\\') {
			int e = NwccGetC();
			if (e == EOF) {
				ErrorStop("unterminated string ");
			}
			switch (e) {
			case 'n': SetToken('\n'); break;
			case 't': SetToken('\t'); break;
			case 'r': SetToken('\r'); break;
			case 'a': SetToken('\a'); break;
			case 'b': SetToken('\b'); break;
			case 'f': SetToken('\f'); break;
			case 'v': SetToken('\v'); break;
			case 'x': {
				int v = 0;
				int k;
				for (k = 0; k < 2; k++) {
					int h = NwccGetC();
					int d;
					if (h >= '0' && h <= '9') d = h - '0';
					else if (h >= 'a' && h <= 'f') d = h - 'a' + 10;
					else if (h >= 'A' && h <= 'F') d = h - 'A' + 10;
					else { if (h != EOF) NwccUnGetC(h); break; }
					v = v * 16 + d;
				}
				SetToken(v);
				break;
			}
			default: SetToken(e); break;
			}
		} else {
			SetToken(c);
		}
	}
}

int CR()
{
	for(;;) {
		C();
		if (Char == '\n') {
			return 0;
		} else if (Char == EOF) {
			return 0;
		} else if (Char > ' ') {
			UnGetChar(Char);
			return -1;
		}

	}

}


int OP(void)
{
	long save;
	const char* best = NULL;
	size_t best_len = 0;
	int i;

	if (RdFp == NULL || NwccNOperators <= 0) return -1;
	save = FilePointSave();
	for (i = 0; i < NwccNOperators; i++) {
		const char* op = NwccOperatorBuf[i];
		size_t len = strlen(op);
		unsigned char last;
		int ok;

		FilePointResume(save);
		SkipSpace();
		if (NotSkipSpCOMP(op) != 0) continue;
		ok = 1;
		last = (unsigned char)op[len - 1];
		if (isalnum(last) || last == '_') {
			int c = NwccGetC();
			if (c != EOF) {
				if (isalnum((unsigned char)c) || c == '_') ok = 0;
				NwccUnGetC(c);
			}
		}
		if (ok && len > best_len) {
			best = op;
			best_len = len;
		}
	}
	if (best == NULL) {
		FilePointResume(save);
		return -1;
	}
	FilePointResume(save);
	SkipSpace();
	{
		long start = FilePointSave();
		NotSkipSpCOMP(best);
		tokenPt = 0;
		for (i = 0; best[i] != '\0'; i++) SetToken((unsigned char)best[i]);
		SetToken('\0');
		NwccSetTokPos(start);
		NwccTraceTok("OP");
	}
	return 0;
}


int ANY()
{
NwccDepthEnter();
NwccTraceEnter("ANY");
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
extern int AN();
ErrorFlg = AN();
MESG="AN is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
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
}
_nwcc_seq_end_1: ;
}
NwccDepthLeave();
NwccTraceLeave("ANY");
return ErrorFlg;
}

int WRD()
{
NwccDepthEnter();
NwccTraceEnter("WRD");
 {
				     long tellsave;
				     tokenPt = 0;
				     tellsave=FilePointSave();
				     SkipSpace();
				     NwccSetTokPos(FilePointSave());
				
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int AN();
ErrorFlg = AN();
MESG="AN is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
{
  FilePointResume(tellsave); 
}
}
if(!ErrorFlg){
   SetToken(Char); 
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
extern int AN();
ErrorFlg = AN();
MESG="AN is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
   SetToken(Char); 
}
_nwcc_seq_end_4: ;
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_3; }

				     SetToken('\0');
				     NwccTraceTok("WRD");
				   }
				
}
_nwcc_seq_end_3: ;
}
NwccDepthLeave();
NwccTraceLeave("WRD");
return ErrorFlg;
}

int NUM()
{
NwccDepthEnter();
NwccTraceEnter("NUM");
 { 
   long tellsave;   
   tokenPt = 0; 
   tellsave=FilePointSave();  
   SkipSpace(); NwccSetTokPos(FilePointSave()); 
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int N();
ErrorFlg = N();
MESG="N is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
{
  FilePointResume(tellsave); 
}
}
if(!ErrorFlg){
   SetToken(Char); 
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
extern int N();
ErrorFlg = N();
MESG="N is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
   SetToken(Char); 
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
   SetToken('\0');   
   NwccTraceTok("NUM"); 
 
				   }
				
}
_nwcc_seq_end_5: ;
}
NwccDepthLeave();
NwccTraceLeave("NUM");
return ErrorFlg;
}

int ID()
{
NwccDepthEnter();
NwccTraceEnter("ID");
 { 
   long tellsave;   
   tokenPt = 0; 
   tellsave=FilePointSave();  
   SkipSpace(); NwccSetTokPos(FilePointSave()); 
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int A();
ErrorFlg = A();
MESG="A is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
{
  FilePointResume(tellsave); 
}
}
if(!ErrorFlg){
   SetToken(Char); 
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
extern int AN();
ErrorFlg = AN();
MESG="AN is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
   SetToken(Char); 
}
_nwcc_seq_end_8: ;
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_7; }
   SetToken('\0');   
   if (NwccIsKeyword(TOKEN)) { FilePointResume(tellsave); TOKEN[0] = '\0'; tokenPt = 0; ErrorFlg = -1; }   
   if (!ErrorFlg) NwccTraceTok("ID"); 
 
				   }
				
}
_nwcc_seq_end_7: ;
}
NwccDepthLeave();
NwccTraceLeave("ID");
return ErrorFlg;
}

int NwccExpr()
{
NwccDepthEnter();
NwccTraceEnter("NwccExpr");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int NwccExprOr();
ErrorFlg = NwccExprOr();
MESG="NwccExprOr is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
}
_nwcc_seq_end_9: ;
}
NwccDepthLeave();
NwccTraceLeave("NwccExpr");
return ErrorFlg;
}

int NwccExprOr()
{
NwccDepthEnter();
NwccTraceEnter("NwccExprOr");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int NwccExprAnd();
ErrorFlg = NwccExprAnd();
MESG="NwccExprAnd is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
 NwccExprLeftSet(); 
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
extern int NwccExprOrOp();
ErrorFlg = NwccExprOrOp();
MESG="NwccExprOrOp is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
extern int NwccExprAnd();
ErrorFlg = NwccExprAnd();
MESG="NwccExprAnd is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_11; }
 NwccExprCombine(); 
}
_nwcc_seq_end_11: ;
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_10; }
 NwccExprLeftRestore(); 
}
_nwcc_seq_end_10: ;
}
NwccDepthLeave();
NwccTraceLeave("NwccExprOr");
return ErrorFlg;
}

int NwccExprOrOp()
{
NwccDepthEnter();
NwccTraceEnter("NwccExprOrOp");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("||");
MESG="\"||\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
 NwccExprSetOp("||"); 
}
_nwcc_seq_end_12: ;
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
 NwccExprSetOp("or"); 
}
_nwcc_seq_end_13: ;
}
}
NwccDepthLeave();
NwccTraceLeave("NwccExprOrOp");
return ErrorFlg;
}

int NwccExprAnd()
{
NwccDepthEnter();
NwccTraceEnter("NwccExprAnd");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int NwccExprCmp();
ErrorFlg = NwccExprCmp();
MESG="NwccExprCmp is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
 NwccExprLeftSet(); 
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
extern int NwccExprAndOp();
ErrorFlg = NwccExprAndOp();
MESG="NwccExprAndOp is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
extern int NwccExprCmp();
ErrorFlg = NwccExprCmp();
MESG="NwccExprCmp is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_15; }
 NwccExprCombine(); 
}
_nwcc_seq_end_15: ;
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_14; }
 NwccExprLeftRestore(); 
}
_nwcc_seq_end_14: ;
}
NwccDepthLeave();
NwccTraceLeave("NwccExprAnd");
return ErrorFlg;
}

int NwccExprAndOp()
{
NwccDepthEnter();
NwccTraceEnter("NwccExprAndOp");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("&&");
MESG="\"&&\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
 NwccExprSetOp("&&"); 
}
_nwcc_seq_end_16: ;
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
 NwccExprSetOp("and"); 
}
_nwcc_seq_end_17: ;
}
}
NwccDepthLeave();
NwccTraceLeave("NwccExprAndOp");
return ErrorFlg;
}

int NwccExprCmp()
{
NwccDepthEnter();
NwccTraceEnter("NwccExprCmp");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int NwccExprAdd();
ErrorFlg = NwccExprAdd();
MESG="NwccExprAdd is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
 NwccExprLeftSet(); 
{
long _nwcc_opt_pos = FilePointSave();
unsigned long _nwcc_opt_commit = NwccCommitCount;
ErrorFlg = 0; MESG = NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int NwccExprCmpOp();
ErrorFlg = NwccExprCmpOp();
MESG="NwccExprCmpOp is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
extern int NwccExprAdd();
ErrorFlg = NwccExprAdd();
MESG="NwccExprAdd is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_19; }
 NwccExprCombine(); 
}
_nwcc_seq_end_19: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_opt_commit) {
NwccTraceBacktrackStep("optional", _nwcc_opt_pos);
FilePointResume(_nwcc_opt_pos);
ErrorFlg = 0; MESG = NULL;
}
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_18; }
 NwccExprLeftRestore(); 
}
_nwcc_seq_end_18: ;
}
NwccDepthLeave();
NwccTraceLeave("NwccExprCmp");
return ErrorFlg;
}

int NwccExprCmpOp()
{
NwccDepthEnter();
NwccTraceEnter("NwccExprCmpOp");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("<=");
MESG="\"<=\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
 NwccExprSetOp("<="); 
}
_nwcc_seq_end_20: ;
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
 NwccExprSetOp(">="); 
}
_nwcc_seq_end_21: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("!=");
MESG="\"!=\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
 NwccExprSetOp("!="); 
}
_nwcc_seq_end_22: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("==");
MESG="\"==\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
 NwccExprSetOp("=="); 
}
_nwcc_seq_end_23: ;
}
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
 NwccExprSetOp("<>"); 
}
_nwcc_seq_end_24: ;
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
 NwccExprSetOp("<"); 
}
_nwcc_seq_end_25: ;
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
 NwccExprSetOp(">"); 
}
_nwcc_seq_end_26: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("=");
MESG="\"=\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
 NwccExprSetOp("="); 
}
_nwcc_seq_end_27: ;
}
}
NwccDepthLeave();
NwccTraceLeave("NwccExprCmpOp");
return ErrorFlg;
}

int NwccExprAdd()
{
NwccDepthEnter();
NwccTraceEnter("NwccExprAdd");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int NwccExprMul();
ErrorFlg = NwccExprMul();
MESG="NwccExprMul is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
 NwccExprLeftSet(); 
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
extern int NwccExprAddOp();
ErrorFlg = NwccExprAddOp();
MESG="NwccExprAddOp is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
extern int NwccExprMul();
ErrorFlg = NwccExprMul();
MESG="NwccExprMul is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_29; }
 NwccExprCombine(); 
}
_nwcc_seq_end_29: ;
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_28; }
 NwccExprLeftRestore(); 
}
_nwcc_seq_end_28: ;
}
NwccDepthLeave();
NwccTraceLeave("NwccExprAdd");
return ErrorFlg;
}

int NwccExprAddOp()
{
NwccDepthEnter();
NwccTraceEnter("NwccExprAddOp");
ErrorFlg = 0;
MESG=NULL;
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
 NwccExprSetOp("+"); 
}
_nwcc_seq_end_30: ;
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
 NwccExprSetOp("-"); 
}
_nwcc_seq_end_31: ;
}
}
NwccDepthLeave();
NwccTraceLeave("NwccExprAddOp");
return ErrorFlg;
}

int NwccExprMul()
{
NwccDepthEnter();
NwccTraceEnter("NwccExprMul");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int NwccExprUnary();
ErrorFlg = NwccExprUnary();
MESG="NwccExprUnary is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
 NwccExprLeftSet(); 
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
extern int NwccExprMulOp();
ErrorFlg = NwccExprMulOp();
MESG="NwccExprMulOp is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
extern int NwccExprUnary();
ErrorFlg = NwccExprUnary();
MESG="NwccExprUnary is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_33; }
 NwccExprCombine(); 
}
_nwcc_seq_end_33: ;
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_32; }
 NwccExprLeftRestore(); 
}
_nwcc_seq_end_32: ;
}
NwccDepthLeave();
NwccTraceLeave("NwccExprMul");
return ErrorFlg;
}

int NwccExprMulOp()
{
NwccDepthEnter();
NwccTraceEnter("NwccExprMulOp");
ErrorFlg = 0;
MESG=NULL;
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
 NwccExprSetOp("*"); 
}
_nwcc_seq_end_34: ;
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("/");
MESG="\"/\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
 NwccExprSetOp("/"); 
}
_nwcc_seq_end_35: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("%");
MESG="\"%\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
 NwccExprSetOp("%"); 
}
_nwcc_seq_end_36: ;
}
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
 NwccExprSetOp("div"); 
}
_nwcc_seq_end_37: ;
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
 NwccExprSetOp("mod"); 
}
_nwcc_seq_end_38: ;
}
}
NwccDepthLeave();
NwccTraceLeave("NwccExprMulOp");
return ErrorFlg;
}

int NwccExprUnary()
{
NwccDepthEnter();
NwccTraceEnter("NwccExprUnary");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
ErrorFlg = !( NwccExprUnaryRoom() );
if (ErrorFlg) { MESG = "semantic predicate failed "; NwccNoteError(MESG); }
if(!ErrorFlg){
extern int NwccExprUnaryOp();
ErrorFlg = NwccExprUnaryOp();
MESG="NwccExprUnaryOp is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_39; }
extern int NwccExprUnary();
ErrorFlg = NwccExprUnary();
MESG="NwccExprUnary is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_39; }
 NwccExprUnaryWrap(); 
}
_nwcc_seq_end_39: ;
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
extern int NwccExprPrimary();
ErrorFlg = NwccExprPrimary();
MESG="NwccExprPrimary is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
}
_nwcc_seq_end_40: ;
}
}
NwccDepthLeave();
NwccTraceLeave("NwccExprUnary");
return ErrorFlg;
}

int NwccExprUnaryOp()
{
NwccDepthEnter();
NwccTraceEnter("NwccExprUnaryOp");
ErrorFlg = 0;
MESG=NULL;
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
 NwccExprUnaryPush("+"); 
}
_nwcc_seq_end_41: ;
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
 NwccExprUnaryPush("-"); 
}
_nwcc_seq_end_42: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("!");
MESG="\"!\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
 NwccExprUnaryPush("!"); 
}
_nwcc_seq_end_43: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("not");
MESG="\"not\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
 NwccExprUnaryPush("!"); 
}
_nwcc_seq_end_44: ;
}
}
NwccDepthLeave();
NwccTraceLeave("NwccExprUnaryOp");
return ErrorFlg;
}

int NwccExprPrimary()
{
NwccDepthEnter();
NwccTraceEnter("NwccExprPrimary");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int FNUM();
ErrorFlg = FNUM();
MESG="FNUM is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
 NwccExprAtomNum(); 
}
_nwcc_seq_end_45: ;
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
 NwccExprAtomNum(); 
}
_nwcc_seq_end_46: ;
}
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
 NwccExprAtomValue(1.0); 
}
_nwcc_seq_end_47: ;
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
 NwccExprAtomValue(0.0); 
}
_nwcc_seq_end_48: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
extern int ID();
ErrorFlg = ID();
MESG="ID is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
 NwccExprAtomVar(); 
}
_nwcc_seq_end_49: ;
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
extern int NwccExpr();
ErrorFlg = NwccExpr();
MESG="NwccExpr is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_50; }
ErrorFlg = COMP(")");
MESG="\")\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_50; }
}
_nwcc_seq_end_50: ;
}
}
NwccDepthLeave();
NwccTraceLeave("NwccExprPrimary");
return ErrorFlg;
}

