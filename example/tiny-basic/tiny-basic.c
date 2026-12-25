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
extern int Main();
extern int program();
extern int statement();
extern int rem_stmt();
extern int end_stmt();
extern int clr_stmt();
extern int sleep_stmt();
extern int block();
extern int dim_stmt();
extern int dim_entry();
extern int print_stmt();
extern int input_stmt();
extern int assign_stmt();
extern int if_stmt();
extern int while_stmt();
extern int for_stmt();
extern int expr();
extern int cmp_expr();
extern int add_expr();
extern int mul_expr();
extern int unary();
extern int primary();

/*
 * tiny-basic.n - tiny-basic インタプリタ (nwcc example)
 *
 * nwcc の EBNF 規則から再帰下降パーサを生成し、basic_runtime.c の
 * 解釈実行ルーチンを呼び出します。各 </ ... /> アクションが実行ノード
 * (AST) を組み立て、BkMain がツリー走査で実行します。
 *
 *   ./tiny-basic            # REPL (標準入力から対話的に実行)
 *   ./tiny-basic x.bas      # ファイルを実行
 *
 * 旧コンパイラ版は tiny-basic-compiler.n に保存してあります。
 */
#include "basic_runtime.h"

const char* InputSuffix="bas";
const char* OutputSuffix="";
int NwccMain()
{
extern int Main();
NwccResetLexerConfig();
NwccResetErrors();
ErrorFlg=Main();
if(ErrorFlg) ErrorStopBest(NwccGetErrorMsg());
return NwccErrorCount > 0 ? 1 : 0;
}

int Main()
{
NwccDepthEnter();
NwccTraceEnter("Main");
NwccCommit();
 BkMain(); 
ErrorFlg = 0;
MESG=NULL;
NwccDepthLeave();
NwccTraceLeave("Main");
return ErrorFlg;
}

int program()
{
NwccDepthEnter();
NwccTraceEnter("program");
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
extern int statement();
ErrorFlg = statement();
MESG="statement is missing ";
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
extern int Eof();
ErrorFlg = Eof();
MESG="Eof is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_1; }
}
_nwcc_seq_end_1: ;
}
NwccDepthLeave();
NwccTraceLeave("program");
return ErrorFlg;
}

int statement()
{
NwccDepthEnter();
NwccTraceEnter("statement");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int rem_stmt();
ErrorFlg = rem_stmt();
MESG="rem_stmt is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
}
_nwcc_seq_end_3: ;
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
extern int end_stmt();
ErrorFlg = end_stmt();
MESG="end_stmt is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
}
_nwcc_seq_end_4: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
extern int clr_stmt();
ErrorFlg = clr_stmt();
MESG="clr_stmt is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
}
_nwcc_seq_end_5: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
extern int sleep_stmt();
ErrorFlg = sleep_stmt();
MESG="sleep_stmt is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
}
_nwcc_seq_end_6: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
extern int dim_stmt();
ErrorFlg = dim_stmt();
MESG="dim_stmt is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
}
_nwcc_seq_end_7: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
extern int if_stmt();
ErrorFlg = if_stmt();
MESG="if_stmt is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
}
_nwcc_seq_end_8: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
extern int while_stmt();
ErrorFlg = while_stmt();
MESG="while_stmt is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
}
_nwcc_seq_end_9: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
extern int for_stmt();
ErrorFlg = for_stmt();
MESG="for_stmt is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
}
_nwcc_seq_end_10: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
extern int print_stmt();
ErrorFlg = print_stmt();
MESG="print_stmt is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
}
_nwcc_seq_end_11: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
extern int input_stmt();
ErrorFlg = input_stmt();
MESG="input_stmt is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
}
_nwcc_seq_end_12: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
extern int assign_stmt();
ErrorFlg = assign_stmt();
MESG="assign_stmt is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
}
_nwcc_seq_end_13: ;
}
}
NwccDepthLeave();
NwccTraceLeave("statement");
return ErrorFlg;
}

