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
extern int Directive();
extern int Nwcc();
extern int Expression();
extern int ErrMESG();
extern int ErrAction();
extern int Action();
extern int Term();
extern int FactorS();
extern int Factor();
extern int block();
extern int loop();

/* NWCC_NO_ACTION_COMMIT */
#include <sys/stat.h>
#include <errno.h>
#include <unistd.h>
#include <limits.h>
#include <iterator>
#include <stdarg.h>
#include <algorithm>
#include <dirent.h>
#include <sys/wait.h>
/* ---- generator state for backtracking / lookahead / diagnostics / header ---- */
static int NwccEmitCommit = 0;
static int NwccLookaheadDepth = 0;
static int NwccSkipAction = 0;
static int NwccHasSyntax = 0;
static FILE* NwccRealPr = NULL;
static char* NwccBuf = NULL;
static size_t NwccBufLen = 0;
static size_t NwccHeaderLen = 0;
static size_t NwccLeadingLen = 0;
static std::vector<std::string> NwccRuleNames;
static int NwccTermCounter = 0;
static std::vector<int> NwccTermStack;
static int NwccSeqCounter = 0;
static std::vector<int> NwccSeqStack;
static int NwccTermDepth = 0;
static int NwccAtStart = 0;
static char NwccCurRule[256] = {0};
static std::vector<std::string> NwccBlockStarts;
static std::vector<std::string> NwccBlockEnds;
static std::vector<std::string> NwccKeywords;
static std::string NwccSpaceChars;
static int NwccCTarget = 0;
static int NwccStaticFuncs = 0;
static int NwccUseCtx = 0;
static std::string NwccPendingRuleName;
static std::string NwccPendingRuleType;
static std::map<std::string, std::string> NwccRuleTypeMap;
static std::string NwccCaptureName;
static int NwccCaptureUsed = 0;
static int NwccDirectiveCount = 0;
static std::string NwccPendingBlockStart;
static std::vector<std::string> NwccOptimisticCalls;
static int NwccNoActionCommit = 0;
static std::vector<std::string> NwccComments;
static std::vector<std::string> NwccOperators;

/* ---- grammar linter and static analysis ---- */
struct NwccLintRule {
	std::string name;
	int line;
	int nullable;
	std::vector<std::string> refs;
	std::vector<std::string> first;
};
static std::vector<NwccLintRule> NwccLintRules;
static std::map<std::string,int> NwccLintIndex;
static int NwccLintCur = -1;
static int NwccLintLeading = 1;
static int NwccLintSeqNull = 1;
static int NwccLintLastNullable = 0;
static std::string NwccLintEntry;
static int NwccPendingRuleLine = 1;
struct NwccLintFrame { int kind; int leading; int seq_null; int base_leading; int alt_null; };
static std::vector<NwccLintFrame> NwccLintStack;
struct NwccLintWarning { int line; int check_only; std::string msg; };
static std::vector<NwccLintWarning> NwccLintWarnings;

static int NwccLintIsBuiltin(const std::string& n)
{
	static const char* names[] = {"ID","WRD","NUM","FNUM","ANY","A","AN","N","SPACE","STRINGS","CSTRINGS","CR","C","Eof","NotEof","HEXNUM","BINNUM","OP","J","JA","NwccExpr","NwccExprOr","NwccExprOrOp","NwccExprAnd","NwccExprAndOp","NwccExprCmp","NwccExprCmpOp","NwccExprAdd","NwccExprAddOp","NwccExprMul","NwccExprMulOp","NwccExprUnary","NwccExprUnaryOp","NwccExprPrimary",NULL};
	for (int i = 0; names[i] != NULL; i++) {
		if (n == names[i]) return 1;
	}
	return 0;
}

static void NwccLintWarn(int line, int check_only, const std::string& msg)
{
	NwccLintWarning w;
	w.line = line; w.check_only = check_only; w.msg = msg;
	NwccLintWarnings.push_back(w);
}

static void NwccLintReset(void)
{
	NwccLintRules.clear();
	NwccLintIndex.clear();
	NwccLintStack.clear();
	NwccLintWarnings.clear();
	NwccLintEntry.clear();
	NwccLintCur = -1;
	NwccLintLeading = 1;
	NwccLintSeqNull = 1;
	NwccLintLastNullable = 0;
}

static void NwccLintRuleStart(const std::string& name, int line)
{
	NwccLintRule r;
	r.name = name;
	r.line = line;
	r.nullable = 0;
	NwccLintRules.push_back(r);
	NwccLintIndex[name] = (int)NwccLintRules.size() - 1;
	NwccLintCur = (int)NwccLintRules.size() - 1;
	NwccLintLeading = 1;
	NwccLintSeqNull = 1;
	NwccLintLastNullable = 0;
	NwccLintStack.clear();
}

static void NwccLintRuleEnd(void)
{
	if (NwccLintCur >= 0) NwccLintRules[NwccLintCur].nullable = NwccLintLastNullable;
	NwccLintCur = -1;
}

static void NwccLintTermEnter(void)
{
	NwccLintFrame f;
	f.kind = 1; f.leading = NwccLintLeading; f.seq_null = NwccLintSeqNull;
	f.base_leading = NwccLintLeading; f.alt_null = 0;
	NwccLintStack.push_back(f);
}

static void NwccLintAltBar(void)
{
	if (!NwccLintStack.empty() && NwccLintStack.back().kind == 1)
		NwccLintLeading = NwccLintStack.back().base_leading;
}

static void NwccLintTermLeave(void)
{
	int nl = 0, leading = 1, seq_null = 1;
	if (!NwccLintStack.empty()) {
		NwccLintFrame f = NwccLintStack.back();
		NwccLintStack.pop_back();
		nl = f.alt_null; leading = f.leading; seq_null = f.seq_null;
	}
	NwccLintLastNullable = nl;
	NwccLintLeading = leading;
	NwccLintSeqNull = seq_null;
}

static void NwccLintSeqEnter(void)
{
	NwccLintFrame f;
	f.kind = 2; f.leading = NwccLintLeading; f.seq_null = NwccLintSeqNull;
	f.base_leading = 0; f.alt_null = 0;
	NwccLintStack.push_back(f);
	NwccLintSeqNull = 1;
}

static void NwccLintSeqLeave(void)
{
	int branch = NwccLintSeqNull;
	if (!NwccLintStack.empty()) {
		NwccLintFrame f = NwccLintStack.back();
		NwccLintStack.pop_back();
		NwccLintLeading = f.leading;
		NwccLintSeqNull = f.seq_null;
		if (!NwccLintStack.empty() && NwccLintStack.back().kind == 1)
			NwccLintStack.back().alt_null = NwccLintStack.back().alt_null | branch;
		else
			NwccLintLastNullable = branch;
	}
}

static void NwccLintBlockEnter(void)
{
	NwccLintFrame f;
	f.kind = 3; f.leading = NwccLintLeading; f.seq_null = NwccLintSeqNull;
	f.base_leading = 0; f.alt_null = 0;
	NwccLintStack.push_back(f);
}

static void NwccLintBlockLeave(void)
{
	int nl = NwccLintLastNullable;
	if (!NwccLintStack.empty()) {
		NwccLintFrame f = NwccLintStack.back();
		NwccLintStack.pop_back();
		NwccLintLeading = f.leading && nl;
		NwccLintSeqNull = f.seq_null && nl;
	}
}

static void NwccLintOptEnter(void)
{
	NwccLintFrame f;
	f.kind = 4; f.leading = NwccLintLeading; f.seq_null = NwccLintSeqNull;
	f.base_leading = 0; f.alt_null = 0;
	NwccLintStack.push_back(f);
}

static void NwccLintOptLeave(void)
{
	if (!NwccLintStack.empty()) {
		NwccLintFrame f = NwccLintStack.back();
		NwccLintStack.pop_back();
		NwccLintLeading = f.leading;
		NwccLintSeqNull = f.seq_null;
	}
}

static void NwccLintLoopEnter(void)
{
	NwccLintFrame f;
	f.kind = 5; f.leading = NwccLintLeading; f.seq_null = NwccLintSeqNull;
	f.base_leading = 0; f.alt_null = 0;
	NwccLintStack.push_back(f);
}

static void NwccLintLoopLeave(void)
{
	int inner = NwccLintLastNullable;
	if (inner)
		NwccLintWarn(LineNumber(), 0, "loop body can match the empty string; the generated parser will stop with 'endless loop occured' at run time");
	if (!NwccLintStack.empty()) {
		NwccLintFrame f = NwccLintStack.back();
		NwccLintStack.pop_back();
		NwccLintLeading = f.leading;
		NwccLintSeqNull = f.seq_null;
	}
}

static void NwccLintLaEnter(void)
{
	NwccLintFrame f;
	f.kind = 6; f.leading = NwccLintLeading; f.seq_null = NwccLintSeqNull;
	f.base_leading = 0; f.alt_null = 0;
	NwccLintStack.push_back(f);
}

static void NwccLintLaLeave(void)
{
	if (!NwccLintStack.empty()) {
		NwccLintFrame f = NwccLintStack.back();
		NwccLintStack.pop_back();
		NwccLintLeading = f.leading;
		NwccLintSeqNull = f.seq_null;
	}
}

static void NwccLintRef(const char* name)
{
	std::string n = name ? name : "";
	if (NwccLintCur < 0) return;
	if (NwccLintIsBuiltin(n)) {
		NwccLintLeading = 0;
		NwccLintSeqNull = 0;
		return;
	}
	NwccLintRules[NwccLintCur].refs.push_back(n);
	if (NwccLintLeading) NwccLintRules[NwccLintCur].first.push_back(n);
	NwccLintLeading = 0;
	NwccLintSeqNull = 0;
}

static void NwccLintTerminal(void)
{
	if (NwccLintCur >= 0) {
		NwccLintLeading = 0;
		NwccLintSeqNull = 0;
	}
}

struct NwccLintIterFrame { int idx; size_t next; };

static int NwccLintDfs(int idx, std::map<std::string,int>& color, std::vector<int>& path, std::string& err)
{
	std::vector<NwccLintIterFrame> stack;
	NwccLintIterFrame f0;

	f0.idx = idx;
	f0.next = 0;
	color[NwccLintRules[idx].name] = 1;
	path.push_back(idx);
	stack.push_back(f0);
	while (!stack.empty()) {
		NwccLintIterFrame& top = stack.back();
		int cur = top.idx;
		if (top.next < NwccLintRules[cur].first.size()) {
			const std::string ref = NwccLintRules[cur].first[top.next++];
			std::map<std::string,int>::iterator it = NwccLintIndex.find(ref);
			if (it == NwccLintIndex.end()) continue;
			int col = color[ref];
			if (col == 1) {
				size_t start = 0;
				char lbuf[32];
				snprintf(lbuf, sizeof(lbuf), "%d", NwccLintRules[it->second].line);
				err = "indirect left recursion at line ";
				err += lbuf;
				err += ": ";
				while (start < path.size() && NwccLintRules[path[start]].name != ref) start++;
				for (size_t k = start; k < path.size(); k++) {
					err += NwccLintRules[path[k]].name;
					err += " -> ";
				}
				err += ref;
				return 1;
			}
			if (col == 0) {
				NwccLintIterFrame nf;
				color[ref] = 1;
				path.push_back(it->second);
				nf.idx = it->second;
				nf.next = 0;
				stack.push_back(nf);
			}
		} else {
			color[NwccLintRules[cur].name] = 2;
			path.pop_back();
			stack.pop_back();
		}
	}
	return 0;
}

static std::string NwccLintFinish(void)
{
	std::map<std::string,int> color;
	std::vector<int> path;
	std::string err;
	size_t i, j;

	for (i = 0; i < NwccLintRules.size(); i++) {
		if (color[NwccLintRules[i].name] == 0) {
			if (NwccLintDfs((int)i, color, path, err)) break;
		}
	}

	if (NwccCheckOnly) {
		if (!NwccLintEntry.empty() && NwccLintIndex.find(NwccLintEntry) == NwccLintIndex.end())
			NwccLintWarn(1, 1, "entry rule '" + NwccLintEntry + "' is not defined");
		if (!NwccLintEntry.empty()) {
			for (i = 0; i < NwccLintRules.size(); i++) {
				int used = (NwccLintRules[i].name == NwccLintEntry);
				for (j = 0; j < NwccLintRules.size() && !used; j++) {
					if (j == i) continue;
					for (size_t k = 0; k < NwccLintRules[j].refs.size(); k++) {
						if (NwccLintRules[j].refs[k] == NwccLintRules[i].name) { used = 1; break; }
					}
				}
				if (!used)
					NwccLintWarn(NwccLintRules[i].line, 1, "rule '" + NwccLintRules[i].name + "' is never referenced in this grammar");
			}
		}
		for (i = 0; i < NwccLintRules.size(); i++) {
			for (j = 0; j < NwccLintRules[i].refs.size(); j++) {
				const std::string& r = NwccLintRules[i].refs[j];
				if (NwccLintIndex.find(r) != NwccLintIndex.end()) continue;
				size_t k;
				int seen = 0;
				for (k = 0; k < j; k++) if (NwccLintRules[i].refs[k] == r) seen = 1;
				if (!seen)
					NwccLintWarn(NwccLintRules[i].line, 1, "rule '" + NwccLintRules[i].name + "' references undefined rule or C helper '" + r + "'");
			}
		}
	}

	for (i = 0; i < NwccLintWarnings.size(); i++) {
		if (NwccLintWarnings[i].check_only && !NwccCheckOnly) continue;
		fprintf(stderr, "%s:%d: warning: %s\n", NwccInputFileName, NwccLintWarnings[i].line, NwccLintWarnings[i].msg.c_str());
	}
	return err;
}

