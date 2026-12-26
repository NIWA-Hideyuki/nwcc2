/*
 * nwcc_rt.h - reusable runtime helpers for languages built with nwcc
 *
 * Header-only, C99/C++ compatible.  Optional: include from grammar
 * leading actions or from generated parser actions.
 */
#ifndef NWCC_RT_H
#define NWCC_RT_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- arena allocator ---- */
typedef struct NwccArenaBlock {
	struct NwccArenaBlock* next;
	size_t used;
	size_t cap;
	unsigned char data[1];
} NwccArenaBlock;

typedef struct NwccArena {
	NwccArenaBlock* head;
} NwccArena;

static void NwccArenaInit(NwccArena* a)
{
	a->head = NULL;
}

static void* NwccArenaAlloc(NwccArena* a, size_t n)
{
	NwccArenaBlock* b;
	size_t need;
	n = (n + 7u) & ~(size_t)7u;
	if (n == 0) n = 8;
	b = a->head;
	if (b == NULL || b->cap - b->used < n) {
		size_t cap = 4096;
		if (cap < n) cap = n;
		b = (NwccArenaBlock*)malloc(sizeof(NwccArenaBlock) + cap);
		if (b == NULL) return NULL;
		b->next = a->head;
		b->used = 0;
		b->cap = cap;
		a->head = b;
	}
	{
		void* p = b->data + b->used;
		b->used += n;
		memset(p, 0, n);
		return p;
	}
}

static char* NwccArenaStrndup(NwccArena* a, const char* s, size_t len)
{
	char* p = (char*)NwccArenaAlloc(a, len + 1);
	if (p == NULL) return NULL;
	if (len > 0) memcpy(p, s, len);
	p[len] = '\0';
	return p;
}

static char* NwccArenaStrdup(NwccArena* a, const char* s)
{
	return NwccArenaStrndup(a, s, strlen(s));
}

static void NwccArenaFree(NwccArena* a)
{
	NwccArenaBlock* b = a->head;
	while (b != NULL) {
		NwccArenaBlock* n = b->next;
		free(b);
		b = n;
	}
	a->head = NULL;
}

/* ---- AST nodes ---- */
typedef enum {
	NWCC_NODE_NIL = 0,
	NWCC_NODE_INT,
	NWCC_NODE_NUM,
	NWCC_NODE_STR,
	NWCC_NODE_SYM,
	NWCC_NODE_LIST,
	NWCC_NODE_OP
} NwccNodeKind;

typedef struct NwccNode NwccNode;
typedef struct NwccNodeList {
	int count;
	int cap;
	NwccNode** items;
} NwccNodeList;

struct NwccNode {
	int kind;
	long ival;
	double fval;
	char* text;
	NwccNodeList children;
};

static NwccNode* NwccNodeNew(NwccArena* a, int kind)
{
	NwccNode* n = (NwccNode*)NwccArenaAlloc(a, sizeof(NwccNode));
	if (n != NULL) n->kind = kind;
	return n;
}

static NwccNode* NwccNodeInt(NwccArena* a, long v)
{
	NwccNode* n = NwccNodeNew(a, NWCC_NODE_INT);
	if (n != NULL) n->ival = v;
	return n;
}

static NwccNode* NwccNodeNum(NwccArena* a, double v)
{
	NwccNode* n = NwccNodeNew(a, NWCC_NODE_NUM);
	if (n != NULL) n->fval = v;
	return n;
}

static NwccNode* NwccNodeStr(NwccArena* a, const char* s)
{
	NwccNode* n = NwccNodeNew(a, NWCC_NODE_STR);
	if (n != NULL) n->text = NwccArenaStrdup(a, s);
	return n;
}

static NwccNode* NwccNodeSym(NwccArena* a, const char* s)
{
	NwccNode* n = NwccNodeNew(a, NWCC_NODE_SYM);
	if (n != NULL) n->text = NwccArenaStrdup(a, s);
	return n;
}

static NwccNode* NwccNodeOp(NwccArena* a, const char* op)
{
	NwccNode* n = NwccNodeNew(a, NWCC_NODE_OP);
	if (n != NULL) n->text = NwccArenaStrdup(a, op);
	return n;
}

