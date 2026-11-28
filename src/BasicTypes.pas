{ SPDX-License-Identifier: GPL-3.0-or-later }
unit BasicTypes;
{ Tokens, values and small helpers shared by the interpreter.  Port of the top of Basic.js.
  Numeric token ids are GW-BASIC's own and must not be renumbered (see CLAUDE.md). }

{$mode objfpc}{$H+}

interface

uses SysUtils, BasicNum;

const
  { lexical classes (tokenType in Basic.js) }
  ttNone = 0;
  ttAlpha = 1;
  ttKeyword = 2;
  ttVariable = 3;
  ttStringLiteral = 4;
  ttNumericLiteral = 5;
  ttSeparator = 6;
  ttOperator = 7;
  ttArgSeparator = 8;
  ttVariableString = 9;
  ttVariableInteger = 10;
  ttVariableSP = 11;
  ttVariableDP = 12;
  ttVariableImplied = 13;
  ttUserFunctionString = 14;
  ttUserFunctionInteger = 15;
  ttUserFunctionSP = 16;
  ttUserFunctionDP = 17;
  ttUserFunctionImplied = 18;
  ttOpenParen = 19;
  ttCloseParen = 20;
  ttOpenBracket = 21;
  ttCloseBracket = 22;
  ttLineNumber = 23;
  ttImpliedLet = 24;
  ttFunctionArgEnd = 25;
  ttUnaryMinus = 26;
  ttOperNE = 27;
  ttOperGE = 28;
  ttOperLE = 29;
  ttUserFunctionArg = 30;
  ttFileHash = 31;

  { error numbers used often }
  errSyntax = 2;
  errReturnWithoutGosub = 3;
  errOutOfData = 4;
  errIllegalCall = 5;
  errOverflow = 6;
  errOutOfMemory = 7;
  errUndefinedLine = 8;
  errSubscript = 9;
  errDivZero = 11;
  errIllegalDirect = 12;
  errTypeMismatch = 13;
  errStringTooLong = 15;
  errUndefinedFunction = 18;
  errInternal = 51;
  errPermissionDenied = 70;

  RND_STEP = 4455680;
  RND_PERIOD = 16777216;
  RND_MULTIPLIER = 214013;
  RND_INCREMENT = 2531011;
  RND_INITIAL_SEED = 5228370;

type
  { a token is a plain record: copies are cheap and nothing has to be freed.  Dynamic arrays
    (dims) are shared between copies, so use CloneList before changing a token in place. }
  TToken = record
    tok: Integer;          // token / lexical class
    sarg: AnsiString;      // text of names, strings, remarks
    narg: Double;          // numeric argument: constant value, line number, argument number
    hasDims: Boolean;      // a variable or function followed by (...)
    dims: array of TToken;
    unquoted: Boolean;     // unquoted DATA item
    dbl, sng: Boolean;     // numeric constant with # / ! suffix (or D exponent)
    radix: Char;           // 'H' or 'O' for &H / &O constants, else #0
    { annotations of the type pass }
    rt: Char;              // result type of an operator or function: i s d t
    at: Char;              // type of the first argument of a function; DEF FN parameter type
    lt: Char;              // type of a numeric constant
    lv: Double;            // value of a numeric constant
    tabArg: Double;        // TAB(n) argument handed to the output
  end;
  TTokenList = array of TToken;
  TStmt = TTokenList;
  TStmtArray = array of TStmt;

  { one stored program line: stmts[0] holds the line number token, stmts[1..] the statements }
  TProgramLine = record
    number: Integer;
    stmts: TStmtArray;
  end;
  TProgramLineArray = array of TProgramLine;

  { what an expression yields: a number, a string, or (in a PRINT list) a separator or TAB;
    vkMark is the function argument marker used inside the evaluator }
  TValueKind = (vkNum, vkStr, vkSep, vkTab, vkMark);

  TValue = record
    Kind: TValueKind;
    N: Double;             // number; the column of TAB(n)
    S: AnsiString;         // string; the separator character of vkSep
  end;
  TValueArray = array of TValue;

function NumV(x: Double): TValue;
function StrV(const s: AnsiString): TValue;

function NewToken(aTok: Integer): TToken;
{ deep copies }
function CloneToken(const t: TToken): TToken;
function CloneList(const src: TTokenList): TTokenList;

{ ---- token classification (Basic.js isToken...) ---- }
function IsTokenUserFunction(t: Integer): Boolean;
function IsTokenVariable(t: Integer): Boolean;
function IsTokenOperator(t: Integer): Boolean;
function IsTokenArgSeparator(t: Integer): Boolean;
function IsTokenOpen(t: Integer): Boolean;
function IsTokenClose(t: Integer): Boolean;
function IsTokenFunctionNoArgs(t: Integer): Boolean;
function IsTokenFunction(t: Integer): Boolean;
function IsTokenLiteral(t: Integer): Boolean;

{ operator precedence (operatorTokens); returns false if t has none }
function OperatorInfo(t: Integer; out prec: Double; out rightAssoc: Boolean): Boolean;

{ the larger of two numeric types ('i' < 's' < 'd'); strings count as single }
function MxType(a, b: Char): Char;

{ GW-BASIC error text for an error number ('' if unknown) }
function ErrorText(code: Integer): AnsiString;

{ character classes of the tokenizer }
function IsLetterCh(c: Char): Boolean;
function IsDigitCh(c: Char): Boolean;
function IsNameCh(c: Char): Boolean;
function IsHexDigitCh(c: Char): Boolean;

implementation

function NewToken(aTok: Integer): TToken;
begin
  Result := Default(TToken);
  Result.tok := aTok;
end;

function CloneToken(const t: TToken): TToken;
begin
  Result := t;
  Result.dims := CloneList(t.dims);
end;

function CloneList(const src: TTokenList): TTokenList;
var
  i: Integer;
begin
  SetLength(Result, Length(src));
  for i := 0 to High(src) do
    Result[i] := CloneToken(src[i]);
end;

function NumV(x: Double): TValue;
begin
  Result.Kind := vkNum;
  Result.N := x;
  Result.S := '';
end;

function StrV(const s: AnsiString): TValue;
begin
  Result.Kind := vkStr;
  Result.N := 0;
  Result.S := s;
end;

function IsTokenUserFunction(t: Integer): Boolean;
begin
  Result := (t >= ttUserFunctionString) and (t <= ttUserFunctionImplied);
end;

function IsTokenVariable(t: Integer): Boolean;
begin
  Result := (t = ttVariableString) or (t = ttVariableInteger) or (t = ttVariableSP) or
    (t = ttVariableDP) or (t = ttVariableImplied);
end;

function IsTokenOperator(t: Integer): Boolean;
begin
  case t of
    26, 27, 28, 29, 211, 230..244: Result := True;
  else
    Result := False;
  end;
end;

function IsTokenArgSeparator(t: Integer): Boolean;
begin
  Result := t = ttArgSeparator;
end;

function IsTokenOpen(t: Integer): Boolean;
begin
  Result := (t = ttOpenParen) or (t = ttOpenBracket);
end;

function IsTokenClose(t: Integer): Boolean;
begin
  Result := (t = ttCloseParen) or (t = ttCloseBracket);
end;

function IsTokenFunctionNoArgs(t: Integer): Boolean;
begin
  case t of
    $FE94, $FE8D, $FE8E, 212, 213, 219, 222: Result := True;   // TIMER DATE$ TIME$ ERL ERR CSRLIN INKEY$
  else
    Result := False;
  end;
end;

function IsTokenFunction(t: Integer): Boolean;
begin
  case t of
    206, 210, 214, 216,
    $FF81..$FF8F, $FF91, $FF98, $FF9B..$FF9F, $FFA3..$FFA7,
    $FD81..$FD86,
    $FF92..$FF96, $FF99, $FF9A: Result := True;
  else
    Result := False;
  end;
  { note: $FF90 (INP) and $FF97 (PEEK) are deliberately not functions here }
end;

function IsTokenLiteral(t: Integer): Boolean;
begin
  Result := (t = ttNumericLiteral) or (t = ttStringLiteral);
end;

function OperatorInfo(t: Integer; out prec: Double; out rightAssoc: Boolean): Boolean;
begin
  Result := True;
  rightAssoc := False;
  case t of
    26: begin prec := 11.5; rightAssoc := True; end;
    19, 20: prec := 13;
    237: begin prec := 12; rightAssoc := True; end;
    235, 236: prec := 11;
    244: prec := 10;
    243: prec := 9;
    233, 234: prec := 8;
    27, 28, 29, 230, 231, 232: prec := 7;
    211: prec := 6;
    238: prec := 5;
    239: prec := 4;
    240: prec := 3;
    241: prec := 2;
    242: prec := 1;
  else
    Result := False;
    prec := 0;
  end;
end;

function MxType(a, b: Char): Char;
begin
  if (a = 'd') or (b = 'd') then
    Result := 'd'
  else if (a = 's') or (b = 's') or (a = 't') or (b = 't') then
    Result := 's'
  else
    Result := 'i';
end;

function ErrorText(code: Integer): AnsiString;
begin
  case code of
    1: Result := 'NEXT without FOR';
    2: Result := 'Syntax error';
    3: Result := 'RETURN without GOSUB';
    4: Result := 'Out of DATA';
    5: Result := 'Illegal function call';
    6: Result := 'Overflow';
    7: Result := 'Out of memory';
    8: Result := 'Undefined line number';
    9: Result := 'Subscript out of range';
    10: Result := 'Duplicate Definition';
    11: Result := 'Division by zero';
    12: Result := 'Illegal direct';
    13: Result := 'Type mismatch';
    14: Result := 'Out of string space';
    15: Result := 'String too long';
    16: Result := 'String formula too complex';
    17: Result := 'Can''t continue';
    18: Result := 'Undefined user function';
    19: Result := 'No RESUME';
    20: Result := 'RESUME without error';
    22: Result := 'Missing operand';
    23: Result := 'Line buffer overflow';
    24: Result := 'Device Timeout';
    25: Result := 'Device Fault';
    26: Result := 'FOR Without NEXT';
    27: Result := 'Out of Paper';
    29: Result := 'WHILE without WEND';
    30: Result := 'WEND without WHILE';
    50: Result := 'FIELD overflow';
    51: Result := 'Internal error';
    52: Result := 'Bad file number';
    53: Result := 'File not found';
    54: Result := 'Bad file mode';
    55: Result := 'File already open';
    57: Result := 'Device I/O Error';
    58: Result := 'File already exists';
    61: Result := 'Disk full';
    62: Result := 'Input past end';
    63: Result := 'Bad record number';
    64: Result := 'Bad file name';
    66: Result := 'Direct statement in file';
    67: Result := 'Too many files';
    68: Result := 'Device Unavailable';
    70: Result := 'Permission denied';
    71: Result := 'Disk not Ready';
    72: Result := 'Disk media error';
    74: Result := 'Rename across disks';
    75: Result := 'Path/File access error';
    76: Result := 'Path not found';
  else
    Result := '';
  end;
end;

function IsLetterCh(c: Char): Boolean;
begin
  Result := c in ['A'..'Z', 'a'..'z'];
end;

function IsDigitCh(c: Char): Boolean;
begin
  Result := c in ['0'..'9'];
end;

function IsNameCh(c: Char): Boolean;
begin
  Result := IsDigitCh(c) or IsLetterCh(c) or (c = '.');
end;

function IsHexDigitCh(c: Char): Boolean;
begin
  Result := c in ['0'..'9', 'A'..'F', 'a'..'f'];
end;

end.