static void NwccActionPutChar(int c) {
	static const char* mk = "NWCC_NO_ACTION_COMMIT";
	static int mi = 0;
	if (c == (unsigned char)mk[mi]) {
		mi++;
		if (mk[mi] == '\0') { NwccNoActionCommit = 1; mi = 0; }
	} else if (c == (unsigned char)mk[0]) {
		mi = 1;
	} else {
		mi = 0;
	}
	if (!NwccSkipAction) PutChar(c);
}

static void NwccEmitCString(FILE* fp, const char* s)
{
	const unsigned char* p = (const unsigned char*)s;
	fputc('"', fp);
	while (p && *p) {
		unsigned char ch = *p++;
		if (ch == '\\' || ch == '"') {
			fputc('\\', fp);
			fputc(ch, fp);
		} else if (ch == '\n') {
			fputs("\\n", fp);
		} else if (ch == '\r') {
			fputs("\\r", fp);
		} else if (ch == '\t') {
			fputs("\\t", fp);
		} else if (ch < 0x20 || ch == 0x7f) {
			fprintf(fp, "\\%03o", ch);
		} else {
			fputc(ch, fp);
		}
	}
	fputc('"', fp);
}

static void NwccEmitMissing(FILE* fp, const char* token, int quoted)
{
	char buf[TOKEN_LEN + 64];
	if (quoted)
		snprintf(buf, sizeof(buf), "\"%s\" is missing ", token ? token : "");
	else
		snprintf(buf, sizeof(buf), "%s is missing ", token ? token : "");
	NwccEmitCString(fp, buf);
}

static void NwccReadRuleType(void)
{
	int c;
	std::string ty;

	for (;;) {
		c = fgetc(RdFp);
		if (c == EOF) {
			ErrorStop("end of file in rule type ");
		}
		if (c == '=') {
			ungetc(c, RdFp);
			break;
		}
		if (c == ';') {
			ErrorStop("';' in rule type (expected '=') ");
		}
		ty.push_back((char)c);
	}
	{
		size_t b = ty.find_first_not_of(" \t\r\n");
		size_t e = ty.find_last_not_of(" \t\r\n");
		if (b == std::string::npos) {
			ErrorStop("rule type is missing ");
		}
		NwccPendingRuleType = ty.substr(b, e - b + 1);
	}
}

static void NwccReadAction(void)
{
	int c, n;
	int state = 0;
	int quote = 0;
	int esc = 0;

	for (;;) {
		c = fgetc(RdFp);
		if (c == EOF) {
			ErrorStop("end of file while looking for \">/\"");
		}
		if (state == 0) {
			if (c == '/') {
				n = fgetc(RdFp);
				if (n == '>') {
					return;
				}
				if (n == '/') {
					NwccActionPutChar(c);
					NwccActionPutChar(n);
					state = 1;
					continue;
				}
				if (n == '*') {
					NwccActionPutChar(c);
					NwccActionPutChar(n);
					state = 2;
					continue;
				}
				NwccActionPutChar(c);
				if (n != EOF) {
					ungetc(n, RdFp);
				}
				continue;
			}
			if (c == '\"' || c == '\'') {
				NwccActionPutChar(c);
				state = 3;
				quote = c;
				esc = 0;
				continue;
			}
			NwccActionPutChar(c);
		} else if (state == 1) {
			NwccActionPutChar(c);
			if (c == '\n') {
				state = 0;
			}
		} else if (state == 2) {
			NwccActionPutChar(c);
			if (c == '*') {
				n = fgetc(RdFp);
				if (n == EOF) {
					ErrorStop("end of file while looking for \">/\"");
				}
				if (n == '/') {
					NwccActionPutChar(n);
					state = 0;
				} else {
					ungetc(n, RdFp);
				}
			}
		} else {
			NwccActionPutChar(c);
			if (esc) {
				esc = 0;
			} else if (c == '\\') {
				esc = 1;
			} else if (c == quote) {
				state = 0;
			}
		}
	}
}


static void NwccReadBraceExpr(void)
{
	int c, n;
	int depth = 1;
	int state = 0;
	int quote = 0;
	int esc = 0;

	for (;;) {
		c = fgetc(RdFp);
		if (c == EOF) {
			ErrorStop("end of file while looking for \"}\"");
		}
		if (state == 0) {
			if (c == '{') {
				depth++;
				PutChar(c);
				continue;
			}
			if (c == '}') {
				depth--;
				if (depth == 0) {
					return;
				}
				PutChar(c);
				continue;
			}
			if (c == '/') {
				n = fgetc(RdFp);
				if (n == '/') {
					PutChar(c); PutChar(n);
					state = 1;
					continue;
				}
				if (n == '*') {
					PutChar(c); PutChar(n);
					state = 2;
					continue;
				}
				PutChar(c);
				if (n != EOF) ungetc(n, RdFp);
				continue;
			}
			if (c == '"' || c == '\'') {
				PutChar(c);
				state = 3;
				quote = c;
				esc = 0;
				continue;
			}
			PutChar(c);
		} else if (state == 1) {
			PutChar(c);
			if (c == '\n') state = 0;
		} else if (state == 2) {
			PutChar(c);
			if (c == '*') {
				n = fgetc(RdFp);
				if (n == EOF) {
					ErrorStop("end of file while looking for \"}\"");
				}
				if (n == '/') {
					PutChar(n);
					state = 0;
				} else {
					ungetc(n, RdFp);
				}
			}
		} else {
			PutChar(c);
			if (esc) {
				esc = 0;
			} else if (c == '\\') {
				esc = 1;
			} else if (c == quote) {
				state = 0;
			}
		}
	}
}

static int NwccRuleCount = 0;
static std::string NwccDirNameOf(const std::string& path)
{
	size_t slash = path.find_last_of("/\\");
	if (slash == std::string::npos) return std::string();
	return path.substr(0, slash + 1);
}

static void NwccExpandIncludes(std::string& out, const std::string& curPath, const std::string& text, int depth)
{
	size_t pos = 0;

	if (depth > 16) ErrorStop("include nesting too deep ");
	while (pos < text.size()) {
		size_t nl = text.find('\n', pos);
		std::string line = (nl == std::string::npos) ? text.substr(pos) : text.substr(pos, nl - pos);
		bool hasNL = (nl != std::string::npos);
		size_t b = line.find_first_not_of(" \t\r");
		std::string trimmed = (b == std::string::npos) ? std::string() : line.substr(b);
		while (!trimmed.empty() && trimmed[trimmed.size() - 1] == '\r')
			trimmed.erase(trimmed.size() - 1);
		bool handled = false;
		if (trimmed.compare(0, 7, "Include") == 0 &&
		    (trimmed.size() == 7 || trimmed[7] == ' ' || trimmed[7] == '\t' || trimmed[7] == '"')) {
			size_t q1 = trimmed.find('"');
			if (q1 != std::string::npos) {
				size_t q2 = trimmed.find('"', q1 + 1);
				if (q2 != std::string::npos) {
					std::string rest = trimmed.substr(q2 + 1);
					size_t rb = rest.find_first_not_of(" \t");
					if (rb != std::string::npos && rest[rb] == ';' &&
					    rest.find_first_not_of(" \t", rb + 1) == std::string::npos) {
						std::string inc = trimmed.substr(q1 + 1, q2 - q1 - 1);
						std::string full = (!inc.empty() && inc[0] == '/') ? inc : (NwccDirNameOf(curPath) + inc);
						std::ifstream in(full.c_str(), std::ios::binary);
						if (!in) ErrorStop("cannot open include file: %s", full.c_str());
						std::string content((std::istreambuf_iterator<char>(in)),
						                    std::istreambuf_iterator<char>());
						NwccExpandIncludes(out, full, content, depth + 1);
						handled = true;
					}
				}
			}
		}
		if (!handled) {
			out += line;
			if (hasNL) out += '\n';
		}
		if (nl == std::string::npos) break;
		pos = nl + 1;
	}
}

static void NwccPreprocessIncludes(void)
{
	int c;
	std::string raw, out;
	FILE* tmp;

	if (RdFp == NULL) return;
	if (fseek(RdFp, 0, SEEK_SET) != 0) return;
	while ((c = fgetc(RdFp)) != EOF) raw.push_back((char)c);
	NwccExpandIncludes(out, std::string(NwccInputFileName), raw, 0);
	tmp = tmpfile();
	if (tmp == NULL) ErrorStop("cannot create temporary file ");
	if (!out.empty()) fwrite(out.data(), 1, out.size(), tmp);
	rewind(tmp);
	if (RdFp != stdin) fclose(RdFp);
	RdFp = tmp;
	NwccSourceSwapped();
}

static int NwccScaffoldWrite(const char* path, const char* fmt, ...)
{
	FILE* fp = fopen(path, "wb");
	va_list ap;

	if (fp == NULL) {
		fprintf(stderr, "cannot write %s\n", path);
		return 1;
	}
	va_start(ap, fmt);
	vfprintf(fp, fmt, ap);
	va_end(ap);
	fclose(fp);
	return 0;
}