int rem_stmt()
{
NwccDepthEnter();
NwccTraceEnter("rem_stmt");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int BkRem();
ErrorFlg = BkRem();
MESG="BkRem is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
}
_nwcc_seq_end_14: ;
}
NwccDepthLeave();
NwccTraceLeave("rem_stmt");
return ErrorFlg;
}

int end_stmt()
{
NwccDepthEnter();
NwccTraceEnter("end_stmt");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int BkEnd();
ErrorFlg = BkEnd();
MESG="BkEnd is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
}
_nwcc_seq_end_15: ;
}
NwccDepthLeave();
NwccTraceLeave("end_stmt");
return ErrorFlg;
}

int clr_stmt()
{
NwccDepthEnter();
NwccTraceEnter("clr_stmt");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int BkClr();
ErrorFlg = BkClr();
MESG="BkClr is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 BkClrStmt(); 
}
_nwcc_seq_end_16: ;
}
NwccDepthLeave();
NwccTraceLeave("clr_stmt");
return ErrorFlg;
}

int sleep_stmt()
{
NwccDepthEnter();
NwccTraceEnter("sleep_stmt");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int BkSleep();
ErrorFlg = BkSleep();
MESG="BkSleep is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
extern int expr();
ErrorFlg = expr();
MESG="expr is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_17; }
NwccCommit();
 BkSleepEnd(); 
}
_nwcc_seq_end_17: ;
}
NwccDepthLeave();
NwccTraceLeave("sleep_stmt");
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
extern int statement();
ErrorFlg = statement();
MESG="statement is missing ";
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
if(!ErrorFlg){
}
_nwcc_seq_end_18: ;
}
NwccDepthLeave();
NwccTraceLeave("block");
return ErrorFlg;
}

int dim_stmt()
{
NwccDepthEnter();
NwccTraceEnter("dim_stmt");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int BkDim();
ErrorFlg = BkDim();
MESG="BkDim is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
extern int dim_entry();
ErrorFlg = dim_entry();
MESG="dim_entry is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_20; }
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
extern int BkPrintComma();
ErrorFlg = BkPrintComma();
MESG="BkPrintComma is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
extern int dim_entry();
ErrorFlg = dim_entry();
MESG="dim_entry is missing ";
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_20; }
}
_nwcc_seq_end_20: ;
}
NwccDepthLeave();
NwccTraceLeave("dim_stmt");
return ErrorFlg;
}

int dim_entry()
{
NwccDepthEnter();
NwccTraceEnter("dim_entry");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int BkIdentAny();
ErrorFlg = BkIdentAny();
MESG="BkIdentAny is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 BkDimName(); 
extern int BkOpenParen();
ErrorFlg = BkOpenParen();
MESG="BkOpenParen is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_22; }
NwccCommit();
 BkDimOpen(); 
extern int expr();
ErrorFlg = expr();
MESG="expr is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_22; }
NwccCommit();
 BkExprIndex(); 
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
extern int BkComma();
ErrorFlg = BkComma();
MESG="BkComma is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
extern int expr();
ErrorFlg = expr();
MESG="expr is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_23; }
NwccCommit();
 BkExprIndex(); 
}
_nwcc_seq_end_23: ;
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
extern int BkCloseParen();
ErrorFlg = BkCloseParen();
MESG="BkCloseParen is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_22; }
NwccCommit();
 BkDimClose(); 
}
_nwcc_seq_end_22: ;
}
NwccDepthLeave();
NwccTraceLeave("dim_entry");
return ErrorFlg;
}

