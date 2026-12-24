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

int NwccScaffoldCommand(int argc, char** argv)
{
	const char* name;
	char exe[4096];
	char basedir[4096];
	char path[8192];
	char* rp;
	size_t i;
	struct stat st;

	if (argc < 3) {
		fprintf(stderr, "usage: %s new <name>\n", argv[0]);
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
	rp = realpath(argv[0], exe);
	strncpy(basedir, rp ? exe : ".", sizeof(basedir) - 1);
	basedir[sizeof(basedir) - 1] = '\0';
	{
		char* sl = strrchr(basedir, '/');
		if (sl != NULL) *sl = '\0';
		else strcpy(basedir, ".");
	}
	if (mkdir(name, 0755) != 0 && errno != EEXIST) {
		fprintf(stderr, "cannot create directory %s\n", name);
		return 1;
	}
	if (stat(name, &st) != 0 || !S_ISDIR(st.st_mode)) {
		fprintf(stderr, "not a directory: %s\n", name);
		return 1;
	}
	snprintf(path, sizeof(path), "%s/%s.n", name, name);
	if (NwccScaffoldWrite(path,
		"/* %s: generated by nwcc2 new */\n"
		"Comment \"#\";\n"
		"Target C;\n"
		"Suffix %s;\n"
		"Syntax Main;\n"
		"Main = { stmt } Eof ;\n"
		"stmt = \"print\" CSTRINGS \";\" </ fprintf(pr, \"%%s\\n\", TOKEN); /> ;\n",
		name, name, "") != 0) return 1;
	snprintf(path, sizeof(path), "%s/Makefile", name);
	if (NwccScaffoldWrite(path,
		"NWCC ?= %s/nwcc2\n"
		"RUNTIME ?= %s/nwcclex.c\n"
		"INCLUDES = -I%s\n"
		"CC ?= cc\n"
		"all: %s\n"
		"%s: %s.c nwcclex.o\n"
		"\t$(CC) $(INCLUDES) -o $@ %s.c nwcclex.o\n"
		"%s.c: %s.n\n"
		"\t$(NWCC) %s.n\n"
		"nwcclex.o: $(RUNTIME)\n"
		"\t$(CC) $(INCLUDES) -c $(RUNTIME) -o nwcclex.o\n"
		"test: %s\n"
		"\tprintf 'print \"hello\";\\n' > hello.%s\n"
		"\t./%s hello.%s | grep -q hello\n"
		"clean:\n"
		"\trm -f %s %s.c nwcclex.o hello.%s\n",
		basedir, basedir, basedir, name, name, name, name, name, name, name, name, name, name, name, name, name, name, name) != 0) return 1;
	snprintf(path, sizeof(path), "%s/README.md", name);
	if (NwccScaffoldWrite(path,
		"# %s\n\n"
		"Generated by `nwcc2 new %s`.\n\n"
		"Build and run:\n\n"
		"    make\n"
		"    make test\n\n"
		"Edit `%s.n` and add rules/actions.  `print \"text\";` is the starter statement.\n",
		name, name, name) != 0) return 1;
	fprintf(stderr, "created %s/ (%s.n, Makefile, README.md)\n", name, name);
	return 0;
}

static const char* NwccDriverSource =
	"#if defined(__GNUC__)\n"
	"extern int NwccScaffoldCommand(int argc, char** argv) __attribute__((weak));\n"
	"#endif\n"
	"static void NwccUsage(const char* argv0)\n"
	"{\n"
	"    fprintf(stderr, \" %s <source> [-o <output>] [--trace] \\n\", argv0);\n"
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
	"\n"
	"    NwccArgc = argc;\n"
	"    NwccArgv = argv;\n"
	"\n"
	"    if (argc >= 2 && strcmp(argv[1], \"new\") == 0) {\n"
	"#if defined(__GNUC__)\n"
	"        if (NwccScaffoldCommand != NULL) return NwccScaffoldCommand(argc, argv);\n"
	"#endif\n"
	"        fprintf(stderr, \"new command is not supported by this parser \\n\");\n"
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
	"    if (outpath != NULL) {\n"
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
	"    NwccMain();\n"
	"    if (pr != NULL && pr != stdout) fclose(pr);\n"
	"    if (RdFp != NULL && RdFp != stdin) fclose(RdFp);\n"
	"    return 0;\n"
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
if(ErrorFlg) ErrorStopMsg(NwccGetErrorMsg());
return 0;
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_5; }
 NwccSpaceChars = TOKEN; 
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_6; }

	       if (strcmp(TOKEN, "C") == 0) NwccCTarget = 1;
	       else ErrorStop("unknown target: %s", TOKEN);
	    