static int NwccFmtReadFile(const char* path, std::string& out)
{
	std::ifstream in(path, std::ios::binary);
	if (!in) {
		fprintf(stderr, "cannot open %s\n", path);
		return 1;
	}
	out.assign((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
	return 0;
}

struct NwccFmtEdit { size_t start; size_t end; std::string repl; };

static size_t NwccFmtVisualWidth(const std::string& s, size_t from, size_t to)
{
	size_t w = 0, i;
	for (i = from; i < to; i++) {
		if (s[i] == '\t') w += 8 - (w % 8);
		else w++;
	}
	return w;
}

static void NwccFmtAlign(const std::string& src, size_t col, std::string& out)
{
	std::vector<NwccFmtEdit> edits;
	size_t n = src.size(), i = 0, line_start = 0;

	while (i < n) {
		char c = src[i];
		if (c == '\n') { line_start = i + 1; i++; continue; }
		if (c == '/' && i + 1 < n && src[i + 1] == '/') {
			i += 2;
			while (i < n && src[i] != '\n') i++;
			continue;
		}
		if (c == '/' && i + 1 < n && src[i + 1] == '*') {
			i += 2;
			while (i + 1 < n && !(src[i] == '*' && src[i + 1] == '/')) {
				if (src[i] == '\n') line_start = i + 1;
				i++;
			}
			if (i + 1 < n) i += 2;
			continue;
		}
		if (c == '"' || c == '\'') {
			char q = c;
			i++;
			while (i < n && src[i] != q && src[i] != '\n') i++;
			if (i < n && src[i] == q) i++;
			continue;
		}
		if (c == '<' && i + 1 < n && src[i + 1] == '/') {
			size_t a_start = i;
			size_t j = i + 2;
			int state = 0;
			char quote = 0;
			int esc = 0;
			while (j < n) {
				char d = src[j];
				if (state == 0) {
					if (d == '/' && j + 1 < n && src[j + 1] == '>') { j++; break; }
					if (d == '/' && j + 1 < n && src[j + 1] == '/') { state = 1; j += 2; continue; }
					if (d == '/' && j + 1 < n && src[j + 1] == '*') { state = 2; j += 2; continue; }
					if (d == '"' || d == '\'') { state = 3; quote = d; esc = 0; j++; continue; }
					j++;
				} else if (state == 1) {
					if (d == '\n') state = 0;
					j++;
				} else if (state == 2) {
					if (d == '*' && j + 1 < n && src[j + 1] == '/') { state = 0; j += 2; }
					else j++;
				} else {
					if (esc) esc = 0;
					else if (d == '\\') esc = 1;
					else if (d == quote) state = 0;
					j++;
				}
			}
			size_t a_end = j;
			size_t nl = src.find('\n', a_start);
			int multiline = (nl != std::string::npos && nl < a_end);
			if (!multiline && a_start > line_start) {
				size_t p = a_start;
				while (p > line_start && (src[p - 1] == ' ' || src[p - 1] == '\t')) p--;
				if (p > line_start) {
					size_t target = col > 0 ? col - 1 : 0;
					size_t w = NwccFmtVisualWidth(src, line_start, p);
					if (w < target) {
						std::string pad;
						while (w < target) {
							size_t next = w + (8 - (w % 8));
							if (next <= target) { pad += '\t'; w = next; }
							else { pad += ' '; w++; }
						}
						NwccFmtEdit e;
						e.start = p; e.end = a_start; e.repl = pad;
						edits.push_back(e);
					}
				}
			}
			i = (a_end < n) ? a_end + 1 : n;
			{
				size_t k;
				for (k = a_start; k < i && k < n; k++)
					if (src[k] == '\n') line_start = k + 1;
			}
			continue;
		}
		i++;
	}

	out.clear();
	{
		size_t cur = 0;
		for (size_t k = 0; k < edits.size(); k++) {
			if (edits[k].start > cur) out.append(src, cur, edits[k].start - cur);
			out += edits[k].repl;
			cur = edits[k].end;
		}
		if (cur < n) out.append(src, cur, n - cur);
	}
}

static int NwccFmtCommand(int argc, char** argv)
{
	const char* path = NULL;
	int inplace = 0;
	size_t col = 40;
	int i;

	for (i = 2; i < argc; i++) {
		if (strcmp(argv[i], "-i") == 0 || strcmp(argv[i], "--in-place") == 0) {
			inplace = 1;
		} else if (strcmp(argv[i], "--col") == 0) {
			if (i + 1 >= argc) {
				fprintf(stderr, "usage: %s fmt [-i] [--col N] <grammar.n>\n", argv[0]);
				return 1;
			}
			{
				char* colend = NULL;
				long colv;
				errno = 0;
				colv = strtol(argv[++i], &colend, 10);
				if (errno != 0 || colend == argv[i] || *colend != '\0') {
					fprintf(stderr, "bad --col value: %s\n", argv[i]);
					return 1;
				}
				if (colv < 16) colv = 16;
				if (colv > 1000) colv = 1000;
				col = (size_t)colv;
			}
		} else if (argv[i][0] == '-' && argv[i][1] != '\0') {
			fprintf(stderr, "unknown option: %s\n", argv[i]);
			return 1;
		} else if (path == NULL) {
			path = argv[i];
		} else {
			fprintf(stderr, "usage: %s fmt [-i] [--col N] <grammar.n>\n", argv[0]);
			return 1;
		}
	}
	if (path == NULL) {
		fprintf(stderr, "usage: %s fmt [-i] [--col N] <grammar.n>\n", argv[0]);
		return 1;
	}
	{
		std::string src, out;
		if (NwccFmtReadFile(path, src) != 0) return 1;
		NwccFmtAlign(src, col, out);
		if (inplace) {
			std::string tmpl = std::string(path) + ".fmt.XXXXXX";
			std::vector<char> tbuf(tmpl.begin(), tmpl.end());
			int fd;
			FILE* fp;
			struct stat st;
			mode_t mode = 0644;
		
			tbuf.push_back('\0');
			fd = mkstemp(&tbuf[0]);
			if (fd < 0) {
				fprintf(stderr, "cannot create temporary file for %s: %s\n", path, strerror(errno));
				return 1;
			}
			if (stat(path, &st) == 0) mode = st.st_mode & 07777;
			fchmod(fd, mode);
			fp = fdopen(fd, "wb");
			if (fp == NULL) {
				fprintf(stderr, "cannot write %s: %s\n", tbuf.data(), strerror(errno));
				close(fd);
				unlink(&tbuf[0]);
				return 1;
			}
			if (!out.empty() && fwrite(out.data(), 1, out.size(), fp) != out.size()) {
				fprintf(stderr, "cannot write %s: %s\n", tbuf.data(), strerror(errno));
				fclose(fp);
				unlink(&tbuf[0]);
				return 1;
			}
			if (fclose(fp) != 0) {
				fprintf(stderr, "cannot write %s: %s\n", tbuf.data(), strerror(errno));
				unlink(&tbuf[0]);
				return 1;
			}
			if (rename(&tbuf[0], path) != 0) {
				fprintf(stderr, "cannot replace %s: %s\n", path, strerror(errno));
				unlink(&tbuf[0]);
				return 1;
			}
		} else {
			fwrite(out.data(), 1, out.size(), stdout);
		}
	}
	return 0;
}

static FILE* NwccRecoverSavePr = NULL;
static char* NwccRecoverBuf = NULL;
static size_t NwccRecoverBufLen = 0;
static std::vector< std::vector<std::string> > NwccRecoverSyncStack;

static void NwccRecoverStart(void)
{
	std::vector<std::string> v;
	if (NwccRecoverSavePr != NULL)
		ErrorStop("nested RECOVER is not supported ");
	NwccRecoverSyncStack.push_back(v);
	NwccRecoverSavePr = pr;
	NwccRecoverBuf = NULL;
	NwccRecoverBufLen = 0;
	pr = open_memstream(&NwccRecoverBuf, &NwccRecoverBufLen);
	if (pr == NULL) ErrorStop("open_memstream failed ");
}

static void NwccRecoverAddSync(const char* s)
{
	size_t len;

	if (s == NULL) s = "";
	len = strlen(s);
	if (len == 0 || len > 255)
		ErrorStop("RECOVER sync string must be 1..255 bytes ");
	if (!NwccRecoverSyncStack.empty()) {
		if (NwccRecoverSyncStack.back().size() >= 32)
			ErrorStop("too many RECOVER sync strings (max 32) ");
		NwccRecoverSyncStack.back().push_back(s);
	}
}

static void NwccRecoverEnd(void)
{
	FILE* inner = pr;
	std::vector<std::string> syncs;

	fflush(inner);
	fclose(inner);
	pr = NwccRecoverSavePr;
	if (!NwccRecoverSyncStack.empty()) {
		syncs = NwccRecoverSyncStack.back();
		NwccRecoverSyncStack.pop_back();
	}
	fprintf(pr, "{\n");
	if (NwccRecoverBuf != NULL && NwccRecoverBufLen > 0)
		fwrite(NwccRecoverBuf, 1, NwccRecoverBufLen, pr);
	fprintf(pr, "\n}\n");
	fprintf(pr, "if (ErrorFlg) {\nif (Eof() != 0) {\nNwccRecoverReport();\nNwccRecoverSkipTo(");
	for (size_t i = 0; i < syncs.size(); i++) {
		NwccEmitCString(pr, syncs[i].c_str());
		fprintf(pr, ", ");
	}
	fprintf(pr, "(const char*)NULL);\nErrorFlg = 0; MESG = NULL;\n}\n}\n");
	free(NwccRecoverBuf);
	NwccRecoverBuf = NULL;
	NwccRecoverBufLen = 0;
	NwccRecoverSavePr = NULL;
}

static std::string NwccShellQuote(const std::string& s)
{
	std::string out = "'";
	for (size_t i = 0; i < s.size(); i++) {
		if (s[i] == '\'') out += "'\\''";
		else out += s[i];
	}
	out += "'";
	return out;
}

static int NwccTestReadText(const std::string& path, std::string& out)
{
	std::ifstream in(path.c_str(), std::ios::binary);
	if (!in) return 1;
	out.assign((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
	return 0;
}

static std::string NwccTestTrim(const std::string& s)
{
	size_t b = 0, e = s.size();
	while (b < e && (s[b] == ' ' || s[b] == '\t' || s[b] == '\r' || s[b] == '\n')) b++;
	while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t' || s[e - 1] == '\r' || s[e - 1] == '\n')) e--;
	return s.substr(b, e - b);
}

static int NwccTestInputSuffix(const std::string& grammarPath, std::string& suffix, std::string& dir, std::string& base)
{
	std::string text;
	size_t p = 0;

	if (NwccTestReadText(grammarPath, text) != 0) {
		fprintf(stderr, "cannot open %s\n", grammarPath.c_str());
		return 1;
	}
	while (p <= text.size()) {
		size_t nl = text.find('\n', p);
		std::string line = (nl == std::string::npos) ? text.substr(p) : text.substr(p, nl - p);
		size_t b = line.find_first_not_of(" \t\r");
		if (b != std::string::npos && line.compare(b, 6, "Suffix") == 0 &&
		    (line.size() == b + 6 || line[b + 6] == ' ' || line[b + 6] == '\t')) {
			size_t q = b + 6;
			size_t e;
			while (q < line.size() && (line[q] == ' ' || line[q] == '\t')) q++;
			e = q;
			while (e < line.size() && line[e] != ' ' && line[e] != '\t' &&
			       line[e] != ';' && line[e] != ',' && line[e] != '\r') e++;
			if (e > q) suffix = line.substr(q, e - q);
			break;
		}
		if (nl == std::string::npos) break;
		p = nl + 1;
	}
	if (suffix.empty()) {
		fprintf(stderr, "%s: cannot find Suffix declaration\n", grammarPath.c_str());
		return 1;
	}
	{
		size_t slash = grammarPath.find_last_of('/');
		dir = (slash == std::string::npos) ? std::string(".") : grammarPath.substr(0, slash);
		base = (slash == std::string::npos) ? grammarPath : grammarPath.substr(slash + 1);
		{
			size_t dot = base.rfind('.');
			if (dot != std::string::npos) base = base.substr(0, dot);
		}
	}
	return 0;
}

static void NwccTestCleanup(const std::string& d)
{
	if (d.empty()) return;
	unlink((d + "/parser.c").c_str());
	unlink((d + "/parser").c_str());
	unlink((d + "/out.txt").c_str());
	unlink((d + "/err.txt").c_str());
	unlink((d + "/cmd.log").c_str());
	rmdir(d.c_str());
}


static int NwccTestCommand(int argc, char** argv, const char* basedir, const char* selfExe)
{
	const char* grammar = NULL;
	const char* cases = NULL;
	std::vector<std::string> extras;
	std::string suffix, gdir, gbase;
	std::string casesDir;
	std::string tmpDir, genC, bin, outFile, errFile, cmdLog;
	DIR* dp;
	struct dirent* de;
	char* tmp;
	std::vector<char> tmpv;
	std::vector<std::string> names;
	int i, status, pass = 0, fail = 0;
	const char* cxx;

	for (i = 2; i < argc; i++) {
		if (strcmp(argv[i], "--cases") == 0) {
			if (i + 1 >= argc) { fprintf(stderr, "usage: %s test <grammar.n> [cases-dir] [--with file.c]\n", argv[0]); return 1; }
			cases = argv[++i];
		} else if (strcmp(argv[i], "--with") == 0) {
			if (i + 1 >= argc) { fprintf(stderr, "usage: %s test <grammar.n> [cases-dir] [--with file.c]\n", argv[0]); return 1; }
			extras.push_back(argv[++i]);
		} else if (argv[i][0] == '-' && argv[i][1] != '\0') {
			fprintf(stderr, "unknown option: %s\n", argv[i]);
			return 1;
		} else if (grammar == NULL) {
			grammar = argv[i];
		} else if (cases == NULL) {
			cases = argv[i];
		} else {
			fprintf(stderr, "usage: %s test <grammar.n> [cases-dir] [--with file.c]\n", argv[0]);
			return 1;
		}
	}
	if (grammar == NULL) {
		fprintf(stderr, "usage: %s test <grammar.n> [cases-dir] [--with file.c]\n", argv[0]);
		return 1;
	}
	if (NwccTestInputSuffix(grammar, suffix, gdir, gbase) != 0) return 1;
	casesDir = cases ? std::string(cases) : (gdir + "/tests");
	dp = opendir(casesDir.c_str());
	if (dp == NULL) {
		fprintf(stderr, "cannot open cases directory: %s\n", casesDir.c_str());
		return 1;
	}
	{
		const char* tmpbase = getenv("TMPDIR");
		if (tmpbase == NULL || tmpbase[0] == '\0') tmpbase = "/tmp";
		{
			std::string tmpl = std::string(tmpbase) + "/nwcc2test.XXXXXX";
			tmpv.assign(tmpl.begin(), tmpl.end());
			tmpv.push_back('\0');
		}
		tmp = mkdtemp(&tmpv[0]);
		if (tmp == NULL) {
			fprintf(stderr, "cannot create temporary directory\n");
			closedir(dp);
			return 1;
		}
	}
	tmpDir = tmp;
	genC = tmpDir + "/parser.c";
	bin = tmpDir + "/parser";
	outFile = tmpDir + "/out.txt";
	errFile = tmpDir + "/err.txt";
	cmdLog = tmpDir + "/cmd.log";

	{
		std::string autoExtra = gdir + "/" + gbase + "_rt.c";
		struct stat st;
		if (stat(autoExtra.c_str(), &st) == 0 && S_ISREG(st.st_mode)) {
			int have = 0;
			for (size_t k = 0; k < extras.size(); k++) if (extras[k] == autoExtra) have = 1;
			if (!have) extras.push_back(autoExtra);
		}
	}

	{
		std::string self = (selfExe != NULL && selfExe[0] != '\0') ? std::string(selfExe) : (std::string(basedir) + "/nwcc2");
		std::string cmd = NwccShellQuote(self) + " -o " + NwccShellQuote(genC) + " " +
		                  NwccShellQuote(grammar) + " > " + NwccShellQuote(cmdLog) + " 2>&1";
		status = system(cmd.c_str());
		if (!(WIFEXITED(status) && WEXITSTATUS(status) == 0)) {
			std::string log;
			NwccTestReadText(cmdLog, log);
			fprintf(stderr, "generation failed:\n%s\n", log.c_str());
			closedir(dp);
			NwccTestCleanup(tmpDir);
			return 1;
		}
	}
	cxx = getenv("CXX");
	if (cxx == NULL || cxx[0] == '\0') cxx = "g++";
	{
		std::string rtDir(basedir);
		std::string cmd = NwccShellQuote(cxx) + " -O0 -I" + NwccShellQuote(rtDir) +
		                  " -I" + NwccShellQuote(gdir) + " -o " + NwccShellQuote(bin) + " " +
		                  NwccShellQuote(genC) + " " + NwccShellQuote(rtDir + "/nwcclex.c");
		for (size_t k = 0; k < extras.size(); k++) cmd += " " + NwccShellQuote(extras[k]);
		cmd += " > " + NwccShellQuote(cmdLog) + " 2>&1";
		status = system(cmd.c_str());
		if (!(WIFEXITED(status) && WEXITSTATUS(status) == 0)) {
			std::string log;
			NwccTestReadText(cmdLog, log);
			fprintf(stderr, "compile failed:\n%s\n", log.c_str());
			closedir(dp);
			NwccTestCleanup(tmpDir);
			return 1;
		}
	}

	while ((de = readdir(dp)) != NULL) {
		std::string n(de->d_name);
		std::string dotSuffix = "." + suffix;
		if (n == "." || n == "..") continue;
		if (n.size() <= dotSuffix.size()) continue;
		if (n.compare(n.size() - dotSuffix.size(), dotSuffix.size(), dotSuffix) != 0) continue;
		names.push_back(n);
	}
	closedir(dp);
	std::sort(names.begin(), names.end());

	for (size_t k = 0; k < names.size(); k++) {
		std::string inPath = casesDir + "/" + names[k];
		std::string baseName = names[k].substr(0, names[k].size() - suffix.size() - 1);
		std::string expPath = casesDir + "/" + baseName + ".expected";
		std::string errPath = casesDir + "/" + baseName + ".err";
		std::string runCmd = NwccShellQuote(bin) + " - < " + NwccShellQuote(inPath) +
		                     " > " + NwccShellQuote(outFile) + " 2> " + NwccShellQuote(errFile);
		std::string outText, errText, expErr, reason;
		struct stat st;
		int rc, ok = 0;

		status = system(runCmd.c_str());
		rc = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
		NwccTestReadText(outFile, outText);
		NwccTestReadText(errFile, errText);
		if (stat(errPath.c_str(), &st) == 0) {
			NwccTestReadText(errPath, expErr);
			expErr = NwccTestTrim(expErr);
			if (expErr.empty() || errText.find(expErr) != std::string::npos) ok = 1;
			else reason = "stderr did not contain .err text";
		} else if (stat(expPath.c_str(), &st) == 0) {
			std::string expText;
			NwccTestReadText(expPath, expText);
			if (rc != 0) reason = "nonzero exit";
			else if (outText == expText) ok = 1;
			else reason = "stdout differs from .expected";
		} else {
			if (rc == 0) ok = 1;
			else reason = "nonzero exit";
		}
		if (ok) {
			pass++;
			printf("ok   %s\n", names[k].c_str());
		} else {
			fail++;
			printf("FAIL %s%s%s\n", names[k].c_str(), reason.empty() ? "" : " : ", reason.c_str());
		}
	}
	printf("-----\n%d passed, %d failed\n", pass, fail);
	NwccTestCleanup(tmpDir);
	return fail == 0 ? 0 : 1;
}

static int NwccScaffoldWriteText(const char* path, const std::string& text)
{
	FILE* fp = fopen(path, "wb");
	if (fp == NULL) {
		fprintf(stderr, "cannot write %s\n", path);
		return 1;
	}
	if (!text.empty()) fwrite(text.data(), 1, text.size(), fp);
	fclose(fp);
	return 0;
}

static std::string NwccScaffoldExpand(const std::string& text, const std::string& name, const std::string& root)
{
	std::string out = text;
	size_t pos = 0;

	while ((pos = out.find("@NAME@", pos)) != std::string::npos) {
		out.replace(pos, 6, name);
		pos += name.size();
	}
	pos = 0;
	while ((pos = out.find("@ROOT@", pos)) != std::string::npos) {
		out.replace(pos, 6, root);
		pos += root.size();
	}
	return out;
}

static int NwccScaffoldBasic(const char* name, const char* basedir)
{
	std::string nm(name), root(basedir);
	char path[8192];
	std::string g =
	"/* @NAME@: generated by nwcc2 new */\n"
	"Comment \"#\";\n"
	"Target C;\n"
	"Suffix @NAME@;\n"
	"Syntax Main;\n"
	"Main = { stmt } Eof ;\n"
	"stmt = \"print\" CSTRINGS \";\" </ fprintf(pr, \"%s\\n\", TOKEN); /> ;\n"
;
	std::string mk =
	"NWCC ?= @ROOT@/nwcc2\n"
	"NWCC_ROOT ?= $(shell $(NWCC) --runtime-dir)\n"
	"RUNTIME ?= $(NWCC_ROOT)/nwcclex.c\n"
	"INCLUDES = -I$(NWCC_ROOT)\n"
	"CC ?= cc\n"
	"all: @NAME@\n"
	"@NAME@: @NAME@.c nwcclex.o\n"
	"	$(CC) $(INCLUDES) -o $@ @NAME@.c nwcclex.o\n"
	"@NAME@.c: @NAME@.n\n"
	"	$(NWCC) @NAME@.n\n"
	"nwcclex.o: $(RUNTIME)\n"
	"	$(CC) $(INCLUDES) -c $(RUNTIME) -o nwcclex.o\n"
	"test: @NAME@\n"
	"	printf 'print \"hello\";\\n' > hello.@NAME@\n"
	"	./@NAME@ hello.@NAME@ | grep -q hello\n"
	"clean:\n"
	"	rm -f @NAME@ @NAME@.c nwcclex.o hello.@NAME@\n"
;
	std::string rd =
	"# @NAME@\n"
	"\n"
	"Generated by `nwcc2 new @NAME@`.\n"
	"\n"
	"Build and run:\n"
	"\n"
	"    make\n"
	"    make test\n"
	"\n"
	"Edit `@NAME@.n` and add rules/actions.  `print \"text\";` is the starter statement.\n"
;

	snprintf(path, sizeof(path), "%s/%s.n", name, name);
	if (NwccScaffoldWriteText(path, NwccScaffoldExpand(g, nm, root)) != 0) return 1;
	snprintf(path, sizeof(path), "%s/Makefile", name);
	if (NwccScaffoldWriteText(path, NwccScaffoldExpand(mk, nm, root)) != 0) return 1;
	snprintf(path, sizeof(path), "%s/README.md", name);
	if (NwccScaffoldWriteText(path, NwccScaffoldExpand(rd, nm, root)) != 0) return 1;
	fprintf(stderr, "created %s/ (%s.n, Makefile, README.md)\n", name, name);
	return 0;
}

static int NwccScaffoldCalc(const char* name, const char* basedir)
{
	std::string nm(name), root(basedir);
	char path[8192];
	std::string g =
	"/* @NAME@: generated by nwcc2 new --template calc */\n"
	"</\n"
	"#include \"@NAME@_rt.h\"\n"
	"/>\n"
	"Target C;\n"
	"Comment \"#\";\n"
	"Keywords \"let\", \"print\";\n"
	"Suffix @NAME@;\n"
	"Syntax Run;\n"
	"\n"
	"Run = </ @NAME@_RunSource(); /> ;\n"
	"Program = { stmt } Eof ;\n"
	"\n"
	"stmt = \"let\" ID </ @NAME@_LetName(); /> \"=\" expr \";\" </ @NAME@_LetStore(); />\n"
	"     | \"print\" expr \";\" </ @NAME@_PrintValue(); />\n"
	"     ;\n"
	"\n"
	"expr = </ NwccExprReset(); /> NwccExpr ;\n"
;
	std::string rth =
	"#ifndef @NAME@_RT_H\n"
	"#define @NAME@_RT_H\n"
	"\n"
	"#include <stddef.h>\n"
	"#include \"nwcc.h\"\n"
	"#include \"nwcclex.h\"\n"
	"\n"
	"int Program(void);\n"
	"void @NAME@_RunSource(void);\n"
	"void @NAME@_LetName(void);\n"
	"void @NAME@_LetStore(void);\n"
	"void @NAME@_PrintValue(void);\n"
	"\n"
	"#endif\n"
;
	std::string rtc =
	"#ifndef _GNU_SOURCE\n"
	"#define _GNU_SOURCE\n"
	"#endif\n"
	"#include \"@NAME@_rt.h\"\n"
	"\n"
	"#include <stdio.h>\n"
	"#include <stdlib.h>\n"
	"#include <string.h>\n"
	"\n"
	"static NwccSlice sc_name;\n"
	"static int sc_have_name = 0;\n"
	"\n"
	"static void sc_init(void* ud)\n"
	"{\n"
	"    (void)ud;\n"
	"    NwccExprVarsClear();\n"
	"    NwccExprReset();\n"
	"}\n"
	"\n"
	"static void sc_run(char* buf, size_t len, void* ud)\n"
	"{\n"
	"    FILE* f;\n"
	"    FILE* save;\n"
	"    (void)ud;\n"
	"\n"
	"    f = fmemopen(buf, len, \"r\");\n"
	"    if (f == NULL) {\n"
	"        fprintf(stderr, \"@NAME@: cannot open input buffer\\n\");\n"
	"        return;\n"
	"    }\n"
	"    save = RdFp;\n"
	"    RdFp = f;\n"
	"    ErrorFlg = 0;\n"
	"    MESG = NULL;\n"
	"    NwccResetErrors();\n"
	"    Program();\n"
	"    NwccExprReset();\n"
	"    if (ErrorFlg)\n"
	"        fprintf(stderr, \"@NAME@: syntax error: %s\\n\",\n"
	"                NwccGetErrorMsg() ? NwccGetErrorMsg() : \"parse error\");\n"
	"    RdFp = save;\n"
	"    fclose(f);\n"
	"}\n"
	"\n"
	"static int sc_more(const char* buf, size_t len, void* ud)\n"
	"{\n"
	"    size_t i = len, j = 0;\n"
	"    (void)ud;\n"
	"\n"
	"    while (i > 0 && (buf[i - 1] == ' ' || buf[i - 1] == '\\t' ||\n"
	"                     buf[i - 1] == '\\r' || buf[i - 1] == '\\n'))\n"
	"        i--;\n"
	"    if (i == 0) return 0;\n"
	"    while (j < len && (buf[j] == ' ' || buf[j] == '\\t')) j++;\n"
	"    if (j < len && buf[j] == '#') return 0;\n"
	"    return buf[i - 1] != ';';\n"
	"}\n"
	"\n"
	"void @NAME@_RunSource(void)\n"
	"{\n"
	"    NwccSourceHooks h;\n"
	"    memset(&h, 0, sizeof(h));\n"
	"    h.init = sc_init;\n"
	"    h.need_more = sc_more;\n"
	"    h.run = sc_run;\n"
	"    h.banner = \"@NAME@  (Ctrl-D to exit)\\n\";\n"
	"    h.prompt = \"@NAME@> \";\n"
	"    NwccRunSource(&h);\n"
	"}\n"
	"\n"
	"void @NAME@_LetName(void)\n"
	"{\n"
	"    if (sc_have_name) NwccSliceFree(&sc_name);\n"
	"    sc_name = NwccSliceFromToken();\n"
	"    sc_have_name = 1;\n"
	"}\n"
	"\n"
	"void @NAME@_LetStore(void)\n"
	"{\n"
	"    int err = 0;\n"
	"    double v = NwccExprEvalRoot(&err);\n"
	"\n"
	"    if (err) {\n"
	"        fprintf(stderr, \"@NAME@: cannot evaluate expression\\n\");\n"
	"    } else if (sc_have_name) {\n"
	"        NwccExprVarSet(sc_name.ptr ? sc_name.ptr : \"\", v);\n"
	"    }\n"
	"    if (sc_have_name) {\n"
	"        NwccSliceFree(&sc_name);\n"
	"        sc_have_name = 0;\n"
	"    }\n"
	"}\n"
	"\n"
	"void @NAME@_PrintValue(void)\n"
	"{\n"
	"    int err = 0;\n"
	"    double v = NwccExprEvalRoot(&err);\n"
	"\n"
	"    if (err) {\n"
	"        fprintf(stderr, \"@NAME@: cannot evaluate expression\\n\");\n"
	"        return;\n"
	"    }\n"
	"    printf(\"%g\\n\", v);\n"
	"}\n"
;
	std::string mk =
	"NWCC ?= @ROOT@/nwcc2\n"
	"NWCC_ROOT ?= $(shell $(NWCC) --runtime-dir)\n"
	"RUNTIME ?= $(NWCC_ROOT)/nwcclex.c\n"
	"INCLUDES = -I$(NWCC_ROOT)\n"
	"CC ?= cc\n"
	"\n"
	"@NAME@: @NAME@.o nwcclex.o @NAME@_rt.o\n"
	"	$(CC) -o $@ @NAME@.o nwcclex.o @NAME@_rt.o\n"
	"\n"
	"@NAME@.c: @NAME@.n\n"
	"	$(NWCC) @NAME@.n\n"
	"\n"
	"@NAME@.o: @NAME@.c @NAME@_rt.h\n"
	"	$(CC) $(INCLUDES) -std=c99 -c @NAME@.c -o @NAME@.o\n"
	"\n"
	"@NAME@_rt.o: @NAME@_rt.c @NAME@_rt.h\n"
	"	$(CC) $(INCLUDES) -std=c99 -c @NAME@_rt.c -o @NAME@_rt.o\n"
	"\n"
	"nwcclex.o: $(RUNTIME)\n"
	"	$(CC) $(INCLUDES) -std=c99 -c $(RUNTIME) -o nwcclex.o\n"
	"\n"
	"test: @NAME@\n"
	"	printf 'let x = 2 + 3 * 4;\\nprint x;\\n' > t.@NAME@\n"
	"	./@NAME@ t.@NAME@ | grep -q '^14$$'\n"
	"\n"
	"clean:\n"
	"	rm -f @NAME@ @NAME@.c @NAME@.o @NAME@_rt.o nwcclex.o t.@NAME@\n"
;
	std::string rd =
	"# @NAME@\n"
	"\n"
	"Generated by `nwcc2 new @NAME@ --template calc`.\n"
	"\n"
	"A tiny interpreter with `let` / `print` statements, arithmetic expressions\n"
	"(NwccExpr, nwcclex.n) and a REPL.\n"
	"\n"
	"Build and run:\n"
	"\n"
	"    make\n"
	"    make test\n"
	"    ./@NAME@              # REPL\n"
	"    ./@NAME@ t.@NAME@      # file mode\n"
	"\n"
	"Files: `@NAME@.n` (grammar), `@NAME@_rt.h` / `@NAME@_rt.c` (driver and\n"
	"helpers), `Makefile`.\n"
;

	snprintf(path, sizeof(path), "%s/%s.n", name, name);
	if (NwccScaffoldWriteText(path, NwccScaffoldExpand(g, nm, root)) != 0) return 1;
	snprintf(path, sizeof(path), "%s/%s_rt.h", name, name);
	if (NwccScaffoldWriteText(path, NwccScaffoldExpand(rth, nm, root)) != 0) return 1;
	snprintf(path, sizeof(path), "%s/%s_rt.c", name, name);
	if (NwccScaffoldWriteText(path, NwccScaffoldExpand(rtc, nm, root)) != 0) return 1;
	snprintf(path, sizeof(path), "%s/Makefile", name);
	if (NwccScaffoldWriteText(path, NwccScaffoldExpand(mk, nm, root)) != 0) return 1;
	snprintf(path, sizeof(path), "%s/README.md", name);
	if (NwccScaffoldWriteText(path, NwccScaffoldExpand(rd, nm, root)) != 0) return 1;
	fprintf(stderr, "created %s/ (%s.n, %s_rt.h, %s_rt.c, Makefile, README.md)\n", name, name, name, name);
	return 0;
}

int NwccScaffoldCommand(int argc, char** argv)
{
	const char* name;
	const char* tmpl = "basic";
	char exe[4096];
	char basedir[4096];
	char* rp;
	size_t i;
	struct stat st;

	rp = realpath(argv[0], exe);
	if (rp == NULL && argv[0] != NULL && strchr(argv[0], '/') == NULL) {
		const char* pth = getenv("PATH");
		const char* p = pth;
		while (p != NULL && *p != '\0') {
			const char* e = strchr(p, ':');
			size_t dl = e != NULL ? (size_t)(e - p) : strlen(p);
			char cb[8192];
			if (dl > 4000) dl = 4000;
			if (dl == 0)
				snprintf(cb, sizeof(cb), "%s", argv[0]);
			else
				snprintf(cb, sizeof(cb), "%.*s/%s", (int)dl, p, argv[0]);
			if (access(cb, X_OK) == 0) {
				rp = realpath(cb, exe);
				if (rp != NULL) break;
			}
			if (e == NULL) break;
			p = e + 1;
		}
	}
	strncpy(basedir, rp ? exe : ".", sizeof(basedir) - 1);
	basedir[sizeof(basedir) - 1] = '\0';
	{
		char* sl = strrchr(basedir, '/');
		if (sl != NULL) *sl = '\0';
		else strcpy(basedir, ".");
	}
	{
		char cand[8192];
		struct stat rst;
		snprintf(cand, sizeof(cand), "%s/nwcclex.c", basedir);
		if (stat(cand, &rst) != 0) {
			char up[8192], rp2[8192];
			snprintf(cand, sizeof(cand), "%s/../nwcclex.c", basedir);
			if (stat(cand, &rst) == 0) {
				snprintf(up, sizeof(up), "%s/..", basedir);
				if (realpath(up, rp2) != NULL)
					snprintf(basedir, sizeof(basedir), "%.4095s", rp2);
				else
					snprintf(basedir, sizeof(basedir), "%.4095s", up);
			}
		}
	}
	if (argc >= 2 && strcmp(argv[1], "--runtime-dir") == 0) {
		printf("%s\n", basedir);
		return 0;
	}
	if (argc >= 2 && strcmp(argv[1], "--cflags") == 0) {
		printf("-I%s\n", basedir);
		return 0;
	}
	if (argc >= 2 && strcmp(argv[1], "fmt") == 0)
		return NwccFmtCommand(argc, argv);
	if (argc >= 2 && strcmp(argv[1], "test") == 0)
		return NwccTestCommand(argc, argv, basedir, rp ? exe : argv[0]);
	if (argc < 3) {
		fprintf(stderr, "usage: %s new <name> [--template basic|calc]\n", argv[0]);
		return 1;
	}
	name = argv[2];
	if (name[0] == '\0' || !(isalpha((unsigned char)name[0]) || name[0] == '_')) {
		fprintf(stderr, "bad language name: %s\n", name);
		return 1;
	}
	for (i = 1; name[i] != '\0'; i++) {
		if (!(isalnum((unsigned char)name[i]) || name[i] == '_')) {
			fprintf(stderr, "bad language name: %s\n", name);
			return 1;
		}
	}
	for (i = 3; i < (size_t)argc; i++) {
		if (strcmp(argv[i], "--template") == 0 || strcmp(argv[i], "-t") == 0) {
			if (i + 1 >= (size_t)argc) {
				fprintf(stderr, "usage: %s new <name> [--template basic|calc]\n", argv[0]);
				return 1;
			}
			tmpl = argv[++i];
		} else {
			fprintf(stderr, "unknown argument: %s\n", argv[i]);
			return 1;
		}
	}
	if (strcmp(tmpl, "interpreter") == 0) tmpl = "calc";
	if (strcmp(tmpl, "basic") != 0 && strcmp(tmpl, "calc") != 0) {
		fprintf(stderr, "unknown template: %s (available: basic, calc)\n", tmpl);
		return 1;
	}
	if (mkdir(name, 0755) != 0 && errno != EEXIST) {
		fprintf(stderr, "cannot create directory %s\n", name);
		return 1;
	}
	if (lstat(name, &st) != 0 || !S_ISDIR(st.st_mode)) {
		fprintf(stderr, "not a directory: %s\n", name);
		return 1;
	}
	if (strcmp(tmpl, "calc") == 0)
		return NwccScaffoldCalc(name, basedir);
	return NwccScaffoldBasic(name, basedir);
}

static const char* NwccDriverSource =
	"#if defined(__GNUC__)\n"
	"extern int NwccScaffoldCommand(int argc, char** argv) __attribute__((weak));\n"
	"#endif\n"
	"static void NwccUsage(const char* argv0)\n"
	"{\n"
	"    fprintf(stderr, \" %s <source> [-o <output>] [--trace] [--trace-tokens] [--trace-backtrack] [--coverage] [--check] \\n\", argv0);\n"
	"}\n"
	"\n"
	"int main(int argc, char** argv)\n"
	"{\n"
	"    const char* inpath = NULL;\n"
	"    const char* outpath = NULL;\n"
	"    const char* base;\n"
	"    const char* dot;\n"
	"    size_t base_len, out_len;\n"
	"    int first;\n"
	"    int i;\n"
	"    int rc;\n"
	"\n"
	"    NwccArgc = argc;\n"
	"    NwccArgv = argv;\n"
	"\n"
	"    if (argc >= 2 && (strcmp(argv[1], \"new\") == 0 || strcmp(argv[1], \"--runtime-dir\") == 0 || strcmp(argv[1], \"--cflags\") == 0 || strcmp(argv[1], \"fmt\") == 0 || strcmp(argv[1], \"test\") == 0)) {\n"
	"#if defined(__GNUC__)\n"
	"        if (NwccScaffoldCommand != NULL) return NwccScaffoldCommand(argc, argv);\n"
	"#endif\n"
	"        fprintf(stderr, \"%s is not supported by this parser \\n\", argv[1]);\n"
	"        return 1;\n"
	"    }\n"
	"\n"
	"    if (strcmp(InputSuffix, OutputSuffix) == 0) {\n"
	"        fprintf(stderr, \"input/output suffix error %s == %s \\n\", InputSuffix, OutputSuffix);\n"
	"        exit(1);\n"
	"    }\n"
	"\n"
	"    for (i = 1; i < argc; i++) {\n"
	"        if (strcmp(argv[i], \"-o\") == 0) {\n"
	"            if (i + 1 >= argc) { NwccUsage(argv[0]); exit(1); }\n"
	"            outpath = argv[++i];\n"
	"        } else if (strcmp(argv[i], \"--trace\") == 0) {\n"
	"            NwccTrace = 1;\n"
	"        } else if (strcmp(argv[i], \"--trace-tokens\") == 0) {\n"
	"            NwccTraceTokens = 1;\n"
	"        } else if (strcmp(argv[i], \"--trace-backtrack\") == 0) {\n"
	"            NwccTraceBacktrack = 1;\n"
	"        } else if (strcmp(argv[i], \"--coverage\") == 0) {\n"
	"            NwccCoverage = 1;\n"
	"        } else if (strcmp(argv[i], \"--check\") == 0) {\n"
	"            NwccCheckOnly = 1;\n"
	"        } else if (strcmp(argv[i], \"-\") == 0) {\n"
	"            if (inpath != NULL) { NwccUsage(argv[0]); exit(1); }\n"
	"            inpath = \"-\";\n"
	"        } else if (argv[i][0] == '-' && argv[i][1] != '\\0') {\n"
	"            fprintf(stderr, \"unknown option : %s \\n\", argv[i]);\n"
	"            NwccUsage(argv[0]);\n"
	"            exit(1);\n"
	"        } else {\n"
	"            if (inpath != NULL) { NwccUsage(argv[0]); exit(1); }\n"
	"            inpath = argv[i];\n"
	"        }\n"
	"    }\n"
	"\n"
	"    if (inpath == NULL) {\n"
	"        if (OutputSuffix[0] == '\\0') {\n"
	"            RdFp = stdin;\n"
	"            strncpy(NwccInputFileName, \"<stdin>\", MAXPATHLEN);\n"

	"            pr = stdout;\n"
	"            NwccIsRepl = 1;\n"
	"            NwccMain();\n"
	"            return 0;\n"
	"        }\n"
	"        NwccUsage(argv[0]);\n"
	"        exit(1);\n"
	"    }\n"
	"\n"
	"    if (strcmp(inpath, \"-\") == 0) {\n"
	"        FILE* tmp = tmpfile();\n"
	"        int ch;\n"
	"        if (tmp == NULL) {\n"
	"            fprintf(stderr, \"cannot create temporary file \\n\");\n"
	"            exit(1);\n"
	"        }\n"
	"        while ((ch = fgetc(stdin)) != EOF) fputc(ch, tmp);\n"
	"        rewind(tmp);\n"
	"        RdFp = tmp;\n"
	"    } else {\n"
	"        if (strlen(inpath) > MAXPATHLEN) {\n"
	"            fprintf(stderr, \"input file name too long : %s \\n\", inpath);\n"
	"            exit(1);\n"
	"        }\n"
	"        if ((RdFp = fopen(inpath, \"rb\")) == NULL) {\n"
	"            fprintf(stderr, \"not File : %s \\n\", inpath);\n"
	"            exit(1);\n"
	"        }\n"
	"        first = fgetc(RdFp);\n"
	"        if (first == EOF && ferror(RdFp)) {\n"
	"            fprintf(stderr, \"can't read input File : %s \\n\", inpath);\n"
	"            fclose(RdFp);\n"
	"            exit(1);\n"
	"        }\n"
	"        if (first != EOF) ungetc(first, RdFp);\n"
	"    }\n"
	"\n"
	"    if (strcmp(inpath, \"-\") == 0) {\n"
	"        strncpy(NwccInputFileName, \"<stdin>\", MAXPATHLEN);\n"
	"    } else {\n"
	"        strncpy(NwccInputFileName, inpath, MAXPATHLEN);\n"
	"    }\n"
	"    NwccInputFileName[MAXPATHLEN] = '\\0';\n"
	"    if (NwccCheckOnly) {\n"
	"        OutputFileName[0] = '\\0';\n"
	"        if ((pr = tmpfile()) == NULL) {\n"
	"            fprintf(stderr, \"cannot create temporary file \\n\");\n"
	"            exit(1);\n"
	"        }\n"
	"    } else if (outpath != NULL) {\n"
	"        if (strcmp(outpath, \"-\") == 0) {\n"
	"            pr = stdout;\n"
	"        } else {\n"
	"            if (strlen(outpath) > MAXPATHLEN) {\n"
	"                fprintf(stderr, \"output file name too long : %s \\n\", outpath);\n"
	"                if (RdFp != stdin) fclose(RdFp);\n"
	"                exit(1);\n"
	"            }\n"
	"            strncpy(OutputFileName, outpath, MAXPATHLEN);\n"
	"            OutputFileName[MAXPATHLEN] = '\\0';\n"
	"            if ((pr = fopen(OutputFileName, \"w\")) == NULL) {\n"
	"                fprintf(stderr, \"Can't open output File : %s \\n\", OutputFileName);\n"
	"                if (RdFp != stdin) fclose(RdFp);\n"
	"                exit(1);\n"
	"            }\n"
	"        }\n"
	"    } else if (strcmp(inpath, \"-\") == 0 || OutputSuffix[0] == '\\0') {\n"
	"        pr = stdout;\n"
	"    } else {\n"
	"        base = inpath + strlen(inpath);\n"
	"        while (base > inpath && base[-1] != '/') base--;\n"
	"        dot = strrchr(base, '.');\n"
	"        if (dot == NULL || strcmp(dot + 1, InputSuffix) != 0) {\n"
	"            fprintf(stderr, \"input file must be *.%s : %s \\n\", InputSuffix, inpath);\n"
	"            fclose(RdFp);\n"
	"            exit(1);\n"
	"        }\n"
	"        base_len = (size_t)(dot - inpath) + 1;\n"
	"        out_len = strlen(OutputSuffix);\n"
	"        if (base_len + out_len > MAXPATHLEN) {\n"
	"            fprintf(stderr, \"output file name too long : %s \\n\", inpath);\n"
	"            fclose(RdFp);\n"
	"            exit(1);\n"
	"        }\n"
	"        memcpy(OutputFileName, inpath, base_len);\n"
	"        memcpy(OutputFileName + base_len, OutputSuffix, out_len + 1);\n"
	"        if ((pr = fopen(OutputFileName, \"w\")) == NULL) {\n"
	"            fprintf(stderr, \"Can't open output File : %s \\n\", OutputFileName);\n"
	"            fclose(RdFp);\n"
	"            exit(1);\n"
	"        }\n"
	"    }\n"
	"\n"
	"    NwccCoverRegisterAll();\n"
	"    rc = NwccMain();\n"
	"    if (NwccCoverage) NwccCoverDump();\n"
	"    if (pr != NULL && pr != stdout) fclose(pr);\n"
	"    if (RdFp != NULL && RdFp != stdin) fclose(RdFp);\n"
	"    return rc;\n"
	"}\n";

static void NwccEmitDriver(FILE* fp)
{
	fputs(NwccDriverSource, fp);
}

const char* InputSuffix="n";
const char* OutputSuffix="c";
int NwccMain()
{
extern int Nwcc();
NwccResetLexerConfig();
NwccResetErrors();
ErrorFlg=Nwcc();
if(ErrorFlg) ErrorStopBest(NwccGetErrorMsg());
return NwccErrorCount > 0 ? 1 : 0;
}

int Directive()
{
NwccDepthEnter();
NwccTraceEnter("Directive");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("Comment");
MESG="\"Comment\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
extern int STRINGS();
ErrorFlg = STRINGS();
MESG="STRINGS is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_1; }

	       if (TOKEN[0] == '\0' || strlen(TOKEN) >= 16) ErrorStop("bad comment delimiter ");
	       NwccComments.push_back(TOKEN);
	    
ErrorFlg = COMP(";");
MESG="\";\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_1; }
}
_nwcc_seq_end_1: ;
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("BlockComment");
MESG="\"BlockComment\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
extern int STRINGS();
ErrorFlg = STRINGS();
MESG="STRINGS is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_2; }

	       if (TOKEN[0] == '\0' || strlen(TOKEN) >= 16) ErrorStop("bad block comment delimiter ");
	       NwccPendingBlockStart = TOKEN;
	    
extern int STRINGS();
ErrorFlg = STRINGS();
MESG="STRINGS is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_2; }

	       if (TOKEN[0] == '\0' || strlen(TOKEN) >= 16) ErrorStop("bad block comment delimiter ");
	       NwccBlockStarts.push_back(NwccPendingBlockStart);
	       NwccBlockEnds.push_back(TOKEN);
	    
ErrorFlg = COMP(";");
MESG="\";\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_2; }
}
_nwcc_seq_end_2: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("Keywords");
MESG="\"Keywords\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
extern int STRINGS();
ErrorFlg = STRINGS();
MESG="STRINGS is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_3; }
 NwccKeywords.push_back(TOKEN); 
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
ErrorFlg = COMP(",");
MESG="\",\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
extern int STRINGS();
ErrorFlg = STRINGS();
MESG="STRINGS is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_4; }
 NwccKeywords.push_back(TOKEN); 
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
ErrorFlg = COMP(";");
MESG="\";\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_3; }
}
_nwcc_seq_end_3: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("Operators");
MESG="\"Operators\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
extern int STRINGS();
ErrorFlg = STRINGS();
MESG="STRINGS is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_5; }
 NwccOperators.push_back(TOKEN); 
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
ErrorFlg = COMP(",");
MESG="\",\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
extern int STRINGS();
ErrorFlg = STRINGS();
MESG="STRINGS is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_6; }
 NwccOperators.push_back(TOKEN); 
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
ErrorFlg = COMP(";");
MESG="\";\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_5; }
}
_nwcc_seq_end_5: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("Space");
MESG="\"Space\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
extern int CSTRINGS();
ErrorFlg = CSTRINGS();
MESG="CSTRINGS is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_7; }
 NwccSpaceChars = TOKEN; 
ErrorFlg = COMP(";");
MESG="\";\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_7; }
}
_nwcc_seq_end_7: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("Target");
MESG="\"Target\" is missing ";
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_8; }

	       if (strcmp(TOKEN, "C") == 0) NwccCTarget = 1;
	       else ErrorStop("unknown target: %s", TOKEN);
	    