int print_stmt()
{
NwccDepthEnter();
NwccTraceEnter("print_stmt");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int BkPrint();
ErrorFlg = BkPrint();
MESG="BkPrint is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 BkPrintStart(); 
{
long _nwcc_opt_pos = FilePointSave();
unsigned long _nwcc_opt_commit = NwccCommitCount;
ErrorFlg = 0; MESG = NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int expr();
ErrorFlg = expr();
MESG="expr is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 BkPrintItem(); 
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
extern int BkPrintComma();
ErrorFlg = BkPrintComma();
MESG="BkPrintComma is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 BkPrintSep(1); 
}
_nwcc_seq_end_27: ;
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
extern int BkSemi();
ErrorFlg = BkSemi();
MESG="BkSemi is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 BkPrintSep(0); 
}
_nwcc_seq_end_28: ;
}
}
if (ErrorFlg) {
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
extern int expr();
ErrorFlg = expr();
MESG="expr is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 BkPrintItem(); 
}
_nwcc_seq_end_29: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_opt_commit) {
NwccTraceBacktrackStep("optional", _nwcc_opt_pos);
FilePointResume(_nwcc_opt_pos);
ErrorFlg = 0; MESG = NULL;
}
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_25; }
}
_nwcc_seq_end_25: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_opt_commit) {
NwccTraceBacktrackStep("optional", _nwcc_opt_pos);
FilePointResume(_nwcc_opt_pos);
ErrorFlg = 0; MESG = NULL;
}
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_24; }
NwccCommit();
 BkPrintEnd(); 
}
_nwcc_seq_end_24: ;
}
NwccDepthLeave();
NwccTraceLeave("print_stmt");
return ErrorFlg;
}

int input_stmt()
{
NwccDepthEnter();
NwccTraceEnter("input_stmt");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int BkInput();
ErrorFlg = BkInput();
MESG="BkInput is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
extern int BkIdentAny();
ErrorFlg = BkIdentAny();
MESG="BkIdentAny is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_30; }
NwccCommit();
 BkInputEnd(); 
}
_nwcc_seq_end_30: ;
}
NwccDepthLeave();
NwccTraceLeave("input_stmt");
return ErrorFlg;
}

int assign_stmt()
{
NwccDepthEnter();
NwccTraceEnter("assign_stmt");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int BkAssignTarget();
ErrorFlg = BkAssignTarget();
MESG="BkAssignTarget is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 BkTargetName(); 
{
long _nwcc_opt_pos = FilePointSave();
unsigned long _nwcc_opt_commit = NwccCommitCount;
ErrorFlg = 0; MESG = NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int BkOpenParen();
ErrorFlg = BkOpenParen();
MESG="BkOpenParen is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 BkTargetArrayBegin(); 
extern int expr();
ErrorFlg = expr();
MESG="expr is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_32; }
NwccCommit();
 BkExprIndex(); 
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
extern int BkComma();
ErrorFlg = BkComma();
MESG="BkComma is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
extern int expr();
ErrorFlg = expr();
MESG="expr is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_33; }
NwccCommit();
 BkExprIndex(); 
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
extern int BkCloseParen();
ErrorFlg = BkCloseParen();
MESG="BkCloseParen is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_32; }
NwccCommit();
 BkTargetArrayEnd(); 
}
_nwcc_seq_end_32: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_opt_commit) {
NwccTraceBacktrackStep("optional", _nwcc_opt_pos);
FilePointResume(_nwcc_opt_pos);
ErrorFlg = 0; MESG = NULL;
}
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_31; }
extern int BkAssign();
ErrorFlg = BkAssign();
MESG="BkAssign is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_31; }
extern int expr();
ErrorFlg = expr();
MESG="expr is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_31; }
NwccCommit();
 BkAssignEnd(); 
}
_nwcc_seq_end_31: ;
}
NwccDepthLeave();
NwccTraceLeave("assign_stmt");
return ErrorFlg;
}