ErrorFlg = COMP(";");
MESG="\";\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_6; }
}
_nwcc_seq_end_6: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_7; }
}
_nwcc_seq_end_7: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_8; }
}
_nwcc_seq_end_8: ;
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
_nwcc_seq_end_10: ;
}
if (ErrorFlg) {
 if (NwccCommitCount == _nwcc_loop_commit) {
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
_nwcc_seq_end_11: ;
}
if (ErrorFlg) {
 if (NwccCommitCount == _nwcc_loop_commit) {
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_9; }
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
_nwcc_seq_end_12: ;
}
if (ErrorFlg) {
 if (NwccCommitCount == _nwcc_loop_commit) {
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_9; }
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_13; }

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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_14; }

				   fprintf(pr,"const char* OutputSuffix=");
				   NwccEmitCString(pr, TOKEN);
				   fprintf(pr,";\n");
				   
}
_nwcc_seq_end_14: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_opt_commit) {
FilePointResume(_nwcc_opt_pos);
ErrorFlg = 0; MESG = NULL;
}
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_13; }
ErrorFlg = COMP(";");
MESG="\";\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_13; }
ErrorFlg = COMP("Syntax");
MESG="\"Syntax\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_13; }
 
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
_nwcc_seq_end_15: ;
}
if (ErrorFlg) {
 if (NwccCommitCount == _nwcc_loop_commit) {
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_13; }
extern int ID();
ErrorFlg = ID();
MESG="ID is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_13; }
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
_nwcc_seq_end_16: ;
}
if (ErrorFlg) {
 if (NwccCommitCount == _nwcc_loop_commit) {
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_13; }
 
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
				   fprintf(pr,"if(ErrorFlg) ErrorStopMsg(NwccGetErrorMsg());\n");
				   fprintf(pr,"return 0;\n");
				   fprintf(pr,"}\n\n");
				
ErrorFlg = COMP(";");
MESG="\";\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_13; }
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
_nwcc_seq_end_17: ;
}
if (ErrorFlg) {
 if (NwccCommitCount == _nwcc_loop_commit) {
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_13; }
}
_nwcc_seq_end_13: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_opt_commit) {
FilePointResume(_nwcc_opt_pos);
ErrorFlg = 0; MESG = NULL;
}
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_9; }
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_18; }
}
_nwcc_seq_end_18: ;
}
if (ErrorFlg) {
 if (NwccCommitCount == _nwcc_loop_commit) {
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_9; }
extern int Eof();
ErrorFlg = Eof();
MESG="Eof is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_9; }

				   if (NwccRuleCount == 0) ErrorStop("no grammar rules ");
				   

				   if (NwccHasSyntax) NwccEmitDriver(pr);
				   fflush(pr);
				   fclose(pr);
				   pr = NULL;
				   for (size_t _j = 0; _j < NwccOptimisticCalls.size(); _j++) {
				      if (NwccRuleTypeMap.find(NwccOptimisticCalls[_j]) != NwccRuleTypeMap.end()) {
				         if (NwccRealPr != NULL) { fclose(NwccRealPr); NwccRealPr = NULL; }
				         ErrorStop("typed rule must be defined before use: %s", NwccOptimisticCalls[_j].c_str());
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
				   NwccBuf = NULL;
				   NwccBufLen = 0;
				
}
_nwcc_seq_end_9: ;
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
_nwcc_seq_end_20: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_opt_commit) {
FilePointResume(_nwcc_opt_pos);
ErrorFlg = 0; MESG = NULL;
}
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_19; }
ErrorFlg = COMP("=");
MESG="\"=\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_19; }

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
_nwcc_seq_end_21: ;
}
if (ErrorFlg) {
 if (NwccCommitCount == _nwcc_loop_commit) {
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_19; }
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
}
_nwcc_seq_end_22: ;
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_23; }
}
_nwcc_seq_end_23: ;
}
}
if (ErrorFlg) {
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_19; }

				   {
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
_nwcc_seq_end_19: ;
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_24; }

			   fprintf(pr,"MESG=");
			   NwccEmitCString(pr, TOKEN);
			   fprintf(pr,"; NwccOverrideError(MESG);\n");
			   
}
_nwcc_seq_end_24: ;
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
_nwcc_seq_end_25: ;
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
_nwcc_seq_end_26: ;
}
NwccDepthLeave();
NwccTraceLeave("Action");
return ErrorFlg;
}

