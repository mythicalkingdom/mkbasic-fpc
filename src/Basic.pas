{ SPDX-License-Identifier: GPL-3.0-or-later }
unit Basic;
{ A BASIC interpreter modeled on GW-BASIC.  Free Pascal port of Basic.js (see CLAUDE.md).

  GW-BASIC is the reference implementation.  The interpreter is meant to run many concurrent
  sessions (one TBasic per session, each with its own terminal and file adapter) and to run
  programs the user must not be able to read or change (limits and locked mode).

    b := TBasic.Create(term, TDirFiles.Create('/data/users/42'), True);
    b.OneInputLine('PRINT 2+2');          // lines typed by the user
    b.RequestBreak;                       // Ctrl-C from another thread
    b.CloseAllFiles;                      // on disconnect }

{$mode objfpc}{$H+}

interface

uses
  SysUtils, Classes, Math, StrUtils, DateUtils,
  BasicNum, BasicMath, BasicTypes, BasicVars, BasicKeywords, BasicFiles, BasicBinary, BasicTerm;

const
  MaxFiles = 15;
  UnixEpochDelphi = 25569.0;     // 1970-01-01 as a TDateTime

type
  TSaveFormat = (sfAscii, sfBinary);
  TSystemMode = (smExit, smEnd, smDeny);
  TRandomizeMode = (rmAsk, rmClock, rmNone);

  { Limits for running programs you do not fully control.  0 means no limit. }
  TBasicLimits = record
    MaxStackDepth: Integer;      // GOSUB, FOR and WHILE nesting each
    MaxStringLength: Integer;    // longest string (GW-BASIC's own limit is 255)
    MaxStatements: Int64;        // statements one RUN / direct line may execute
    MaxRuntimeMs: Int64;         // milliseconds one RUN / direct line may run (not counting input waits)
    MaxOutputChars: Int64;       // characters sent to the screen by one RUN / direct line
    MaxProgramLines: Integer;    // lines in the program
    MaxArrayElements: Int64;     // elements in all DIMensioned arrays together
    MaxFileBytes: Int64;         // size of one open file
    MaxLineLength: Integer;      // longest line that can be typed or loaded
  end;

  TInternalErrorEvent = procedure(const what: AnsiString) of object;
  { the time behind DATE$, TIME$ and TIMER: milliseconds since 1970 (UTC) }
  TClockFunc = function: Double of object;

  TTokenListArray = array of TTokenList;

  TLexResult = record
    typ: Integer;
    tokenStr, remainStr: AnsiString;
    suffix: Char;
  end;

  TCondEntry = record
    state: Integer;       // 0 run until ELSE, 1 skip until ELSE, 2 skip to end of line, 3 run to end of line
    nestedIf: Integer;
  end;
  TCondArray = array of TCondEntry;

  TGosubEntry = record
    lineIdx, statementIdx: Integer;
    condStack: TCondArray;
  end;

  TForEntry = record
    lineIdx, statementIdx: Integer;
    forVar: TToken;
    toLimit, step: Double;
  end;

  TWhileEntry = record
    expr: TTokenList;
    lineIdx, statementIdx: Integer;
    state: Boolean;
    nested: Integer;
  end;

  TErrState = record
    lineIdx, statementIdx: Integer;
    condStack: TCondArray;
  end;

  TContState = record
    lineIdx, statementIdx: Integer;
  end;

  TDirectReturn = record
    statementIdx: Integer;
    condStack: TCondArray;
  end;

  TPrintEntry = record
    isSep: Boolean;
    sep: TToken;
    expr: TTokenList;
  end;
  TPrintEntryArray = array of TPrintEntry;

  TUsingField = record
    typ: Char;                  // S or N
    leading, trailing: AnsiString;
    len: Integer;               // string field width, -1 for &
    bLen, aLen: Integer;        // digits before and after the decimal point
    bSign, aSign: Char;
    afterDec, useCommas, useStar, useDollar, useExp: Boolean;
  end;
  TUsingArray = array of TUsingField;

  TFieldDef = record
    Key: AnsiString;
    Tok: TToken;
    Offset, Width: Integer;
  end;

  TOpenFile = class
  public
    Num: Integer;
    Mode: Char;                 // I O A R
    Name: AnsiString;
    Dev: AnsiString;            // '', SCRN or LPT
    Data: AnsiString;           // contents of an input or random file
    Pos: Integer;
    Out: AnsiString;            // collected output, written at CLOSE
    Base: AnsiString;           // contents an APPEND file had when it was opened
    Dirty: Boolean;
    RecLen, RecNum: Integer;
    Buf: AnsiString;            // the random file buffer (FIELD / LSET / GET / PUT)
    Fields: array of TFieldDef;
    Col: Integer;
  end;

  TSplitFile = record
    num: TValue;
    rest: TTokenList;
  end;

  TBasic = class
  private
    FTerm: TBasicTerm;
    FFileAdapter: TBasicFiles;
    FOwnsFiles: Boolean;
    FLimits: TBasicLimits;
    FStmtCount: Int64;
    FOutCount: Int64;
    FRunStartedAt: Int64;
    FWaitedMs: Int64;
    FLimitHit: Boolean;
    FInOutput: Boolean;
    FLocked: Boolean;
    FOnInternalError: TInternalErrorEvent;
    FSaveFormat: TSaveFormat;
    FSystemMode: TSystemMode;
    FClock: TClockFunc;
    FHasUtcOffset: Boolean;
    FUtcOffsetMinutes: Integer;
    FInitialSeed: Int64;
    FRandomizeMode: TRandomizeMode;
    FRunStatus: AnsiString;
    FLineError: Boolean;
    FCurrentLine: Integer;
    FStatementIdx: Integer;
    FLineIdx: Integer;
    FStopRun: Boolean;
    FProgram: TProgramLineArray;
    FEmptyLine: TProgramLine;
    FProtectedProgram: Boolean;
    FGosubStack: array of TGosubEntry;
    FForStack: array of TForEntry;
    FCondStack: TCondArray;
    FWhileStack: array of TWhileEntry;
    FDataStatementIdx: Integer;
    FDataLineIdx: Integer;
    FDataBuffer: TValueArray;
    FDataHead: Integer;
    FTrace: Boolean;
    FOnErrorLine: Integer;
    FIgnoreRemainderOfLine: Boolean;
    FDirectJump: Boolean;
    FHaveDirectReturn: Boolean;
    FDirectReturn: TDirectReturn;
    FHaveDirectResume: Boolean;
    FDirectResume: TContState;
    FErr, FErl: Integer;
    FInErrorHandler: Boolean;
    FPendingTrap: Boolean;
    FErrState: TErrState;
    FHaveContState: Boolean;
    FContState: TContState;
    FBreakRequested: Boolean;
    FYieldCount: Integer;
    FKeepCondStack: Boolean;
    FOptionBase: Integer;
    FRndSeed: Int64;
    FVars: array[0..3] of TVarTable;           // string, integer, single, double
    FImpliedType: array[0..25] of Integer;
    FInputNewline: Boolean;
    FWidth: Integer;
    FUfDepth: Integer;
    FLastTypes: AnsiString;
    FLastValueTypes: AnsiString;
    FSuppressSpace: Boolean;
    FAfterFunction: Boolean;
    FFiles: array[1..MaxFiles] of TOpenFile;
    FPrinter: TOpenFile;
    FKeyBuffer: AnsiString;
    FCommonVars: TTokenList;
  public
    constructor Create(ATerm: TBasicTerm; AFiles: TBasicFiles; AOwnsFiles: Boolean);
    destructor Destroy; override;

    property Limits: TBasicLimits read FLimits write FLimits;
    { locked: the session only runs a program the host loaded (no direct mode, no LIST/NEW/LOAD/...) }
    property Locked: Boolean read FLocked write FLocked;
    property OnInternalError: TInternalErrorEvent read FOnInternalError write FOnInternalError;
    property SaveFormat: TSaveFormat read FSaveFormat write FSaveFormat;
    property SystemMode: TSystemMode read FSystemMode write FSystemMode;
    property RandomizeMode: TRandomizeMode read FRandomizeMode write FRandomizeMode;
    { after INPUT / LINE INPUT the interpreter prints CR LF itself (terminals that do not echo it) }
    property InputNewline: Boolean read FInputNewline write FInputNewline;
    property RunStatus: AnsiString read FRunStatus;
    property Terminal: TBasicTerm read FTerm;

    procedure SetSeed(seed: Int64);
    procedure SetClock(AClock: TClockFunc);
    procedure SetUtcOffset(minutes: Integer);
    procedure ClearUtcOffset;
    { the program as lines of text (for the host) }
    function ProgramLineCount: Integer;

{$I basic_decl.inc}
  end;

implementation

procedure SplitLines(const text: AnsiString; lines: TStringList); forward;
function ParseJsNumberSigned(const s: AnsiString; out v: Double): Boolean; forward;

constructor TBasic.Create(ATerm: TBasicTerm; AFiles: TBasicFiles; AOwnsFiles: Boolean);
var
  i: Integer;
begin
  inherited Create;
  FTerm := ATerm;
  FFileAdapter := AFiles;
  FOwnsFiles := AOwnsFiles;
  FLimits.MaxStackDepth := 10000;
  FLimits.MaxStringLength := 255;
  FLimits.MaxStatements := 0;
  FLimits.MaxRuntimeMs := 0;
  FLimits.MaxOutputChars := 0;
  FLimits.MaxProgramLines := 0;
  FLimits.MaxArrayElements := 0;
  FLimits.MaxFileBytes := 16777216;
  FLimits.MaxLineLength := 1024;
  FSaveFormat := sfAscii;
  FSystemMode := smExit;
  FRandomizeMode := rmAsk;
  FInitialSeed := RND_INITIAL_SEED;
  FRndSeed := FInitialSeed;
  FRunStatus := 'end';
  FStatementIdx := 0;
  FLineIdx := 0;
  FDataStatementIdx := 1;
  FWidth := 80;
  for i := 0 to 3 do
    FVars[i] := TVarTable.Create;
  for i := 0 to 25 do
    FImpliedType[i] := ttVariableSP;
  FInputNewline := not ATerm.EchoesInputNewline;
  FEmptyLine.number := -1;
  if FFileAdapter = nil then
  begin
    FFileAdapter := TDenyFiles.Create;
    FOwnsFiles := True;
  end;
end;

destructor TBasic.Destroy;
var
  i: Integer;
begin
  for i := 1 to MaxFiles do
    FFiles[i].Free;
  FPrinter.Free;
  for i := 0 to 3 do
    FVars[i].Free;
  if FOwnsFiles then
    FFileAdapter.Free;
  inherited Destroy;
end;

procedure TBasic.SetSeed(seed: Int64);
begin
  FInitialSeed := Abs(seed) mod RND_PERIOD;
  FRndSeed := FInitialSeed;
end;

procedure TBasic.SetClock(AClock: TClockFunc);
begin
  FClock := AClock;
end;

procedure TBasic.SetUtcOffset(minutes: Integer);
begin
  FHasUtcOffset := True;
  FUtcOffsetMinutes := minutes;
end;

procedure TBasic.ClearUtcOffset;
begin
  FHasUtcOffset := False;
end;

function TBasic.ProgramLineCount: Integer;
begin
  Result := Length(FProgram);
end;

{$I basic_core.inc}
{$I basic_num.inc}
{$I basic_lex.inc}
{$I basic_eval.inc}
{$I basic_run.inc}
{$I basic_stmt.inc}
{$I basic_file.inc}

end.