static int NwccNodeAdd(NwccArena* a, NwccNode* parent, NwccNode* child)
{
	NwccNodeList* l;
	if (parent == NULL) return -1;
	l = &parent->children;
	if (parent->kind != NWCC_NODE_LIST) return -1;
	if (l->count >= l->cap) {
		int ncap = l->cap ? l->cap * 2 : 4;
		NwccNode** ni = (NwccNode**)NwccArenaAlloc(a, sizeof(NwccNode*) * (size_t)ncap);
		if (ni == NULL) return -1;
		if (l->count > 0) memcpy(ni, l->items, sizeof(NwccNode*) * (size_t)l->count);
		l->items = ni;
		l->cap = ncap;
	}
	l->items[l->count++] = child;
	return 0;
}

static NwccNode* NwccNodeListNew(NwccArena* a)
{
	return NwccNodeNew(a, NWCC_NODE_LIST);
}

/* ---- dynamic value ---- */
typedef enum {
	NWCC_VAL_NIL = 0,
	NWCC_VAL_BOOL,
	NWCC_VAL_NUM,
	NWCC_VAL_STR,
	NWCC_VAL_NODE
} NwccValKind;

typedef struct NwccValue {
	int kind;
	int boolean;
	double num;
	char* str;
	NwccNode* node;
} NwccValue;

static NwccValue NwccValNil(void)
{
	NwccValue v;
	memset(&v, 0, sizeof(v));
	v.kind = NWCC_VAL_NIL;
	return v;
}

static NwccValue NwccValBool(int b)
{
	NwccValue v = NwccValNil();
	v.kind = NWCC_VAL_BOOL;
	v.boolean = b ? 1 : 0;
	return v;
}

static NwccValue NwccValNum(double d)
{
	NwccValue v = NwccValNil();
	v.kind = NWCC_VAL_NUM;
	v.num = d;
	return v;
}

static NwccValue NwccValStr(char* s)
{
	NwccValue v = NwccValNil();
	v.kind = NWCC_VAL_STR;
	v.str = s;
	return v;
}

static NwccValue NwccValNode(NwccNode* n)
{
	NwccValue v = NwccValNil();
	v.kind = NWCC_VAL_NODE;
	v.node = n;
	return v;
}

/* ---- REPL continuation helper ----
 * Returns 1 when buf still has unmatched open delimiters (ignoring quoted
 * strings and //, /* comments).  open_seq/close_seq are single-character
 * delimiter strings such as "(" / ")" or "{" / "}".
 */
static int NwccReplNeedMore(const char* buf, const char* open_seq, const char* close_seq)
{
	int depth = 0;
	int i = 0;
	int quote = 0;
	int esc = 0;
	char oc = open_seq ? open_seq[0] : '{';
	char cc = close_seq ? close_seq[0] : '}';

	if (buf == NULL) return 0;
	while (buf[i] != '\0') {
		char c = buf[i++];
		if (quote) {
			if (esc) {
				esc = 0;
			} else if (c == '\\') {
				esc = 1;
			} else if (c == quote) {
				quote = 0;
			}
			continue;
		}
		if (c == '"' || c == '\'') {
			quote = c;
			continue;
		}
		if (c == '/' && buf[i] == '/') {
			while (buf[i] != '\0' && buf[i] != '\n') i++;
			continue;
		}
		if (c == '/' && buf[i] == '*') {
			i++;
			while (buf[i] != '\0') {
				if (buf[i] == '*' && buf[i + 1] == '/') { i += 2; break; }
				i++;
			}
			continue;
		}
		if (c == oc) depth++;
		else if (c == cc && depth > 0) depth--;
	}
	return (depth > 0 || quote != 0) ? 1 : 0;
}

/* ---- operator-precedence expression evaluator ----
 * Token stream callback returns:
 *   0 = end, 1 = number (tok->num), 2 = operator (tok->op), 3 = '(' , 4 = ')'
 * ops[] defines precedence (larger binds tighter); unary ops have unary=1 and
 * are only accepted in prefix position.
 */
typedef struct NwccExprToken {
	int kind;
	const char* op;
	double num;
} NwccExprToken;

