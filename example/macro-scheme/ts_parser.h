#ifndef TS_PARSER_H
#define TS_PARSER_H

#include "ts_runtime.h"

/* nwcc が生成する EBNF 規則 (macro-scheme.c) から呼ばれる関数 */
int  TsLParen(void);
int  TsRParen(void);
int  TsDot(void);
int  TsQuotePrefix(void);
int  TsVecBegin(void);
int  TsItemStart(void);
int  TsVecItemStart(void);
int  TsString(void);
int  TsCharLit(void);
int  TsBool(void);
int  TsNumber(void);
int  TsSymbol(void);
void TsListBegin(void);
void TsVecBeginNode(void);
void TsQuoteBegin(void);
void TsListAdd(void);
void TsVecAdd(void);
void TsListDot(void);
void TsListEnd(void);
void TsVecEnd(void);
void TsQuoteEnd(void);
void TsEvalTop(void);
void TsMain(void);

#endif  /* TS_PARSER_H */
