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
extern int unit();
extern int word_definition();
extern int declaration();
extern int expression();
extern int token();
extern int simple_token();
extern int word_name();
extern int if_statement();
extern int begin_block();
extern int do_loop();
extern int arithmetic_expression();
extern int logic_or();
extern int logic_and();
extern int comparison();
extern int additive();
extern int term();
extern int unary();
extern int primary();

/*
 * tiny-forth.n - tiny-forth インタプリタ (nwcc example)
 *
 * nwcc の EBNF 規則から再帰下降パーサを生成し、tf_runtime.c の
 * 解釈実行ルーチンを呼び出します。各 </ ... /> アクションは
 * 実行ノード (AST) を組み立て、TfMain がツリー走査で実行します。
 *
 *   ./tiny-forth            # REPL (標準入力から対話的に実行)
 *   ./tiny-forth x.4th      # ファイルを実行
 */
int program(void);
int word_definition(void);
int declaration(void);
int token(void);
#include "tf_runtime.h"

const char* InputSuffix="4th";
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
 TfMain(); 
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
extern int unit();
ErrorFlg = unit();
MESG="unit is missing ";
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
NwccTraceLeave("program");
return ErrorFlg;
}

int unit()
{
NwccDepthEnter();
NwccTraceEnter("unit");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int TfPeek();
ErrorFlg = TfPeek();
MESG="TfPeek is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 TfUnit(); 
}
_nwcc_seq_end_3: ;
}
NwccDepthLeave();
NwccTraceLeave("unit");
return ErrorFlg;
}

int word_definition()
{
NwccDepthEnter();
NwccTraceEnter("word_definition");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int TfColon();
ErrorFlg = TfColon();
MESG="TfColon is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
extern int word_name();
ErrorFlg = word_name();
MESG="word_name is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_4; }
NwccCommit();
 TfBeginWord(); 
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
extern int token();
ErrorFlg = token();
MESG="token is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
}
_nwcc_seq_end_5: ;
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_4; }
extern int TfSemi();
ErrorFlg = TfSemi();
MESG="TfSemi is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_4; }
NwccCommit();
 TfEndWord(); 
}
_nwcc_seq_end_4: ;
}
NwccDepthLeave();
NwccTraceLeave("word_definition");
return ErrorFlg;
}

int declaration()
{
NwccDepthEnter();
NwccTraceEnter("declaration");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int TfVariable();
ErrorFlg = TfVariable();
MESG="TfVariable is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
extern int word_name();
ErrorFlg = word_name();
MESG="word_name is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_6; }
NwccCommit();
 TfVarNode(); 
}
_nwcc_seq_end_6: ;
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
extern int TfConstant();
ErrorFlg = TfConstant();
MESG="TfConstant is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
extern int word_name();
ErrorFlg = word_name();
MESG="word_name is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_7; }
NwccCommit();
 TfConstNode(); 
}
_nwcc_seq_end_7: ;
}
}
NwccDepthLeave();
NwccTraceLeave("declaration");
return ErrorFlg;
}

int expression()
{
NwccDepthEnter();
NwccTraceEnter("expression");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int TfLBracket();
ErrorFlg = TfLBracket();
MESG="TfLBracket is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 
extern int arithmetic_expression();
ErrorFlg = arithmetic_expression();
MESG="arithmetic_expression is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_8; }
extern int TfRBracket();
ErrorFlg = TfRBracket();
MESG="TfRBracket is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_8; }
NwccCommit();
 TfExprEnd(); 
}
_nwcc_seq_end_8: ;
}
NwccDepthLeave();
NwccTraceLeave("expression");
return ErrorFlg;
}