int if_stmt()
{
NwccDepthEnter();
NwccTraceEnter("if_stmt");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int BkIf();
ErrorFlg = BkIf();
MESG="BkIf is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 BkIfBegin(); 
extern int expr();
ErrorFlg = expr();
MESG="expr is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_34; }
NwccCommit();
 BkIfCond(); 
extern int BkThen();
ErrorFlg = BkThen();
MESG="BkThen is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_34; }
NwccCommit();
 BkIfThen(); 
extern int block();
ErrorFlg = block();
MESG="block is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_34; }
{
long _nwcc_opt_pos = FilePointSave();
unsigned long _nwcc_opt_commit = NwccCommitCount;
ErrorFlg = 0; MESG = NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int BkElse();
ErrorFlg = BkElse();
MESG="BkElse is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 BkIfElse(); 
extern int block();
ErrorFlg = block();
MESG="block is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_35; }
}
_nwcc_seq_end_35: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_opt_commit) {
NwccTraceBacktrackStep("optional", _nwcc_opt_pos);
FilePointResume(_nwcc_opt_pos);
ErrorFlg = 0; MESG = NULL;
}
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_34; }
extern int BkEndIf();
ErrorFlg = BkEndIf();
MESG="BkEndIf is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_34; }
NwccCommit();
 BkIfEnd(); 
}
_nwcc_seq_end_34: ;
}
NwccDepthLeave();
NwccTraceLeave("if_stmt");
return ErrorFlg;
}

int while_stmt()
{
NwccDepthEnter();
NwccTraceEnter("while_stmt");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int BkWhile();
ErrorFlg = BkWhile();
MESG="BkWhile is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 BkWhileBegin(); 
extern int expr();
ErrorFlg = expr();
MESG="expr is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_36; }
NwccCommit();
 BkWhileCond(); 
extern int block();
ErrorFlg = block();
MESG="block is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_36; }
extern int BkWend();
ErrorFlg = BkWend();
MESG="BkWend is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_36; }
NwccCommit();
 BkWhileEnd(); 
}
_nwcc_seq_end_36: ;
}
NwccDepthLeave();
NwccTraceLeave("while_stmt");
return ErrorFlg;
}

int for_stmt()
{
NwccDepthEnter();
NwccTraceEnter("for_stmt");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int BkFor();
ErrorFlg = BkFor();
MESG="BkFor is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 BkForBegin(); 
extern int BkIdentAny();
ErrorFlg = BkIdentAny();
MESG="BkIdentAny is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_37; }
NwccCommit();
 BkForVar(); 
extern int BkAssign();
ErrorFlg = BkAssign();
MESG="BkAssign is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_37; }
extern int expr();
ErrorFlg = expr();
MESG="expr is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_37; }
NwccCommit();
 BkForStart(); 
extern int BkTo();
ErrorFlg = BkTo();
MESG="BkTo is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_37; }
extern int expr();
ErrorFlg = expr();
MESG="expr is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_37; }
NwccCommit();
 BkForLimit(); 
{
long _nwcc_opt_pos = FilePointSave();
unsigned long _nwcc_opt_commit = NwccCommitCount;
ErrorFlg = 0; MESG = NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int BkStep();
ErrorFlg = BkStep();
MESG="BkStep is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
extern int expr();
ErrorFlg = expr();
MESG="expr is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_38; }
NwccCommit();
 BkForStep(); 
}
_nwcc_seq_end_38: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_opt_commit) {
NwccTraceBacktrackStep("optional", _nwcc_opt_pos);
FilePointResume(_nwcc_opt_pos);
ErrorFlg = 0; MESG = NULL;
}
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_37; }
extern int block();
ErrorFlg = block();
MESG="block is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_37; }
{
long _nwcc_opt_pos = FilePointSave();
unsigned long _nwcc_opt_commit = NwccCommitCount;
ErrorFlg = 0; MESG = NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int BkNext();
ErrorFlg = BkNext();
MESG="BkNext is missing ";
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
extern int BkIdentAny();
ErrorFlg = BkIdentAny();
MESG="BkIdentAny is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
}
_nwcc_seq_end_40: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_opt_commit) {
NwccTraceBacktrackStep("optional", _nwcc_opt_pos);
FilePointResume(_nwcc_opt_pos);
ErrorFlg = 0; MESG = NULL;
}
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_39; }
}
_nwcc_seq_end_39: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_opt_commit) {
NwccTraceBacktrackStep("optional", _nwcc_opt_pos);
FilePointResume(_nwcc_opt_pos);
ErrorFlg = 0; MESG = NULL;
}
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_37; }
NwccCommit();
 BkForEnd(); 
}
_nwcc_seq_end_37: ;
}
NwccDepthLeave();
NwccTraceLeave("for_stmt");
return ErrorFlg;
}