typedef struct NwccOpInfo {
	const char* op;
	int prec;
	int right_assoc;
	int unary;
} NwccOpInfo;

typedef int (*NwccExprNextFn)(void* ud, NwccExprToken* out);
typedef double (*NwccExprBinFn)(void* ud, const char* op, double a, double b);
typedef double (*NwccExprUnFn)(void* ud, const char* op, double a);

typedef struct NwccExprConfig {
	const NwccOpInfo* ops;
	int nops;
	NwccExprNextFn next;
	void* ud;
	NwccExprBinFn apply_bin;
	NwccExprUnFn apply_unary;
} NwccExprConfig;

typedef struct NwccExprState {
	NwccExprConfig* cfg;
	NwccExprToken cur;
	int has_cur;
	int error;
} NwccExprState;

static const NwccOpInfo* NwccExprLookup(NwccExprConfig* cfg, const char* op, int unary)
{
	int i;
	for (i = 0; i < cfg->nops; i++) {
		if (cfg->ops[i].op != NULL && strcmp(cfg->ops[i].op, op) == 0 &&
		    (cfg->ops[i].unary != 0) == (unary != 0)) {
			return &cfg->ops[i];
		}
	}
	return NULL;
}

static void NwccExprAdvance(NwccExprState* st)
{
	st->cur.kind = 0;
	st->cur.op = NULL;
	st->cur.num = 0.0;
	if (st->cfg->next(st->cfg->ud, &st->cur) != 0) {
		st->has_cur = 1;
	} else {
		st->has_cur = 0;
		st->cur.kind = 0;
	}
}

static double NwccExprParsePrec(NwccExprState* st, int min_prec);

static double NwccExprParsePrimary(NwccExprState* st)
{
	double v = 0.0;
	const NwccOpInfo* u;
	if (!st->has_cur) { st->error = 1; return 0.0; }
	if (st->cur.kind == 1) {
		v = st->cur.num;
		NwccExprAdvance(st);
		return v;
	}
	if (st->cur.kind == 3) {
		NwccExprAdvance(st);
		v = NwccExprParsePrec(st, 0);
		if (!st->has_cur || st->cur.kind != 4) { st->error = 1; return 0.0; }
		NwccExprAdvance(st);
		return v;
	}
	if (st->cur.kind == 2) {
		u = NwccExprLookup(st->cfg, st->cur.op ? st->cur.op : "", 1);
		if (u == NULL) { st->error = 1; return 0.0; }
		{
			const char* op = st->cur.op;
			NwccExprAdvance(st);
			v = NwccExprParsePrimary(st);
			if (st->cfg->apply_unary != NULL)
				v = st->cfg->apply_unary(st->cfg->ud, op, v);
		}
		return v;
	}
	st->error = 1;
	return 0.0;
}

static double NwccExprParsePrec(NwccExprState* st, int min_prec)
{
	double lhs = NwccExprParsePrimary(st);
	while (st->has_cur && st->cur.kind == 2 && !st->error) {
		const NwccOpInfo* oi = NwccExprLookup(st->cfg, st->cur.op ? st->cur.op : "", 0);
		const char* op;
		int next_min;
		int prec;
		double rhs;
		if (oi == NULL) { st->error = 1; break; }
		prec = oi->prec;
		if (prec < min_prec) break;
		op = st->cur.op;
		next_min = oi->right_assoc ? prec : prec + 1;
		NwccExprAdvance(st);
		rhs = NwccExprParsePrec(st, next_min);
		if (st->cfg->apply_bin != NULL)
			lhs = st->cfg->apply_bin(st->cfg->ud, op, lhs, rhs);
		else
			lhs = rhs;
	}
	return lhs;
}

static double NwccExprEval(NwccExprConfig* cfg, int* err)
{
	NwccExprState st;
	double v;
	st.cfg = cfg;
	st.has_cur = 0;
	st.error = 0;
	st.cur.kind = 0;
	st.cur.op = NULL;
	st.cur.num = 0.0;
	NwccExprAdvance(&st);
	v = NwccExprParsePrec(&st, 0);
	if (st.has_cur) st.error = 1;
	if (err != NULL) *err = st.error;
	return v;
}

#ifdef __cplusplus
}
#endif

#endif /* NWCC_RT_H */