int token()
{
NwccDepthEnter();
NwccTraceEnter("token");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int expression();
ErrorFlg = expression();
MESG="expression is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
}
_nwcc_seq_end_9: ;
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
extern int if_statement();
ErrorFlg = if_statement();
MESG="if_statement is missing ";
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
extern int begin_block();
ErrorFlg = begin_block();
MESG="begin_block is missing ";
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
extern int do_loop();
ErrorFlg = do_loop();
MESG="do_loop is missing ";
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
extern int simple_token();
ErrorFlg = simple_token();
MESG="simple_token is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
}
_nwcc_seq_end_13: ;
}
}
NwccDepthLeave();
NwccTraceLeave("token");
return ErrorFlg;
}

int simple_token()
{
NwccDepthEnter();
NwccTraceEnter("simple_token");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int TfNotTerminator();
ErrorFlg = TfNotTerminator();
MESG="TfNotTerminator is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 TfWordNode(); 
}
_nwcc_seq_end_14: ;
}
NwccDepthLeave();
NwccTraceLeave("simple_token");
return ErrorFlg;
}

int word_name()
{
NwccDepthEnter();
NwccTraceEnter("word_name");
NwccCommit();
 ReadWordName(); 
ErrorFlg = 0;
MESG=NULL;
NwccDepthLeave();
NwccTraceLeave("word_name");
return ErrorFlg;
}

int if_statement()
{
NwccDepthEnter();
NwccTraceEnter("if_statement");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int TfIf();
ErrorFlg = TfIf();
MESG="TfIf is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 TfIfBegin(); 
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
extern int token();
ErrorFlg = token();
MESG="token is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
}
_nwcc_seq_end_16: ;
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_15; }
{
long _nwcc_opt_pos = FilePointSave();
unsigned long _nwcc_opt_commit = NwccCommitCount;
ErrorFlg = 0; MESG = NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int TfElse();
ErrorFlg = TfElse();
MESG="TfElse is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 TfIfElse(); 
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
extern int token();
ErrorFlg = token();
MESG="token is missing ";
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_17; }
}
_nwcc_seq_end_17: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_opt_commit) {
NwccTraceBacktrackStep("optional", _nwcc_opt_pos);
FilePointResume(_nwcc_opt_pos);
ErrorFlg = 0; MESG = NULL;
}
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_15; }
extern int TfFi();
ErrorFlg = TfFi();
MESG="TfFi is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_15; }
NwccCommit();
 TfIfEnd(); 
}
_nwcc_seq_end_15: ;
}
NwccDepthLeave();
NwccTraceLeave("if_statement");
return ErrorFlg;
}

int begin_block()
{
NwccDepthEnter();
NwccTraceEnter("begin_block");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int TfBegin();
ErrorFlg = TfBegin();
MESG="TfBegin is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 TfBeginBegin(); 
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
extern int token();
ErrorFlg = token();
MESG="token is missing ";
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_19; }
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int TfAgain();
ErrorFlg = TfAgain();
MESG="TfAgain is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 TfBeginEnd(0); 
}
_nwcc_seq_end_21: ;
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
extern int TfUntil();
ErrorFlg = TfUntil();
MESG="TfUntil is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 TfBeginEnd(1); 
}
_nwcc_seq_end_22: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
extern int TfWhile();
ErrorFlg = TfWhile();
MESG="TfWhile is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 TfBeginWhile(); 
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
extern int token();
ErrorFlg = token();
MESG="token is missing ";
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_23; }
extern int TfRepeat();
ErrorFlg = TfRepeat();
MESG="TfRepeat is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_23; }
NwccCommit();
 TfBeginEnd(2); 
}
_nwcc_seq_end_23: ;
}
}
if (ErrorFlg) {
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_19; }
}
_nwcc_seq_end_19: ;
}
NwccDepthLeave();
NwccTraceLeave("begin_block");
return ErrorFlg;
}