int expr()
{
NwccDepthEnter();
NwccTraceEnter("expr");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int cmp_expr();
ErrorFlg = cmp_expr();
MESG="cmp_expr is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
}
_nwcc_seq_end_41: ;
}
NwccDepthLeave();
NwccTraceLeave("expr");
return ErrorFlg;
}

int cmp_expr()
{
NwccDepthEnter();
NwccTraceEnter("cmp_expr");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int add_expr();
ErrorFlg = add_expr();
MESG="add_expr is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 BkLeftSet(); 
{
long _nwcc_opt_pos = FilePointSave();
unsigned long _nwcc_opt_commit = NwccCommitCount;
ErrorFlg = 0; MESG = NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int BkCmpOp();
ErrorFlg = BkCmpOp();
MESG="BkCmpOp is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 BkOpSet(); 
extern int add_expr();
ErrorFlg = add_expr();
MESG="add_expr is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_43; }
NwccCommit();
 BkCombine(); 
}
_nwcc_seq_end_43: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_opt_commit) {
NwccTraceBacktrackStep("optional", _nwcc_opt_pos);
FilePointResume(_nwcc_opt_pos);
ErrorFlg = 0; MESG = NULL;
}
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_42; }
NwccCommit();
 BkLeftRestore(); 
}
_nwcc_seq_end_42: ;
}
NwccDepthLeave();
NwccTraceLeave("cmp_expr");
return ErrorFlg;
}

int add_expr()
{
NwccDepthEnter();
NwccTraceEnter("add_expr");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int mul_expr();
ErrorFlg = mul_expr();
MESG="mul_expr is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 BkLeftSet(); 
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
extern int BkAddOp();
ErrorFlg = BkAddOp();
MESG="BkAddOp is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 BkOpSet(); 
extern int mul_expr();
ErrorFlg = mul_expr();
MESG="mul_expr is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_45; }
NwccCommit();
 BkCombine(); 
}
_nwcc_seq_end_45: ;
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_44; }
NwccCommit();
 BkLeftRestore(); 
}
_nwcc_seq_end_44: ;
}
NwccDepthLeave();
NwccTraceLeave("add_expr");
return ErrorFlg;
}

int mul_expr()
{
NwccDepthEnter();
NwccTraceEnter("mul_expr");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int unary();
ErrorFlg = unary();
MESG="unary is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 BkLeftSet(); 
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
extern int BkMulOp();
ErrorFlg = BkMulOp();
MESG="BkMulOp is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 BkOpSet(); 
extern int unary();
ErrorFlg = unary();
MESG="unary is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_47; }
NwccCommit();
 BkCombine(); 
}
_nwcc_seq_end_47: ;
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_46; }
NwccCommit();
 BkLeftRestore(); 
}
_nwcc_seq_end_46: ;
}
NwccDepthLeave();
NwccTraceLeave("mul_expr");
return ErrorFlg;
}

int unary()
{
NwccDepthEnter();
NwccTraceEnter("unary");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int BkUnaryStart();
ErrorFlg = BkUnaryStart();
MESG="BkUnaryStart is missing ";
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
extern int BkUnaryOp();
ErrorFlg = BkUnaryOp();
MESG="BkUnaryOp is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 BkUnarySet(); 
}
_nwcc_seq_end_49: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_opt_commit) {
NwccTraceBacktrackStep("optional", _nwcc_opt_pos);
FilePointResume(_nwcc_opt_pos);
ErrorFlg = 0; MESG = NULL;
}
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_48; }
extern int primary();
ErrorFlg = primary();
MESG="primary is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_48; }
NwccCommit();
 BkUnaryApply(); 
}
_nwcc_seq_end_48: ;
}
NwccDepthLeave();
NwccTraceLeave("unary");
return ErrorFlg;
}