ErrorFlg = COMP(";");
MESG="\";\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_8; }
}
_nwcc_seq_end_8: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("Static");
MESG="\"Static\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
 NwccStaticFuncs = 1; 
ErrorFlg = COMP(";");
MESG="\";\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_9; }
}
_nwcc_seq_end_9: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("Context");
MESG="\"Context\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
 NwccUseCtx = 1; 
ErrorFlg = COMP(";");
MESG="\";\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_10; }
}
_nwcc_seq_end_10: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("NoActionCommit");
MESG="\"NoActionCommit\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
 NwccNoActionCommit = 1; 
ErrorFlg = COMP(";");
MESG="\";\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_11; }
}
_nwcc_seq_end_11: ;
}
}
NwccDepthLeave();
NwccTraceLeave("Directive");
return ErrorFlg;
}

int Nwcc()
{
NwccDepthEnter();
NwccTraceEnter("Nwcc");

				   NwccPreprocessIncludes();
				   NwccRealPr = pr;
				   NwccBuf = NULL;
				   NwccBufLen = 0;
				   NwccHeaderLen = 0;
				   NwccLeadingLen = 0;
				   NwccEmitCommit = 0;
				   NwccLookaheadDepth = 0;
				   NwccSkipAction = 0;
				   NwccHasSyntax = 0;
				   NwccRuleNames.clear();
				   NwccSeqStack.clear();
				   NwccTermStack.clear();
				   NwccNoActionCommit = 0;
				   NwccComments.clear();
				   NwccOperators.clear();
				   NwccLintReset();
				   NwccBlockStarts.clear();
				   NwccBlockEnds.clear();
				   NwccKeywords.clear();
				   NwccSpaceChars.clear();
				   NwccCTarget = 0;
				   NwccStaticFuncs = 0;
				   NwccUseCtx = 0;
				   NwccRuleTypeMap.clear();
				   NwccCaptureName.clear();
				   NwccCaptureUsed = 0;
				   NwccPendingBlockStart.clear();
				   NwccOptimisticCalls.clear();
				   pr = open_memstream(&NwccBuf, &NwccBufLen);
				   if (pr == NULL) ErrorStop("open_memstream failed ");
				   fprintf(pr,"#include <stdio.h>\n");
				   fprintf(pr,"#include <ctype.h>\n");
				   fprintf(pr,"#include <string.h>\n");
				   fprintf(pr,"#include <stdlib.h>\n");

				   fprintf(pr,"#include <iostream>\n");
				   fprintf(pr,"#include <fstream>\n");
				   fprintf(pr,"#include <string>\n");
				   fprintf(pr,"#include <vector>\n");
				   fprintf(pr,"#include <map>\n");

				   fprintf(pr,"#include \"nwcc.h\"\n");
				   fprintf(pr,"#include \"nwcclex.h\"\n");
				   fflush(pr);
				   NwccHeaderLen = NwccBufLen;
				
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
extern int Directive();
ErrorFlg = Directive();
MESG="Directive is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
}
_nwcc_seq_end_13: ;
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
extern int Action();
ErrorFlg = Action();
MESG="Action is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
}
_nwcc_seq_end_14: ;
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_12; }
 NwccEmitCommit = 1; fflush(pr); NwccLeadingLen = NwccBufLen; 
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
extern int Directive();
ErrorFlg = Directive();
MESG="Directive is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_12; }
{
long _nwcc_opt_pos = FilePointSave();
unsigned long _nwcc_opt_commit = NwccCommitCount;
ErrorFlg = 0; MESG = NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("Suffix");
MESG="\"Suffix\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
extern int WRD();
ErrorFlg = WRD();
MESG="WRD is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_16; }

				   fprintf(pr,"const char* InputSuffix=");
				   NwccEmitCString(pr, TOKEN);
				   fprintf(pr,";\n");
				   
{
long _nwcc_opt_pos = FilePointSave();
unsigned long _nwcc_opt_commit = NwccCommitCount;
ErrorFlg = 0; MESG = NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP(",");
MESG="\",\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
{
 fprintf(pr,"const char* OutputSuffix=\"\";\n"); 
}
}
if(!ErrorFlg){
extern int WRD();
ErrorFlg = WRD();
MESG="WRD is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_17; }

				   fprintf(pr,"const char* OutputSuffix=");
				   NwccEmitCString(pr, TOKEN);
				   fprintf(pr,";\n");
				   
}
_nwcc_seq_end_17: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_opt_commit) {
NwccTraceBacktrackStep("optional", _nwcc_opt_pos);
FilePointResume(_nwcc_opt_pos);
ErrorFlg = 0; MESG = NULL;
}
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_16; }
ErrorFlg = COMP(";");
MESG="\";\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_16; }
ErrorFlg = COMP("Syntax");
MESG="\"Syntax\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_16; }
 
				   NwccHasSyntax = 1;
				   fprintf(pr,"int NwccMain()\n{\n"); 
				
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
extern int Action();
ErrorFlg = Action();
MESG="Action is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
}
_nwcc_seq_end_18: ;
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_16; }
extern int ID();
ErrorFlg = ID();
MESG="ID is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_16; }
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
extern int Action();
ErrorFlg = Action();
MESG="Action is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
}
_nwcc_seq_end_19: ;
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_16; }
 
				   NwccLintEntry = TOKEN;
				   if (NwccUseCtx)
				      fprintf(pr,"extern int %s(NwccCtx* _ctx);\n",TOKEN);
				   else
				      fprintf(pr,"extern int %s();\n",TOKEN);
				   fprintf(pr,"NwccResetLexerConfig();\n");
				   for (size_t _ci = 0; _ci < NwccComments.size(); _ci++) {
				      fprintf(pr,"NwccAddLineComment(");
				      NwccEmitCString(pr, NwccComments[_ci].c_str());
				      fprintf(pr,");\n");
				   }
				   for (size_t _bi = 0; _bi < NwccBlockStarts.size(); _bi++) {
				      fprintf(pr,"NwccAddBlockComment(");
				      NwccEmitCString(pr, NwccBlockStarts[_bi].c_str());
				      fprintf(pr,",");
				      NwccEmitCString(pr, NwccBlockEnds[_bi].c_str());
				      fprintf(pr,");\n");
				   }
				   for (size_t _ki = 0; _ki < NwccKeywords.size(); _ki++) {
				      fprintf(pr,"NwccAddKeyword(");
				      NwccEmitCString(pr, NwccKeywords[_ki].c_str());
				      fprintf(pr,");\n");
				   }
				   for (size_t _oi = 0; _oi < NwccOperators.size(); _oi++) {
				      fprintf(pr,"NwccAddOperator(");
				      NwccEmitCString(pr, NwccOperators[_oi].c_str());
				      fprintf(pr,");\n");
				   }
				   if (!NwccSpaceChars.empty()) {
				      fprintf(pr,"NwccSetSpaceChars(");
				      NwccEmitCString(pr, NwccSpaceChars.c_str());
				      fprintf(pr,");\n");
				   }
				   if (NwccUseCtx) fprintf(pr,"NwccCtx* _ctx = NwccGetCtx();\n");
				   fprintf(pr,"NwccResetErrors();\n");
				   if (NwccUseCtx)
				      fprintf(pr,"ErrorFlg=%s(_ctx);\n",TOKEN);
				   else
				      fprintf(pr,"ErrorFlg=%s();\n",TOKEN);
				   fprintf(pr,"if(ErrorFlg) ErrorStopBest(NwccGetErrorMsg());\n");
				   fprintf(pr,"return NwccErrorCount > 0 ? 1 : 0;\n");
				   fprintf(pr,"}\n\n");
				