int do_loop()
{
NwccDepthEnter();
NwccTraceEnter("do_loop");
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
extern int TfDo();
ErrorFlg = TfDo();
MESG="TfDo is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
}
_nwcc_seq_end_26: ;
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
extern int TfQDo();
ErrorFlg = TfQDo();
MESG="TfQDo is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
}
_nwcc_seq_end_27: ;
}
}
if (ErrorFlg) {
}
if(!ErrorFlg){
NwccCommit();
 TfDoBegin(); 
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
extern int token();
ErrorFlg = token();
MESG="token is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
}
_nwcc_seq_end_28: ;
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
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int TfLoop();
ErrorFlg = TfLoop();
MESG="TfLoop is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 TfDoEnd(); 
}
_nwcc_seq_end_29: ;
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
extern int TfPlusLoop();
ErrorFlg = TfPlusLoop();
MESG="TfPlusLoop is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 TfDoEnd(); 
}
_nwcc_seq_end_30: ;
}
}
if (ErrorFlg) {
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_25; }
}
_nwcc_seq_end_25: ;
}
NwccDepthLeave();
NwccTraceLeave("do_loop");
return ErrorFlg;
}

int arithmetic_expression()
{
NwccDepthEnter();
NwccTraceEnter("arithmetic_expression");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int logic_or();
ErrorFlg = logic_or();
MESG="logic_or is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
}
_nwcc_seq_end_31: ;
}
NwccDepthLeave();
NwccTraceLeave("arithmetic_expression");
return ErrorFlg;
}

int logic_or()
{
NwccDepthEnter();
NwccTraceEnter("logic_or");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int logic_and();
ErrorFlg = logic_and();
MESG="logic_and is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 TfLeftSet(); 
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
extern int TfOr();
ErrorFlg = TfOr();
MESG="TfOr is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 TfOpSet(); 
extern int logic_and();
ErrorFlg = logic_and();
MESG="logic_and is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_33; }
NwccCommit();
 TfCombine(); 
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
NwccCommit();
 TfLeftRestore(); 
}
_nwcc_seq_end_32: ;
}
NwccDepthLeave();
NwccTraceLeave("logic_or");
return ErrorFlg;
}

int logic_and()
{
NwccDepthEnter();
NwccTraceEnter("logic_and");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int comparison();
ErrorFlg = comparison();
MESG="comparison is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 TfLeftSet(); 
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
extern int TfAnd();
ErrorFlg = TfAnd();
MESG="TfAnd is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 TfOpSet(); 
extern int comparison();
ErrorFlg = comparison();
MESG="comparison is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_35; }
NwccCommit();
 TfCombine(); 
}
_nwcc_seq_end_35: ;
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_34; }
NwccCommit();
 TfLeftRestore(); 
}
_nwcc_seq_end_34: ;
}
NwccDepthLeave();
NwccTraceLeave("logic_and");
return ErrorFlg;
}

int comparison()
{
NwccDepthEnter();
NwccTraceEnter("comparison");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int additive();
ErrorFlg = additive();
MESG="additive is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 TfLeftSet(); 
{
long _nwcc_opt_pos = FilePointSave();
unsigned long _nwcc_opt_commit = NwccCommitCount;
ErrorFlg = 0; MESG = NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int TfCmpOp();
ErrorFlg = TfCmpOp();
MESG="TfCmpOp is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 TfOpSet(); 
extern int additive();
ErrorFlg = additive();
MESG="additive is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_37; }
NwccCommit();
 TfCombine(); 
}
_nwcc_seq_end_37: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_opt_commit) {
NwccTraceBacktrackStep("optional", _nwcc_opt_pos);
FilePointResume(_nwcc_opt_pos);
ErrorFlg = 0; MESG = NULL;
}
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_36; }
NwccCommit();
 TfLeftRestore(); 
}
_nwcc_seq_end_36: ;
}
NwccDepthLeave();
NwccTraceLeave("comparison");
return ErrorFlg;
}