int primary()
{
NwccDepthEnter();
NwccTraceEnter("primary");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int BkNumber();
ErrorFlg = BkNumber();
MESG="BkNumber is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 BkExprNum(); 
}
_nwcc_seq_end_50: ;
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
extern int BkString();
ErrorFlg = BkString();
MESG="BkString is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 BkExprStr(); 
}
_nwcc_seq_end_51: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
extern int BkRnd();
ErrorFlg = BkRnd();
MESG="BkRnd is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 BkExprRnd(); 
}
_nwcc_seq_end_52: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
extern int BkInkey();
ErrorFlg = BkInkey();
MESG="BkInkey is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 BkExprInkey(); 
}
_nwcc_seq_end_53: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
extern int BkIdentAny();
ErrorFlg = BkIdentAny();
MESG="BkIdentAny is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 BkExprName(); 
{
long _nwcc_opt_pos = FilePointSave();
unsigned long _nwcc_opt_commit = NwccCommitCount;
ErrorFlg = 0; MESG = NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int BkOpenParen();
ErrorFlg = BkOpenParen();
MESG="BkOpenParen is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 BkExprArrayBegin(); 
extern int expr();
ErrorFlg = expr();
MESG="expr is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_55; }
NwccCommit();
 BkExprIndex(); 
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
extern int BkComma();
ErrorFlg = BkComma();
MESG="BkComma is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
extern int expr();
ErrorFlg = expr();
MESG="expr is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_56; }
NwccCommit();
 BkExprIndex(); 
}
_nwcc_seq_end_56: ;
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_55; }
extern int BkCloseParen();
ErrorFlg = BkCloseParen();
MESG="BkCloseParen is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_55; }
NwccCommit();
 BkExprArrayEnd(); 
}
_nwcc_seq_end_55: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_opt_commit) {
NwccTraceBacktrackStep("optional", _nwcc_opt_pos);
FilePointResume(_nwcc_opt_pos);
ErrorFlg = 0; MESG = NULL;
}
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_54; }
NwccCommit();
 BkExprFinishName(); 
}
_nwcc_seq_end_54: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
extern int BkOpenParen();
ErrorFlg = BkOpenParen();
MESG="BkOpenParen is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
extern int expr();
ErrorFlg = expr();
MESG="expr is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_57; }
extern int BkCloseParen();
ErrorFlg = BkCloseParen();
MESG="BkCloseParen is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_57; }
}
_nwcc_seq_end_57: ;
}
}
NwccDepthLeave();
NwccTraceLeave("primary");
return ErrorFlg;
}

static void NwccCoverRegisterAll(void)
{
    NwccCoverRegister("Main");
    NwccCoverRegister("program");
    NwccCoverRegister("statement");
    NwccCoverRegister("rem_stmt");
    NwccCoverRegister("end_stmt");
    NwccCoverRegister("clr_stmt");
    NwccCoverRegister("sleep_stmt");
    NwccCoverRegister("block");
    NwccCoverRegister("dim_stmt");
    NwccCoverRegister("dim_entry");
    NwccCoverRegister("print_stmt");
    NwccCoverRegister("input_stmt");
    NwccCoverRegister("assign_stmt");
    NwccCoverRegister("if_stmt");
    NwccCoverRegister("while_stmt");
    NwccCoverRegister("for_stmt");
    NwccCoverRegister("expr");
    NwccCoverRegister("cmp_expr");
    NwccCoverRegister("add_expr");
    NwccCoverRegister("mul_expr");
    NwccCoverRegister("unary");
    NwccCoverRegister("primary");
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