int Term()
{
NwccDepthEnter();
NwccTraceEnter("Term");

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

		   if (NwccTermDepth == 1) NwccAtStart = 1;
		   fprintf(pr,"if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {\nFilePointResume(_nwcc_alt_pos);\nErrorFlg=0; MESG=NULL;\n");
		
extern int FactorS();
ErrorFlg = FactorS();
MESG="FactorS is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_28; }
 fprintf(pr,"}\n"); 
}
_nwcc_seq_end_28: ;
}
if (ErrorFlg) {
 if (NwccCommitCount == _nwcc_loop_commit) {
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_27; }

		   fprintf(pr,"}\n");
		   if (NwccTermDepth > 0) NwccTermDepth--;
		
}
_nwcc_seq_end_27: ;
}
NwccDepthLeave();
NwccTraceLeave("Term");
return ErrorFlg;
}

int FactorS()
{
NwccDepthEnter();
NwccTraceEnter("FactorS");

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
_nwcc_seq_end_30: ;
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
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
_nwcc_seq_end_31: ;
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
_nwcc_seq_end_32: ;
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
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
_nwcc_seq_end_33: ;
}
}
if (ErrorFlg) {
 if (NwccCommitCount == _nwcc_loop_commit) {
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_29; }

			   fprintf(pr,"}\n_nwcc_seq_end_%d: ;\n", NwccSeqStack.back());
			   NwccSeqStack.pop_back();
			
}
_nwcc_seq_end_29: ;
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_35; }
extern int STRINGS();
ErrorFlg = STRINGS();
MESG="STRINGS is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_35; }

				   fprintf(pr,"UNTIL(");
				   NwccEmitCString(pr, TOKEN);
				   fprintf(pr,");\n");
				   
ErrorFlg = COMP(")");
MESG="\")\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_35; }
}
_nwcc_seq_end_35: ;
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_36; }
extern int STRINGS();
ErrorFlg = STRINGS();
MESG="STRINGS is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_36; }

				   fprintf(pr,"SKIP(");
				   NwccEmitCString(pr, TOKEN);
				   fprintf(pr,");\n");
				   
ErrorFlg = COMP(")");
MESG="\")\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_36; }
}
_nwcc_seq_end_36: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_37; }
extern int STRINGS();
ErrorFlg = STRINGS();
MESG="STRINGS is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_37; }

				   fprintf(pr,"ErrorFlg = CHECK(");
				   NwccEmitCString(pr, TOKEN);
				   fprintf(pr,");\n");
				   
ErrorFlg = COMP(")");
MESG="\")\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_37; }
}
_nwcc_seq_end_37: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_38; }

				   NwccCaptureName = TOKEN;
				   NwccCaptureUsed = 0;
				
extern int Factor();
ErrorFlg = Factor();
MESG="Factor is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_38; }

				   if (!NwccCaptureUsed)
				      ErrorStop("label capture requires a typed rule defined before use ");
				   NwccCaptureName.clear();
				
}
_nwcc_seq_end_38: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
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
_nwcc_seq_end_40: ;
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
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
_nwcc_seq_end_41: ;
}
}
if (ErrorFlg) {
 if (NwccCommitCount == _nwcc_loop_commit) {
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_39; }

				   fprintf(pr, "}\n");
				
}
_nwcc_seq_end_39: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
extern int STRINGS();
ErrorFlg = STRINGS();
MESG="STRINGS is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
 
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
_nwcc_seq_end_43: ;
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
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
_nwcc_seq_end_44: ;
}
}
if (ErrorFlg) {
 if (NwccCommitCount == _nwcc_loop_commit) {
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
 fprintf(pr, "}\n"); 
}
_nwcc_seq_end_42: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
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
_nwcc_seq_end_45: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("[");
MESG="\"[\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){

				   fprintf(pr,"{\nlong _nwcc_opt_pos = FilePointSave();\nunsigned long _nwcc_opt_commit = NwccCommitCount;\nErrorFlg = 0; MESG = NULL;\n");
				
extern int Term();
ErrorFlg = Term();
MESG="Term is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_46; }
ErrorFlg = COMP("]");
MESG="\"]\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_46; }

				   fprintf(pr,"if (ErrorFlg && NwccCommitCount == _nwcc_opt_commit) {\nFilePointResume(_nwcc_opt_pos);\nErrorFlg = 0; MESG = NULL;\n}\n}\n");
				
}
_nwcc_seq_end_46: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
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
_nwcc_seq_end_47: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("&");
MESG="\"&\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){

				   NwccLookaheadDepth++;
				   fprintf(pr,"{\nlong _nwcc_la_pos = FilePointSave();\nconst char* _nwcc_la_msg = MESG;\nErrorFlg = 0; MESG = NULL;\n");
				
