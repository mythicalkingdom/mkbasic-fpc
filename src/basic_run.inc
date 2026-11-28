{ SPDX-License-Identifier: GPL-3.0-or-later }
{ basic_run.inc - the program store, the run loop, control flow, LIST, RENUM.  Part of unit Basic. }

{ ---------------------------------------------------------------- the program }

function TBasic.FindLine(tLine: Integer): Integer;
var
  low, high, mid: Integer;
begin
  low := 0;
  high := Length(FProgram);
  if high = 0 then
  begin
    Result := -1;
    Exit;
  end;
  while low < high do
  begin
    mid := (low + high) shr 1;
    if FProgram[mid].number < tLine then
      low := mid + 1
    else
      high := mid;
  end;
  if (low < Length(FProgram)) and (FProgram[low].number = tLine) then
    Result := low
  else
    Result := -1;
end;

function TBasic.FindLineOrLower(tLine: Integer): Integer;
var
  low, high, mid: Integer;
begin
  low := 0;
  high := Length(FProgram);
  while low < high do
  begin
    mid := (low + high) shr 1;
    if FProgram[mid].number < tLine then
      low := mid + 1
    else
      high := mid;
  end;
  Result := low;
end;

procedure TBasic.DeleteLine(num: Integer);
var
  i: Integer;
begin
  FHaveContState := False;
  i := FindLine(num);
  if i >= 0 then
    Delete(FProgram, i, 1);
end;

procedure TBasic.DeleteLines(lo, hi: Integer);
var
  st, en: Integer;
begin
  st := FindLineOrLower(lo);
  en := FindLineOrLower(hi);
  if en < Length(FProgram) then
    if FProgram[en].number = hi then
      Inc(en);
  if (en - st) > 0 then
    Delete(FProgram, st, en - st);
end;

procedure TBasic.AddLine(const pLine: TProgramLine);
var
  low: Integer;
begin
  FHaveContState := False;
  if (FLimits.MaxProgramLines > 0) and (Length(FProgram) >= FLimits.MaxProgramLines) and
     (FindLine(pLine.number) < 0) then
  begin
    FCurrentLine := -1;
    ReportError('Out of memory', 7);
    Exit;
  end;
  low := FindLineOrLower(pLine.number);
  if (low < Length(FProgram)) and (FProgram[low].number = pLine.number) then
    FProgram[low] := pLine
  else
    Insert(pLine, FProgram, low);
end;

{ ---------------------------------------------------------------- control flow }

{ Jump to a program line.  lineIdx always holds a real line index while a program runs (-1 only
  for a direct-mode line), so the target is set as is and ignoreRemainderOfLine makes the
  current line stop at once. }
procedure TBasic.CmdGoto(tLine: Integer);
var
  fromDirect: Boolean;
  idx: Integer;
begin
  fromDirect := FLineIdx = -1;
  idx := FindLine(tLine);
  if idx < 0 then
    ReportError('Undefined line number', 8)
  else
  begin
    if fromDirect then
      FDirectJump := True;      // RunDirectLine starts the program at lineIdx
    FLineIdx := idx;
    FStatementIdx := 1;
    SetLength(FCondStack, 0);
    FIgnoreRemainderOfLine := True;
  end;
end;

procedure TBasic.CmdGosub(tLine: Integer);
var
  fromDirect: Boolean;
  idx: Integer;
  e: TGosubEntry;
begin
  fromDirect := FLineIdx = -1;
  idx := FindLine(tLine);
  if idx < 0 then
    ReportError('Undefined line number', 8)
  else if (FLimits.MaxStackDepth > 0) and (Length(FGosubStack) >= FLimits.MaxStackDepth) then
    ReportError('Out of memory', 7)
  else
  begin
    e.lineIdx := FLineIdx;
    e.statementIdx := FStatementIdx;
    e.condStack := FCondStack;
    SetLength(FGosubStack, Length(FGosubStack) + 1);
    FGosubStack[High(FGosubStack)] := e;
    if fromDirect then
      FDirectJump := True;
    FLineIdx := idx;
    FStatementIdx := 1;
    SetLength(FCondStack, 0);
    FIgnoreRemainderOfLine := True;
  end;