ErrorFlg = COMP(";");
MESG="\";\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_16; }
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
extern int Directive();
ErrorFlg = Directive();
MESG="Directive is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
}
_nwcc_seq_end_20: ;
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_12; }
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
extern int Expression();
ErrorFlg = Expression();
MESG="Expression is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_21; }
}
_nwcc_seq_end_21: ;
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_12; }
extern int Eof();
ErrorFlg = Eof();
MESG="Eof is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_12; }

				   if (NwccRuleCount == 0) ErrorStop("no grammar rules ");
				   

				   if (NwccHasSyntax) {
				      fprintf(pr, "static void NwccCoverRegisterAll(void)\n{\n");
				      for (size_t _ci = 0; _ci < NwccRuleNames.size(); _ci++) {
				         fprintf(pr, "    NwccCoverRegister(");
				         NwccEmitCString(pr, NwccRuleNames[_ci].c_str());
				         fprintf(pr, ");\n");
				      }
				      fprintf(pr, "}\n\n");
				      NwccEmitDriver(pr);
				   }
				   fflush(pr);
				   fclose(pr);
				   pr = NULL;
				   for (size_t _j = 0; _j < NwccOptimisticCalls.size(); _j++) {
				      if (NwccRuleTypeMap.find(NwccOptimisticCalls[_j]) != NwccRuleTypeMap.end()) {
				         if (NwccRealPr != NULL) { fclose(NwccRealPr); NwccRealPr = NULL; }
				         if (NwccBuf != NULL) { free(NwccBuf); NwccBuf = NULL; }
				         ErrorStop("typed rule must be defined before use: %s", NwccOptimisticCalls[_j].c_str());
				      }
				   }
				   {
				      std::string _lint_err = NwccLintFinish();
				      if (!_lint_err.empty()) {
				         if (NwccRealPr != NULL) { fclose(NwccRealPr); NwccRealPr = NULL; }
				         if (NwccBuf != NULL) { free(NwccBuf); NwccBuf = NULL; }
				         ErrorStop("%s", _lint_err.c_str());
				      }
				   }
				   if (NwccRealPr != NULL && NwccBuf != NULL) {
				      if (NwccHeaderLen > NwccBufLen) NwccHeaderLen = NwccBufLen;
				      if (NwccCTarget) {
				         fputs("#include <stdio.h>\n#include <ctype.h>\n#include <string.h>\n#include <stdlib.h>\n#include \"nwcc.h\"\n#include \"nwcclex.h\"\n", NwccRealPr);
				      } else {
				         fwrite(NwccBuf, 1, NwccHeaderLen, NwccRealPr);
				      }
				      if (NwccLeadingLen < NwccHeaderLen) NwccLeadingLen = NwccHeaderLen;
				      if (NwccLeadingLen > NwccBufLen) NwccLeadingLen = NwccBufLen;
				      for (size_t _i = 0; _i < NwccRuleNames.size(); _i++) {
				         const std::string& _nm = NwccRuleNames[_i];
				         if (NwccRuleTypeMap.find(_nm) != NwccRuleTypeMap.end()) continue;
				         const char* _qual = NwccStaticFuncs ? "static " : "extern ";
				         if (NwccUseCtx)
				            fprintf(NwccRealPr, "%sint %s(NwccCtx* _ctx);\n", _qual, _nm.c_str());
				         else
				            fprintf(NwccRealPr, "%sint %s();\n", _qual, _nm.c_str());
				      }
				      fwrite(NwccBuf + NwccHeaderLen, 1, NwccLeadingLen - NwccHeaderLen, NwccRealPr);
				      for (size_t _i = 0; _i < NwccRuleNames.size(); _i++) {
				         const std::string& _nm = NwccRuleNames[_i];
				         std::map<std::string, std::string>::iterator _ti = NwccRuleTypeMap.find(_nm);
				         if (_ti == NwccRuleTypeMap.end()) continue;
				         const char* _qual = NwccStaticFuncs ? "static " : "extern ";
				         if (NwccUseCtx)
				            fprintf(NwccRealPr, "%s%s %s(NwccCtx* _ctx);\n", _qual, _ti->second.c_str(), _nm.c_str());
				         else
				            fprintf(NwccRealPr, "%s%s %s(void);\n", _qual, _ti->second.c_str(), _nm.c_str());
				      }
				      fwrite(NwccBuf + NwccLeadingLen, 1, NwccBufLen - NwccLeadingLen, NwccRealPr);
				      fflush(NwccRealPr);
				      pr = NwccRealPr;
				   }
				   if (NwccBuf != NULL) free(NwccBuf);
				   NwccBuf = NULL;
				   NwccBufLen = 0;
				
}
_nwcc_seq_end_12: ;
}
NwccDepthLeave();
NwccTraceLeave("Nwcc");
return ErrorFlg;
}