extern int Factor();
ErrorFlg = Factor();
MESG="Factor is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_48; }

				   NwccLookaheadDepth--;
				   fprintf(pr,"int _nwcc_la_res = ErrorFlg;\nFilePointResume(_nwcc_la_pos);\nErrorFlg = _nwcc_la_res;\nif (!ErrorFlg) { MESG = _nwcc_la_msg; } else { NwccNoteError(MESG); }\n}\n");
				
}
_nwcc_seq_end_48: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
ErrorFlg = COMP("!");
MESG="\"!\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){

				   NwccLookaheadDepth++;
				   fprintf(pr,"{\nlong _nwcc_nla_pos = FilePointSave();\nconst char* _nwcc_nla_msg = MESG;\nErrorFlg = 0; MESG = NULL;\n");
				
extern int Factor();
ErrorFlg = Factor();
MESG="Factor is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_49; }

				   NwccLookaheadDepth--;
				   fprintf(pr,"int _nwcc_nla_res = ErrorFlg;\nFilePointResume(_nwcc_nla_pos);\nif (_nwcc_nla_res == 0) { ErrorFlg = -1; MESG = \"negative lookahead failed \"; NwccNoteError(MESG); } else { ErrorFlg = 0; MESG = _nwcc_nla_msg; }\n}\n");
				
}
_nwcc_seq_end_49: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_50; }

				   fprintf(pr,"ErrorFlg = !(");
				   NwccReadBraceExpr();
				   fprintf(pr,");\nif (ErrorFlg) { MESG = \"semantic predicate failed \"; NwccNoteError(MESG); }\n");
				
}
_nwcc_seq_end_50: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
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
_nwcc_seq_end_51: ;
}
}
if (ErrorFlg) {
}
if(!ErrorFlg){
 } 
}
_nwcc_seq_end_34: ;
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
extern int Term();
ErrorFlg = Term();
MESG="Term is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_52; }
ErrorFlg = COMP(")");
MESG="\")\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_52; }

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
_nwcc_seq_end_53: ;
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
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
_nwcc_seq_end_54: ;
}
}
if (ErrorFlg) {
 if (NwccCommitCount == _nwcc_loop_commit) {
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_52; }

				   fprintf(pr,"}\n");
				
}
_nwcc_seq_end_52: ;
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_57; }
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
_nwcc_seq_end_58: ;
}
if (ErrorFlg) {
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_57; }
ErrorFlg = COMP(")");
MESG="\")\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_57; }
}
_nwcc_seq_end_57: ;
}
if (ErrorFlg) {
}
if(!ErrorFlg){
}
_nwcc_seq_end_56: ;
}
if (ErrorFlg) {
 if (NwccCommitCount == _nwcc_loop_commit) {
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_55; }
extern int Term();
ErrorFlg = Term();
MESG="Term is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_55; }
ErrorFlg = COMP("}");
MESG="\"}\" is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_55; }

				   fprintf(pr,"if (ErrorFlg) {\n if (NwccCommitCount == _nwcc_loop_commit) {\n  FilePointResume(_nwcc_loop_pos);\n  ErrorFlg = 0; MESG = NULL;\n } else {\n  _nwcc_loop_hard_fail = 1;\n }\n break;\n}\nif (FilePointSave() == _nwcc_loop_pos)\n ErrorStop(\"endless loop occured\");\n}\nif (!_nwcc_loop_hard_fail) { ErrorFlg = 0; MESG = NULL; }\n}\n");
				
}
_nwcc_seq_end_55: ;
}
NwccDepthLeave();
NwccTraceLeave("loop");
return ErrorFlg;
}

#if defined(__GNUC__)
extern int NwccScaffoldCommand(int argc, char** argv) __attribute__((weak));
#endif
static void NwccUsage(const char* argv0)
{
    fprintf(stderr, " %s <source> [-o <output>] [--trace] \n", argv0);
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

    NwccArgc = argc;
    NwccArgv = argv;

    if (argc >= 2 && strcmp(argv[1], "new") == 0) {
#if defined(__GNUC__)
        if (NwccScaffoldCommand != NULL) return NwccScaffoldCommand(argc, argv);
#endif
        fprintf(stderr, "new command is not supported by this parser \n");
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
    if (outpath != NULL) {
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

    NwccMain();
    if (pr != NULL && pr != stdout) fclose(pr);
    if (RdFp != NULL && RdFp != stdin) fclose(RdFp);
    return 0;
}