end;

function IsTruthy(const v: TValue): Boolean;
begin
  case v.Kind of
    vkNum: Result := (v.N <> 0) and (not IsNan(v.N));
    vkStr: Result := Length(v.S) > 0;
  else
    Result := False;
  end;
end;

{ ---------------------------------------------------------------- running a line }

procedure TBasic.RunCurrentLine(const cLine: TProgramLine; valid: Boolean);
var
  tl: TStmt;
  st: Integer;
  tk: Integer;
begin
  if not valid then
    Exit;                       // empty line
  FCurrentLine := cLine.number;
  if FTrace then
    OutputString('[' + IntToStr(FCurrentLine) + '] ');
  { process the whole line }
  while (not FStopRun) and (FStatementIdx < Length(cLine.stmts)) and (not FIgnoreRemainderOfLine) do
  begin
    if (FLimits.MaxStatements > 0) then
    begin
      Inc(FStmtCount);
      if FStmtCount > FLimits.MaxStatements then
      begin
        StopForLimit('Statement limit exceeded');
        Break;
      end;
    end;
    tl := cLine.stmts[FStatementIdx];
    if Length(tl) = 0 then
      tk := -1
    else
      tk := tl[0].tok;
    if (Length(FWhileStack) > 0) and (not FWhileStack[High(FWhileStack)].state) then
    begin
      { skipping the body of a WHILE whose condition was false }
      case tk of
        177: Inc(FWhileStack[High(FWhileStack)].nested);
        178:
          if FWhileStack[High(FWhileStack)].nested > 0 then
            Dec(FWhileStack[High(FWhileStack)].nested)
          else
            SetLength(FWhileStack, Length(FWhileStack) - 1);
      end;
    end
    else if Length(FCondStack) > 0 then
    begin
      st := FCondStack[High(FCondStack)].state;
      case st of
        0, 3:    // process until ELSE / until the end of the line
          if tk = ttNumericLiteral then
            ProcessStatement(GotoStmt(tl))     // THEN 100: the line number is a GOTO
          else
            ProcessStatement(tl);
        1:       // skip until ELSE
          case tk of
            139: Inc(FCondStack[High(FCondStack)].nestedIf);
            161:
              if FCondStack[High(FCondStack)].nestedIf > 0 then
                Dec(FCondStack[High(FCondStack)].nestedIf)
              else
                FCondStack[High(FCondStack)].state := 3;
          end;
        2: ;     // skip until the end of the line
        4: ;     // skipping until WEND
      else
        ReportError('Internal Error condition stack state', -1);
      end;
    end
    else
      ProcessStatement(tl);
    if (not FIgnoreRemainderOfLine) and (not FStopRun) then
      Inc(FStatementIdx);
  end;
end;

{ the statement with a GOTO in front of it (THEN 100) }
function TBasic.GotoStmt(const stmt: TStmt): TStmt;
var
  i: Integer;
begin
  SetLength(Result, Length(stmt) + 1);
  Result[0] := NewToken(137);
  Result[0].sarg := 'GOTO';
  for i := 0 to High(stmt) do
    Result[i + 1] := stmt[i];
end;

{ RENUM [new][,[old][,increment]]: renumbers the lines from old on and updates every line number
  reference: GOTO, GOSUB, RESTORE, RUN n, IF...THEN n / ELSE n, ON...GOTO/GOSUB lists,
  ON ERROR GOTO n, RESUME n and ERL comparisons (ERL = n) }
procedure TBasic.CmdRenum(lnNew, lnStart, lnIncr: Integer);
var
  oldNum, newNum: array of Integer;
  errMsg: AnsiString;
  st, newEnd, j, k, e, q, t, m: Integer;
  seenGo: Boolean;
  lineNo: Integer;
  stmt, nextStmt: TStmt;

  function FindNew(target: Integer): Integer;
  var
    n: Integer;
  begin
    Result := -1;
    for n := 0 to High(oldNum) do
      if oldNum[n] = target then
      begin
        Result := newNum[n];
        Exit;
      end;
  end;

  { update one line number reference (a numeric literal token) found on line lineNo }
  procedure RenumRef(var tok: TToken; lineNum: Integer);
  var
    nt: Integer;
  begin
    if (tok.tok <> ttNumericLiteral) or (tok.narg < 1) or (tok.narg < lnStart) then
      Exit;           // not a reference, or to a line that was not renumbered
    nt := FindNew(Trunc(tok.narg));
    if nt < 0 then
    begin
      ReportError('Undefined line number ' + IntToStr(Trunc(tok.narg)) + ' in ' + IntToStr(lineNum), 8);
      FStopRun := False;     // report it, but carry on renumbering the other references
    end
    else
      tok.narg := nt;
  end;