int Expression()
{
NwccDepthEnter();
NwccTraceEnter("Expression");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int ID();
ErrorFlg = ID();
MESG="ID is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){

				   NwccPendingRuleName = TOKEN;
				   NwccPendingRuleType.clear();
				   NwccPendingRuleLine = LineNumber();
				
{
long _nwcc_opt_pos = FilePointSave();
unsigned long _nwcc_opt_commit = NwccCommitCount;
ErrorFlg = 0; MESG = NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP(":");
MESG="\":\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
 NwccReadRuleType(); 
}
_nwcc_seq_end_23: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_opt_commit) {
NwccTraceBacktrackStep("optional", _nwcc_opt_pos);
FilePointResume(_nwcc_opt_pos);
ErrorFlg = 0; MESG = NULL;
}
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_22; }
ErrorFlg = COMP("=");
MESG="\"=\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_22; }

				   {
				      const std::string& _hnm = NwccPendingRuleName;
				      for (size_t _i = 0; _i < NwccRuleNames.size(); _i++)
				         if (NwccRuleNames[_i] == _hnm) ErrorStop("duplicate rule: %s", _hnm.c_str());
				      NwccRuleNames.push_back(_hnm);
				      bool _htyped = !NwccPendingRuleType.empty();
				      std::string _hret = _htyped ? NwccPendingRuleType : std::string("int");
				      if (_htyped) NwccRuleTypeMap[_hnm] = _hret;
				      fprintf(pr,"%s%s %s(", NwccStaticFuncs ? "static " : "", _hret.c_str(), _hnm.c_str());
				      if (NwccUseCtx) fprintf(pr,"NwccCtx* _ctx");
				      else if (_htyped) fprintf(pr,"void");
				      fprintf(pr,")\n{\n");
				      fprintf(pr,"NwccDepthEnter();\n");
				      fprintf(pr,"NwccTraceEnter(\"%s\");\n", _hnm.c_str());
				      if (_htyped)
				         fprintf(pr,"%s _nwcc_result = (%s)0; (void)_nwcc_result;\n", _hret.c_str(), _hret.c_str());
				   }
				   NwccRuleCount++;
				   strncpy(NwccCurRule, NwccPendingRuleName.c_str(), sizeof(NwccCurRule) - 1);
				   NwccCurRule[sizeof(NwccCurRule) - 1] = '\0';
				   NwccTermDepth = 0;
				   NwccAtStart = 0;
				   NwccLintRuleStart(NwccPendingRuleName, NwccPendingRuleLine);
				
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
extern int Action();
ErrorFlg = Action();
MESG="Action is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
}
_nwcc_seq_end_24: ;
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_22; }
 fprintf(pr,"ErrorFlg = 0;\nMESG=NULL;\n"); 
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
 NwccLintLastNullable = 1; 
}
_nwcc_seq_end_25: ;
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
extern int Term();
ErrorFlg = Term();
MESG="Term is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
ErrorFlg = COMP(";");
MESG="\";\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_26; }
}
_nwcc_seq_end_26: ;
}
}
if (ErrorFlg) {
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_22; }

				   {
				      NwccLintRuleEnd();
				      bool _etyped = !NwccPendingRuleType.empty();
				      std::string _eret = _etyped ? NwccPendingRuleType : std::string("int");
				      fprintf(pr,"NwccDepthLeave();\n");
				      fprintf(pr,"NwccTraceLeave(\"%s\");\n", NwccPendingRuleName.c_str());
				      if (_etyped) {
				         fprintf(pr,"if (ErrorFlg) return (%s)0;\n", _eret.c_str());
				         fprintf(pr,"return _nwcc_result;\n");
				      } else {
				         fprintf(pr,"return ErrorFlg;\n");
				      }
				   }
				   fprintf(pr,"}\n\n");
				
}
_nwcc_seq_end_22: ;
}
NwccDepthLeave();
NwccTraceLeave("Expression");
return ErrorFlg;
}