int additive()
{
NwccDepthEnter();
NwccTraceEnter("additive");
ErrorFlg = 0;
MESG=NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int term();
ErrorFlg = term();
MESG="term is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 TfLeftSet(); 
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
extern int TfAddOp();
ErrorFlg = TfAddOp();
MESG="TfAddOp is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 TfOpSet(); 
extern int term();
ErrorFlg = term();
MESG="term is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_39; }
NwccCommit();
 TfCombine(); 
}
_nwcc_seq_end_39: ;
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_38; }
NwccCommit();
 TfLeftRestore(); 
}
_nwcc_seq_end_38: ;
}
NwccDepthLeave();
NwccTraceLeave("additive");
return ErrorFlg;
}

int term()
{
NwccDepthEnter();
NwccTraceEnter("term");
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
 TfLeftSet(); 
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
extern int TfMulOp();
ErrorFlg = TfMulOp();
MESG="TfMulOp is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 TfOpSet(); 
extern int unary();
ErrorFlg = unary();
MESG="unary is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_41; }
NwccCommit();
 TfCombine(); 
}
_nwcc_seq_end_41: ;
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
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_40; }
NwccCommit();
 TfLeftRestore(); 
}
_nwcc_seq_end_40: ;
}
NwccDepthLeave();
NwccTraceLeave("term");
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
{
long _nwcc_opt_pos = FilePointSave();
unsigned long _nwcc_opt_commit = NwccCommitCount;
ErrorFlg = 0; MESG = NULL;
{
long _nwcc_alt_pos = FilePointSave();
unsigned long _nwcc_alt_commit = NwccCommitCount;
ErrorFlg=0; MESG=NULL;
extern int TfUnaryOp();
ErrorFlg = TfUnaryOp();
MESG="TfUnaryOp is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 TfExprUnarySet(); 
}
_nwcc_seq_end_43: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_opt_commit) {
NwccTraceBacktrackStep("optional", _nwcc_opt_pos);
FilePointResume(_nwcc_opt_pos);
ErrorFlg = 0; MESG = NULL;
}
}
if(!ErrorFlg){
extern int primary();
ErrorFlg = primary();
MESG="primary is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_42; }
NwccCommit();
 TfExprUnaryApply(); 
}
_nwcc_seq_end_42: ;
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
extern int TfNumber();
ErrorFlg = TfNumber();
MESG="TfNumber is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 TfExprNum(); 
}
_nwcc_seq_end_44: ;
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
extern int TfIdent();
ErrorFlg = TfIdent();
MESG="TfIdent is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
NwccCommit();
 TfExprVar(); 
}
_nwcc_seq_end_45: ;
}
if (ErrorFlg && NwccCommitCount == _nwcc_alt_commit) {
NwccTraceBacktrackStep("alt", _nwcc_alt_pos);
FilePointResume(_nwcc_alt_pos);
ErrorFlg=0; MESG=NULL;
extern int TfLParen();
ErrorFlg = TfLParen();
MESG="TfLParen is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if(!ErrorFlg){
extern int arithmetic_expression();
ErrorFlg = arithmetic_expression();
MESG="arithmetic_expression is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_46; }
extern int TfRParen();
ErrorFlg = TfRParen();
MESG="TfRParen is missing ";
if (ErrorFlg) {
NwccNoteError(MESG);
}
if (ErrorFlg) { NwccNoteError(MESG); goto _nwcc_seq_end_46; }
}
_nwcc_seq_end_46: ;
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
    NwccCoverRegister("unit");
    NwccCoverRegister("word_definition");
    NwccCoverRegister("declaration");
    NwccCoverRegister("expression");
    NwccCoverRegister("token");
    NwccCoverRegister("simple_token");
    NwccCoverRegister("word_name");
    NwccCoverRegister("if_statement");
    NwccCoverRegister("begin_block");
    NwccCoverRegister("do_loop");
    NwccCoverRegister("arithmetic_expression");
    NwccCoverRegister("logic_or");
    NwccCoverRegister("logic_and");
    NwccCoverRegister("comparison");
    NwccCoverRegister("additive");
    NwccCoverRegister("term");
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