begin
  if (lnIncr < 1) or (lnNew < 0) or (lnStart < 0) then
  begin
    ReportError('Illegal function call', 5);
    Exit;
  end;
  st := FindLineOrLower(lnStart);
  errMsg := '';
  { check that renumbering does not put lines out of order }
  if (st > 0) and (FProgram[st - 1].number >= lnNew) then
    errMsg := 'New starting line lower than preceding line';
  { check that the new ending line is not too large (GW-BASIC's highest line number is 65529) }
  newEnd := ((Length(FProgram) - st - 1) * lnIncr) + lnNew;
  if (Length(FProgram) > st) and (newEnd > 65529) then
    errMsg := 'Error program ending line number out of range';
  if errMsg <> '' then
  begin
    ReportError(errMsg, 5);
    Exit;
  end;
  { step through the renumbered lines, save old/new, renumber the lines }
  SetLength(oldNum, 0);
  SetLength(newNum, 0);
  for j := st to High(FProgram) do
  begin
    SetLength(oldNum, Length(oldNum) + 1);
    SetLength(newNum, Length(newNum) + 1);
    oldNum[High(oldNum)] := FProgram[j].number;
    newNum[High(newNum)] := lnNew;
    FProgram[j].number := lnNew;
    FProgram[j].stmts[0][0].narg := lnNew;
    lnNew := lnNew + lnIncr;
  end;
  { update line number targets }
  for j := 0 to High(FProgram) do
  begin
    lineNo := FProgram[j].number;
    for k := 1 to High(FProgram[j].stmts) do
    begin
      stmt := FProgram[j].stmts[k];
      if Length(stmt) = 0 then
        Continue;
      case stmt[0].tok of
        137, 138, 140, 141, 168:     // GOTO RUN RESTORE GOSUB RESUME
          if Length(stmt) > 1 then
            RenumRef(FProgram[j].stmts[k][1], lineNo);
        149:                          // ON ERROR GOTO n / ON x GOTO a,b,c / ON x GOSUB a,b,c
          if (Length(stmt) > 1) and (stmt[1].tok = 167) then
          begin
            if Length(stmt) > 3 then
              RenumRef(FProgram[j].stmts[k][3], lineNo);
          end
          else
          begin
            seenGo := False;
            for t := 1 to High(stmt) do
              if (stmt[t].tok = 137) or (stmt[t].tok = 141) then
                seenGo := True
              else if seenGo then
                RenumRef(FProgram[j].stmts[k][t], lineNo);
          end;
        161:                          // ELSE n
          if (Length(stmt) = 1) and (k + 1 <= High(FProgram[j].stmts)) and
             (Length(FProgram[j].stmts[k + 1]) > 0) then
            RenumRef(FProgram[j].stmts[k + 1][0], lineNo);
        139:                          // IF ... THEN n
          if (stmt[High(stmt)].tok = 205) and (k + 1 <= High(FProgram[j].stmts)) and
             (Length(FProgram[j].stmts[k + 1]) > 0) then
            RenumRef(FProgram[j].stmts[k + 1][0], lineNo);
      end;
      { ERL comparisons anywhere in the statement: ERL = 100, ERL <> 100 ... }
      for e := 0 to Length(stmt) - 2 do
        if stmt[e].tok = 212 then
        begin
          q := e + 1;
          while (q < Length(stmt)) and (stmt[q].tok in [27, 28, 29, 230, 231, 232]) do
            Inc(q);
          if (q > e + 1) and (q < Length(stmt)) then
            RenumRef(FProgram[j].stmts[k][q], lineNo);
        end;
    end;
  end;
  { runtime state that holds line numbers }
  if FOnErrorLine > 0 then
  begin
    m := FindNew(FOnErrorLine);
    if m >= 0 then
      FOnErrorLine := m;
  end;
  FHaveContState := False;
end;

procedure TBasic.CmdDefType(const cStmt: TStmt; tt: Integer);
var
  k, j, st, en: Integer;
  range: Boolean;
begin
  j := 1;
  st := -1;
  range := False;
  while j < Length(cStmt) do
  begin
    if IsTokenVariable(cStmt[j].tok) then
    begin
      if range then
      begin
        en := ImpliedIndex(cStmt[j].sarg);
        for k := st to en do
          FImpliedType[k] := tt;
      end
      else
      begin
        st := ImpliedIndex(cStmt[j].sarg);
        FImpliedType[st] := tt;
      end;
    end
    else if IsTokenArgSeparator(cStmt[j].tok) then
    begin
      st := -1;
      range := False;
    end
    else if cStmt[j].tok = 234 then
    begin
      if st < 0 then
      begin
        ReportError('Syntax Error Range Missing Starting Value', -1);
        j := Length(cStmt);
      end
      else
        range := True;
    end;
    Inc(j);
  end;
end;

{ ---------------------------------------------------------------- the run loop }

procedure TBasic.Running;
var
  valid: Boolean;
begin
  if Length(FProgram) > 0 then
  begin
    while not FStopRun do
    begin
      MaybeYield;
      if FStopRun then
        Break;     // a limit was hit
      if FBreakRequested then
      begin
        FBreakRequested := False;
        if FLocked then
          FHaveContState := False
        else
        begin
          FHaveContState := True;
          FContState.lineIdx := FLineIdx;
          FContState.statementIdx := FStatementIdx;
        end;
        if (FLineIdx >= 0) and (FLineIdx < Length(FProgram)) then
          OutputString(#13#10 + 'Break in ' + IntToStr(FProgram[FLineIdx].number) + #13#10)
        else
          OutputString(#13#10 + 'Break' + #13#10);
        FRunStatus := 'break';
        FStopRun := True;
        Break;
      end;
      FIgnoreRemainderOfLine := False;
      if FKeepCondStack then
        FKeepCondStack := False        // RETURN / RESUME restored it
      else
        SetLength(FCondStack, 0);
      valid := (FLineIdx >= 0) and (FLineIdx < Length(FProgram));
      try
        if valid then
          RunCurrentLine(FProgram[FLineIdx], True)
        else
          RunCurrentLine(FEmptyLine, False);
      except
        on E: Exception do
          InternalError(E.ClassName + ': ' + E.Message);
      end;
      if FPendingTrap then
      begin
        { error trapped by ON ERROR GOTO }
        if not EnterErrorHandler then
          Break;
        Continue;
      end;
      if (FLineIdx >= 0) and (FLineIdx < Length(FProgram)) and
         (FStatementIdx >= Length(FProgram[FLineIdx].stmts)) then
      begin
        Inc(FLineIdx);
        FIgnoreRemainderOfLine := False;
        SetLength(FCondStack, 0);
        FStatementIdx := 1;
        if FLineIdx >= Length(FProgram) then
        begin
          FStopRun := True;
          FHaveContState := False;
          CloseAllFiles;           // running off the end acts like END
        end;
      end;
    end;
  end;
end;

{ ---------------------------------------------------------------- DATA / READ }

{ scan forward from the current DATA position until at least one item has been placed in the data
  buffer, or the program has no more DATA }
procedure TBasic.GetNextDataStatement;
var
  lineStmts: TStmtArray;
  dStmt: TStmt;
  j: Integer;
  negItem: Boolean;
  c: TToken;
  v: TValue;
begin
  while (Length(FDataBuffer) - FDataHead = 0) and (FDataLineIdx < Length(FProgram)) do
  begin
    FDataBuffer := nil;
    FDataHead := 0;
    lineStmts := FProgram[FDataLineIdx].stmts;
    if FDataStatementIdx >= Length(lineStmts) then
    begin
      Inc(FDataLineIdx);
      FDataStatementIdx := 1;
      Continue;
    end;
    dStmt := lineStmts[FDataStatementIdx];
    Inc(FDataStatementIdx);
    if (Length(dStmt) = 0) or (dStmt[0].tok <> 132) then
      Continue;
    negItem := False;
    for j := 1 to High(dStmt) do
    begin
      c := dStmt[j];
      if IsTokenArgSeparator(c.tok) then
        negItem := False
      else if (c.tok = 26) or (c.tok = 234) then
        negItem := not negItem
      else if c.tok = ttNumericLiteral then
      begin
        if negItem then v := NumV(-c.narg) else v := NumV(c.narg);
        SetLength(FDataBuffer, Length(FDataBuffer) + 1);
        FDataBuffer[High(FDataBuffer)] := v;
        negItem := False;
      end
      else if (c.tok = ttStringLiteral) or IsTokenVariable(c.tok) then
      begin
        { quoted string, or unquoted text }
        SetLength(FDataBuffer, Length(FDataBuffer) + 1);
        FDataBuffer[High(FDataBuffer)] := StrV(c.sarg);
        negItem := False;
      end;
    end;
  end;
end;

{ the next DATA item; False (after reporting the error) when there is none }
function TBasic.GetNextDataItem(out item: TValue): Boolean;
begin
  if Length(FDataBuffer) - FDataHead = 0 then
    GetNextDataStatement;
  if Length(FDataBuffer) - FDataHead = 0 then
  begin
    ReportError('READ but no more DATA', -1);
    Result := False;
    Exit;
  end;
  item := FDataBuffer[FDataHead];
  Inc(FDataHead);
  Result := True;
end;

procedure TBasic.CmdRestore(startLine: Integer);
begin
  FDataStatementIdx := 1;
  FDataLineIdx := 0;
  FDataBuffer := nil;
  FDataHead := 0;
  if startLine >= 0 then
    FDataLineIdx := FindLine(startLine);
  if FDataLineIdx < 0 then
  begin
    FDataLineIdx := 0;
    ReportError('Undefined line number', -1);
  end;
end;

procedure TBasic.CmdRun(startLine: Integer; keepFiles: Boolean);
begin
  FHaveContState := False;
  FInErrorHandler := False;
  FPendingTrap := False;
  FOnErrorLine := 0;
  FErr := 0;
  FErl := 0;
  FStatementIdx := 1;
  FLineIdx := 0;
  FStopRun := False;
  CmdClear(keepFiles);
  if startLine >= 0 then
    FLineIdx := FindLine(startLine);
  if FLineIdx < 0 then
    ReportError('Undefined line number', -1)
  else
    Running;
end;

{ arrays already created (OPTION BASE must come before them) }
function TBasic.ArraysDefined: Boolean;
var
  t, i: Integer;
begin
  Result := False;
  for t := 0 to 3 do
    for i := 0 to FVars[t].Count - 1 do
      if FVars[t].Entry(i).HasDims then
        Result := True;
end;

procedure TBasic.CmdClear(keepFiles: Boolean);
var
  t: Integer;
begin
  if not keepFiles then
    CloseAllFiles;
  FOptionBase := 0;
  FIgnoreRemainderOfLine := False;
  CmdRestore(-1);
  FRndSeed := FInitialSeed;
  for t := 0 to 3 do
    FVars[t].Clear;
  SetLength(FWhileStack, 0);
  SetLength(FForStack, 0);
  SetLength(FCondStack, 0);
  SetLength(FGosubStack, 0);
end;

{ ---------------------------------------------------------------- LIST }

{ one program item as LIST shows it }
function TBasic.PrintItem(const item: TToken; suppress: Boolean; unaryMinus: Boolean): AnsiString;
var
  spacer: AnsiString;
  afterFunction: Boolean;
  k, ki: Integer;
  tmp: AnsiString;
  copyItem: TToken;
begin
  tmp := '';
  spacer := ' ';
  if suppress then
    spacer := '';
  FSuppressSpace := False;
  afterFunction := FAfterFunction;     // LEFT$( and TAB( have no space before the parenthesis
  FAfterFunction := False;
  if (item.tok = 234) and unaryMinus then
  begin
    FSuppressSpace := True;            // -A, 2 ^ -1: nothing between a unary minus and its operand
    Result := spacer + '-';
    Exit;
  end;
  if item.tok > 128 then
  begin
    ki := KeywordByToken(item.tok);
    if ki < 0 then
      raise Exception.Create('unknown token ' + IntToStr(item.tok));
    tmp := tmp + spacer + Keywords[ki].cmd;
    FAfterFunction := IsTokenFunction(item.tok);
    case item.tok of
      143: tmp := tmp + spacer + item.sarg;
      217: tmp := tmp + item.sarg;      // ' comment: the text follows the quote directly
    end;
  end
  else
  begin
    case item.tok of
      ttStringLiteral:
        if item.unquoted then
          tmp := tmp + spacer + item.sarg
        else
          tmp := tmp + spacer + '"' + item.sarg + '"';
      ttArgSeparator: tmp := tmp + item.sarg;
      ttVariableImplied, ttUserFunctionImplied: tmp := tmp + spacer + item.sarg;
      ttVariableString, ttUserFunctionString: tmp := tmp + spacer + item.sarg + '$';
      ttVariableInteger, ttUserFunctionInteger: tmp := tmp + spacer + item.sarg + '%';
      ttVariableSP, ttUserFunctionSP: tmp := tmp + spacer + item.sarg + '!';
      ttVariableDP, ttUserFunctionDP: tmp := tmp + spacer + item.sarg + '#';
      ttOpenParen, ttOpenBracket:
        begin
          if afterFunction then
            tmp := tmp + item.sarg           // PRINT (A), X = (A), but LEFT$(
          else
            tmp := tmp + spacer + item.sarg;
          FSuppressSpace := True;
        end;
      ttUnaryMinus:
        begin
          tmp := tmp + spacer + item.sarg;
          FSuppressSpace := True;
        end;
      ttNumericLiteral:
        begin
          copyItem := item;
          tmp := tmp + spacer + ListNumber(copyItem);
        end;
      ttCloseParen, ttCloseBracket: tmp := tmp + item.sarg;
      ttImpliedLet: ;
      ttFileHash:
        begin
          tmp := tmp + spacer + '#';
          FSuppressSpace := True;           // the file number follows the # directly
        end;
    else
      tmp := tmp + spacer + '?';
    end;
    if (IsTokenVariable(item.tok) or IsTokenUserFunction(item.tok)) and item.hasDims then
    begin
      tmp := tmp + '(';
      FSuppressSpace := True;
      for k := 0 to High(item.dims) do
        tmp := tmp + PrintItem(item.dims[k], FSuppressSpace, IsUnaryMinusAt(item.dims, k));
      tmp := tmp + ')';
    end;
  end;
  Result := tmp;
end;

{ the program text for lines low..high, one string per line }
function TBasic.ListLines(lo, hi: Integer; internal: Boolean): TNameList;
var
  i, j, k, n: Integer;
  tmpStr: AnsiString;
  stmt, nxt: TStmt;
  ln: TProgramLine;
begin
  SetLength(Result, 0);
  if FProtectedProgram and (not internal) then
  begin
    ReportError('', 5);        // a protected program cannot be listed
    Exit;
  end;
  i := FindLineOrLower(lo);
  n := 0;
  while (i < Length(FProgram)) and (FProgram[i].number <= hi) do
  begin
    ln := FProgram[i];
    tmpStr := IntToStr(ln.number);
    for j := 1 to High(ln.stmts) do
    begin
      stmt := ln.stmts[j];
      for k := 0 to High(stmt) do
        tmpStr := tmpStr + PrintItem(stmt[k], FSuppressSpace, IsUnaryMinusAt(stmt, k));
      if j < High(ln.stmts) then
      begin
        nxt := ln.stmts[j + 1];
        if (Length(nxt) > 0) and (nxt[0].tok <> 161) and
           ((Length(stmt) = 0) or ((stmt[High(stmt)].tok <> 161) and (stmt[High(stmt)].tok <> 205))) then
          tmpStr := tmpStr + ':';
      end;
    end;
    SetLength(Result, n + 1);
    Result[n] := tmpStr;
    Inc(n);
    Inc(i);
  end;
end;

procedure TBasic.ListProgram(lo, hi: Integer);
var
  lines: TNameList;
  i: Integer;
begin
  lines := ListLines(lo, hi, False);
  for i := 0 to High(lines) do
    OutputString(lines[i] + #13#10);
end;

{ ---------------------------------------------------------------- direct mode }

{ Run a direct-mode (unnumbered) line.  lineIdx is -1 while a direct line is executing.
  FOR/NEXT and WHILE/WEND loops inside the line re-run the line from the loop start.
  GOTO/GOSUB start the stored program at the target line (like GW-BASIC) and RETURN to a
  direct-mode GOSUB resumes the line. }
procedure TBasic.RunDirectLine(const parsedLine: TProgramLine);
var
  again: Boolean;
  i, n: Integer;
  resumeAt: TContState;
begin
  StartLimitClock;
  FRunStatus := 'end';
  FLineIdx := -1;
  FStatementIdx := 1;
  FStopRun := False;
  FIgnoreRemainderOfLine := False;
  FDirectJump := False;
  FHaveDirectReturn := False;
  FHaveDirectResume := False;
  SetLength(FCondStack, 0);
  { loops started on a previous direct line cannot continue }
  n := 0;
  for i := 0 to High(FForStack) do
    if FForStack[i].lineIdx >= 0 then
    begin
      FForStack[n] := FForStack[i];
      Inc(n);
    end;
  SetLength(FForStack, n);
  n := 0;
  for i := 0 to High(FWhileStack) do
    if FWhileStack[i].lineIdx >= 0 then
    begin
      FWhileStack[n] := FWhileStack[i];
      Inc(n);
    end;
  SetLength(FWhileStack, n);
  again := True;
  while again do
  begin
    again := False;
    MaybeYield;
    RunCurrentLine(parsedLine, True);
    if FStopRun then
    begin
      { error or END }
    end
    else if FDirectJump then
    begin
      FDirectJump := False;
      FIgnoreRemainderOfLine := False;
      SetLength(FCondStack, 0);
      Running;
    end
    else if FHaveDirectResume then
    begin
      { CONT: carry on with the program after STOP / END / Break }
      resumeAt := FDirectResume;
      FHaveDirectResume := False;
      FLineIdx := resumeAt.lineIdx;
      FStatementIdx := resumeAt.statementIdx;
      FIgnoreRemainderOfLine := False;
      SetLength(FCondStack, 0);
      Running;
    end
    else if (FLineIdx = -1) and FIgnoreRemainderOfLine then
    begin
      { NEXT or WEND looped back inside the direct line }
      FIgnoreRemainderOfLine := False;
      again := True;
    end;
    if FHaveDirectReturn then
    begin
      { RETURN from a GOSUB that was called from the direct line }
      FLineIdx := -1;
      FStatementIdx := FDirectReturn.statementIdx;
      FCondStack := FDirectReturn.condStack;
      FHaveDirectReturn := False;
      FStopRun := False;
      FIgnoreRemainderOfLine := False;
      again := True;
    end;
  end;
end;

{ one line typed by the user: stored in the program, or run when it has no line number }
procedure TBasic.OneInputLine(const inLineRaw: AnsiString);
var
  inLine: AnsiString;
  cTokens: TTokenList;
  parsed: TProgramLine;
begin
  try
    if FLocked then
    begin
      { a locked session only runs the program the host loaded }
      FCurrentLine := -1;
      ReportError('Illegal direct', 12);
      Exit;
    end;
    inLine := Trim(inLineRaw);
    if (FLimits.MaxLineLength > 0) and (Length(inLine) > FLimits.MaxLineLength) then
    begin
      FCurrentLine := -1;
      ReportError('Line buffer overflow', 23);
      Exit;
    end;
    if Length(inLine) > 0 then
    begin
      cTokens := TokenizeLine(inLine);
      if FLineError then
        Exit;
      parsed := ParseLine(cTokens);
      if parsed.number < 0 then
        RunDirectLine(parsed)
      else if Length(parsed.stmts) > 1 then
        AddLine(parsed)
      else
        DeleteLine(parsed.number);
    end;
  except
    on E: Exception do
      InternalError(E.ClassName + ': ' + E.Message);
  end;
end;