int ErrMESG()
{
NwccDepthEnter();
NwccTraceEnter("ErrMESG");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("!");
MESG="\"!\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
extern int STRINGS();
ErrorFlg = STRINGS();
MESG="STRINGS is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_27; }

			   fprintf(pr,"MESG=");
			   NwccEmitCString(pr, TOKEN);
			   fprintf(pr,"; NwccOverrideError(MESG);\n");
			   
}
_nwcc_seq_end_27: ;
}
NwccDepthLeave();
NwccTraceLeave("ErrMESG");
return ErrorFlg;
}

int ErrAction()
{
NwccDepthEnter();
NwccTraceEnter("ErrAction");

				 {
				 
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("</!");
MESG="\"</!\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){

				   if (NwccLookaheadDepth > 0) {
				      NwccSkipAction = 1;
				   } else {
				      fprintf(pr, "{\n");
				   }
				   NwccReadAction();
				   if (NwccSkipAction) {
				      NwccSkipAction = 0;
				   } else {
				      fprintf(pr, "\n}\n");
				   }
				
 } 
}
_nwcc_seq_end_28: ;
}
NwccDepthLeave();
NwccTraceLeave("ErrAction");
return ErrorFlg;
}

int Action()
{
NwccDepthEnter();
NwccTraceEnter("Action");

				 {
				
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("</");
MESG="\"</\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){

				   if (NwccLookaheadDepth > 0) {
				      NwccSkipAction = 1;
				   } else if (NwccEmitCommit && !NwccNoActionCommit) {
				      fprintf(pr, "NwccCommit();\n");
				   }
				   NwccReadAction();
				   if (NwccSkipAction) {
				      NwccSkipAction = 0;
				   } else {
				      fprintf(pr, "\n");
				   }
				
 } 
}
_nwcc_seq_end_29: ;
}
NwccDepthLeave();
NwccTraceLeave("Action");
return ErrorFlg;
}

int Term()
{
NwccDepthEnter();
NwccTraceEnter("Term");

		   NwccLintTermEnter();
		   NwccTermDepth++;
		   if (NwccTermDepth == 1) NwccAtStart = 1;
		   fprintf(pr,"{\nlong _nwcc_alt_pos = FilePointSave();\nunsigned long _nwcc_alt_commit = NwccCommitCount;\nErrorFlg=0; MESG=NULL;\n");
		
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int FactorS();
ErrorFlg = FactorS();
MESG="FactorS is missing ";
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
ErrorFlg = COMP("|");
MESG="\"|\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){

		   NwccLintAltBar();
		   if (NwccTermDepth == 1) NwccAtStart = 1;
		   fprintf(pr,"if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {\nNwccTraceBacktrackStep(\"alt\", _nwcc_alt_pos);\nFilePointResume(_nwcc_alt_pos);\nErrorFlg=0; MESG=NULL;\n");
		
extern int FactorS();
ErrorFlg = FactorS();
MESG="FactorS is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_31; }
 fprintf(pr,"}\n"); 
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

		   fprintf(pr,"}\n");
		   if (NwccTermDepth > 0) NwccTermDepth--;
		   NwccLintTermLeave();
		
}
_nwcc_seq_end_30: ;
}
NwccDepthLeave();
NwccTraceLeave("Term");
return ErrorFlg;
}

int FactorS()
{
NwccDepthEnter();
NwccTraceEnter("FactorS");

		   NwccLintSeqEnter();
		   NwccSeqCounter++;
		   NwccSeqStack.push_back(NwccSeqCounter);
		
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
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
}
_nwcc_seq_end_33: ;
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
extern int Action();
ErrorFlg = Action();
MESG="Action is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
 fprintf(pr,"ErrorFlg = 0;MESG=NULL;\n\n"); 
}
_nwcc_seq_end_34: ;
}
}
if (ErrorFlg) {
}
if(!ErrorFlg){

			   if (NwccTermDepth == 1) NwccAtStart = 0;
			   fprintf(pr,"if(!ErrorFlg){\n");
			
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
extern int Factor();
ErrorFlg = Factor();
MESG="Factor is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
 fprintf(pr,"if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_%d; }\n", NwccSeqStack.back()); 
}
_nwcc_seq_end_35: ;
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
extern int Action();
ErrorFlg = Action();
MESG="Action is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
}
_nwcc_seq_end_36: ;
}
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

			   fprintf(pr,"}\n_nwcc_seq_end_%d: ;\n", NwccSeqStack.back());
			   NwccSeqStack.pop_back();
			   NwccLintSeqLeave();
			
}
_nwcc_seq_end_32: ;
}
NwccDepthLeave();
NwccTraceLeave("FactorS");
return ErrorFlg;
}

int Factor()
{
NwccDepthEnter();
NwccTraceEnter("Factor");

				    {
				      long tellsave;
				      tellsave=FilePointSave();
				
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("UNTIL");
MESG="\"UNTIL\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
ErrorFlg = COMP("(");
MESG="\"(\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_38; }
extern int STRINGS();
ErrorFlg = STRINGS();
MESG="STRINGS is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_38; }

				   NwccLintTerminal();
				   fprintf(pr,"UNTIL(");
				   NwccEmitCString(pr, TOKEN);
				   fprintf(pr,");\n");
				   
ErrorFlg = COMP(")");
MESG="\")\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_38; }
}
_nwcc_seq_end_38: ;
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("SKIP");
MESG="\"SKIP\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
ErrorFlg = COMP("(");
MESG="\"(\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_39; }
extern int STRINGS();
ErrorFlg = STRINGS();
MESG="STRINGS is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_39; }

				   NwccLintTerminal();
				   fprintf(pr,"SKIP(");
				   NwccEmitCString(pr, TOKEN);
				   fprintf(pr,");\n");
				   
ErrorFlg = COMP(")");
MESG="\")\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_39; }
}
_nwcc_seq_end_39: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("CHECK");
MESG="\"CHECK\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
ErrorFlg = COMP("(");
MESG="\"(\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_40; }
extern int STRINGS();
ErrorFlg = STRINGS();
MESG="STRINGS is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_40; }

				   fprintf(pr,"ErrorFlg = CHECK(");
				   NwccEmitCString(pr, TOKEN);
				   fprintf(pr,");\n");
				   
ErrorFlg = COMP(")");
MESG="\")\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_40; }
}
_nwcc_seq_end_40: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("RECOVER");
MESG="\"RECOVER\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
ErrorFlg = COMP("(");
MESG="\"(\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_41; }
NwccCommit();
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_41; }

				   NwccLintLaEnter();
				   NwccRecoverStart();
				
extern int Term();
ErrorFlg = Term();
MESG="Term is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_41; }
{
long _nwcc_opt_pos = FilePointSave();
unsigned long _nwcc_opt_commit = NwccCommitCount;
ErrorFlg = 0; MESG = NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP(",");
MESG="\",\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
extern int STRINGS();
ErrorFlg = STRINGS();
MESG="STRINGS is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_42; }
 NwccRecoverAddSync(TOKEN); 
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
ErrorFlg = COMP(",");
MESG="\",\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
extern int STRINGS();
ErrorFlg = STRINGS();
MESG="STRINGS is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_43; }
 NwccRecoverAddSync(TOKEN); 
}
_nwcc_seq_end_43: ;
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_42; }
}
_nwcc_seq_end_42: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_opt_commit) {
NwccTraceBacktrackStep("optional", _nwcc_opt_pos);
FilePointResume(_nwcc_opt_pos);
ErrorFlg = 0; MESG = NULL;
}
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_41; }
ErrorFlg = COMP(")");
MESG="\")\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_41; }

				   if (NwccRecoverSyncStack.empty() || NwccRecoverSyncStack.back().empty())
				      ErrorStop("RECOVER requires at least one sync string ");
				   NwccLintLaLeave();
				   NwccLintTerminal();
				   NwccRecoverEnd();
				
}
_nwcc_seq_end_41: ;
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
ErrorFlg = COMP(":");
MESG="\":\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_44; }

				   NwccCaptureName = TOKEN;
				   NwccCaptureUsed = 0;
				
extern int Factor();
ErrorFlg = Factor();
MESG="Factor is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_44; }

				   if (!NwccCaptureUsed)
				      ErrorStop("label capture requires a typed rule defined before use ");
				   NwccCaptureName.clear();
				
}
_nwcc_seq_end_44: ;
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

				   if (NwccTermDepth == 1 && NwccAtStart && strcmp(TOKEN, NwccCurRule) == 0)
				      ErrorStop("left recursion in rule %s", TOKEN);
				   if (strcmp(TOKEN,"NOT") == 0) {
				      ErrorFlg=1;
				      FilePointResume(tellsave);
				      return ErrorFlg;
				   }
				   NwccLintRef(TOKEN);
				   {
				      std::map<std::string, std::string>::iterator _ti = NwccRuleTypeMap.find(TOKEN);
				      bool _typed = (_ti != NwccRuleTypeMap.end());
				      std::string _ctype = _typed ? _ti->second : std::string("int");
				      const char* _ctxarg = NwccUseCtx ? "_ctx" : "";
				      if (!NwccCaptureName.empty()) {
				         if (!_typed)
				            ErrorStop("label capture requires a typed rule defined before use: %s", TOKEN);
				         fprintf(pr, "%s %s = %s(%s);\n", _ctype.c_str(), NwccCaptureName.c_str(), TOKEN, _ctxarg);
				         NwccCaptureUsed = 1;
				      } else if (_typed) {
				         fprintf(pr, "{ %s _nwcc_call_tmp = %s(%s); (void)_nwcc_call_tmp; }\n", _ctype.c_str(), TOKEN, _ctxarg);
				      } else {
				         NwccOptimisticCalls.push_back(TOKEN);
				         if (!NwccUseCtx) fprintf(pr,"extern int %s();\n",TOKEN);
				         fprintf(pr,"ErrorFlg = %s(%s);\n",TOKEN, _ctxarg);
				      }
				   }
				   fprintf(pr,"MESG=");
			   NwccEmitMissing(pr, TOKEN, 0);
			   fprintf(pr,";\n");
				

	 			   fprintf(pr, "if (ErrorFlg) {\nNwccNoteError(MESG);\n");
				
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
extern int ErrMESG();
ErrorFlg = ErrMESG();
MESG="ErrMESG is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
}
_nwcc_seq_end_46: ;
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
extern int ErrAction();
ErrorFlg = ErrAction();
MESG="ErrAction is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
}
_nwcc_seq_end_47: ;
}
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_45; }

				   fprintf(pr, "}\n");
				
}
_nwcc_seq_end_45: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
extern int STRINGS();
ErrorFlg = STRINGS();
MESG="STRINGS is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
 
				   NwccLintTerminal();
				   fprintf(pr,"ErrorFlg = COMP(");
			   NwccEmitCString(pr, TOKEN);
			   fprintf(pr,");\n");
			   fprintf(pr,"MESG=");
			   NwccEmitMissing(pr, TOKEN, 1);
			   fprintf(pr,";\n");
	 			   fprintf(pr, "if (ErrorFlg) {\nNwccNoteError(MESG);\n");
				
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
extern int ErrMESG();
ErrorFlg = ErrMESG();
MESG="ErrMESG is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
}
_nwcc_seq_end_49: ;
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
extern int ErrAction();
ErrorFlg = ErrAction();
MESG="ErrAction is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
}
_nwcc_seq_end_50: ;
}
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_48; }
 fprintf(pr, "}\n"); 
}
_nwcc_seq_end_48: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
extern int block();
ErrorFlg = block();
MESG="block is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
}
_nwcc_seq_end_51: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("[");
MESG="\"[\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){

				   NwccLintOptEnter();
				   fprintf(pr,"{\nlong _nwcc_opt_pos = FilePointSave();\nunsigned long _nwcc_opt_commit = NwccCommitCount;\nErrorFlg = 0; MESG = NULL;\n");
				
extern int Term();
ErrorFlg = Term();
MESG="Term is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_52; }
ErrorFlg = COMP("]");
MESG="\"]\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_52; }

				   fprintf(pr,"if (ErrorFlg && NwccCommitCount == _nwcc_opt_commit) {\nNwccTraceBacktrackStep(\"optional\", _nwcc_opt_pos);\nFilePointResume(_nwcc_opt_pos);\nErrorFlg = 0; MESG = NULL;\n}\n}\n");
				   NwccLintOptLeave();
				
}
_nwcc_seq_end_52: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
extern int loop();
ErrorFlg = loop();
MESG="loop is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
}
_nwcc_seq_end_53: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("&");
MESG="\"&\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){

				   NwccLintLaEnter();
				   NwccLookaheadDepth++;
				   fprintf(pr,"{\nlong _nwcc_la_pos = FilePointSave();\nconst char* _nwcc_la_msg = MESG;\nErrorFlg = 0; MESG = NULL;\n");
				
extern int Factor();
ErrorFlg = Factor();
MESG="Factor is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_54; }

				   NwccLookaheadDepth--;
				   NwccLintLaLeave();
				   fprintf(pr,"int _nwcc_la_res = ErrorFlg;\nFilePointResume(_nwcc_la_pos);\nErrorFlg = _nwcc_la_res;\nif (!ErrorFlg) { MESG = _nwcc_la_msg; } else { NwccNoteError(MESG); }\n}\n");
				
}
_nwcc_seq_end_54: ;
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

				   NwccLintLaEnter();
				   NwccLookaheadDepth++;
				   fprintf(pr,"{\nlong _nwcc_nla_pos = FilePointSave();\nconst char* _nwcc_nla_msg = MESG;\nErrorFlg = 0; MESG = NULL;\n");
				
extern int Factor();
ErrorFlg = Factor();
MESG="Factor is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_55; }

				   NwccLookaheadDepth--;
				   NwccLintLaLeave();
				   fprintf(pr,"int _nwcc_nla_res = ErrorFlg;\nFilePointResume(_nwcc_nla_pos);\nif (_nwcc_nla_res == 0) { NwccTraceBacktrackStep(\"neg-lookahead\", _nwcc_nla_pos); ErrorFlg = -1; MESG = \"negative lookahead failed \"; NwccNoteError(MESG); } else { ErrorFlg = 0; MESG = _nwcc_nla_msg; }\n}\n");
				
}
_nwcc_seq_end_55: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("?");
MESG="\"?\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
ErrorFlg = COMP("{");
MESG="\"{\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_56; }

				   fprintf(pr,"ErrorFlg = !(");
				   NwccReadBraceExpr();
				   fprintf(pr,");\nif (ErrorFlg) { MESG = \"semantic predicate failed \"; NwccNoteError(MESG); }\n");
				
}
_nwcc_seq_end_56: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("~");
MESG="\"~\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
 fprintf(pr,"NwccCommit();\n"); 
}
_nwcc_seq_end_57: ;
}
}
if (ErrorFlg) {
}
if(!ErrorFlg){
 } 
}
_nwcc_seq_end_37: ;
}
NwccDepthLeave();
NwccTraceLeave("Factor");
return ErrorFlg;
}

int block()
{
NwccDepthEnter();
NwccTraceEnter("block");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("(");
MESG="\"(\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
 NwccLintBlockEnter(); 
extern int Term();
ErrorFlg = Term();
MESG="Term is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_58; }
ErrorFlg = COMP(")");
MESG="\")\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_58; }

				   NwccLintBlockLeave();
				   fprintf(pr,"if (ErrorFlg) {\n");
				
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
extern int ErrMESG();
ErrorFlg = ErrMESG();
MESG="ErrMESG is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
}
_nwcc_seq_end_59: ;
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
extern int ErrAction();
ErrorFlg = ErrAction();
MESG="ErrAction is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
}
_nwcc_seq_end_60: ;
}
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_58; }

				   fprintf(pr,"}\n");
				
}
_nwcc_seq_end_58: ;
}
NwccDepthLeave();
NwccTraceLeave("block");
return ErrorFlg;
}

int loop()
{
NwccDepthEnter();
NwccTraceEnter("loop");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("{");
MESG="\"{\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){

				   NwccLintLoopEnter();
				   fprintf(pr,"{\nint _nwcc_loop_hard_fail = 0;\nfor (;;) {\nlong _nwcc_loop_pos = FilePointSave();\nunsigned long _nwcc_loop_commit = NwccCommitCount;\nErrorFlg = 0; MESG = NULL;\n");
				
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
ErrorFlg = COMP("NOT");
MESG="\"NOT\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
ErrorFlg = COMP("(");
MESG="\"(\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_63; }
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int STRINGS();
ErrorFlg = STRINGS();
MESG="STRINGS is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){

				   fprintf(pr,"if (NOT(");
				   NwccEmitCString(pr, TOKEN);
				   fprintf(pr,")) break;\n");
				
}
_nwcc_seq_end_64: ;
}
if (ErrorFlg) {
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_63; }
ErrorFlg = COMP(")");
MESG="\")\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_63; }
}
_nwcc_seq_end_63: ;
}
if (ErrorFlg) {
}
if(!ErrorFlg){
}
_nwcc_seq_end_62: ;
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_61; }
extern int Term();
ErrorFlg = Term();
MESG="Term is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_61; }
ErrorFlg = COMP("}");
MESG="\"}\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_61; }

				   fprintf(pr,"if (ErrorFlg) {\n if (NwccCommitCount == _nwcc_loop_commit) {\n  NwccTraceBacktrackStep(\"loop\", _nwcc_loop_pos);\n  FilePointResume(_nwcc_loop_pos);\n  ErrorFlg = 0; MESG = NULL;\n } else {\n  _nwcc_loop_hard_fail = 1;\n }\n break;\n}\nif (FilePointSave() == _nwcc_loop_pos)\n ErrorStop(\"endless loop occured\");\n}\nif (!_nwcc_loop_hard_fail) { ErrorFlg = 0; MESG = NULL; }\n}\n");
				   NwccLintLoopLeave();
				
}
_nwcc_seq_end_61: ;
}
NwccDepthLeave();
NwccTraceLeave("loop");
return ErrorFlg;
}

static void NwccCoverRegisterAll(void)
{
    NwccCoverRegister("Directive");
    NwccCoverRegister("Nwcc");
    NwccCoverRegister("Expression");
    NwccCoverRegister("ErrMESG");
    NwccCoverRegister("ErrAction");
    NwccCoverRegister("Action");
    NwccCoverRegister("Term");
    NwccCoverRegister("FactorS");
    NwccCoverRegister("Factor");
    NwccCoverRegister("block");
    NwccCoverRegister("loop");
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
