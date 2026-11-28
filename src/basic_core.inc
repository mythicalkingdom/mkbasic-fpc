{ SPDX-License-Identifier: GPL-3.0-or-later }
{ basic_core.inc - errors, limits, clock, output, small helpers.  Part of unit Basic. }

function OctStr(v: Int64): AnsiString;
begin
  if v = 0 then
    Exit('0');
  Result := '';
  while v > 0 do
  begin
    Result := Chr(48 + (v and 7)) + Result;
    v := v shr 3;
  end;
end;

{ ---------------------------------------------------------------- output }

procedure TBasic.OutputString(const s: AnsiString);
begin
  if (FLimits.MaxOutputChars <= 0) or FInOutput then
  begin
    FTerm.OutputString(s);
    Exit;
  end;
  Inc(FOutCount, Length(s));
  if FOutCount > FLimits.MaxOutputChars then
  begin
    if not FLimitHit then
      StopForLimit('Output limit exceeded');
    Exit;
  end;
  FInOutput := True;
  try
    FTerm.OutputString(s);
  finally
    FInOutput := False;
  end;
end;

procedure TBasic.RawOutputString(const s: AnsiString);
begin
  FTerm.OutputString(s);
end;

function TBasic.GetInputLine: AnsiString;
var
  t0: QWord;
begin
  t0 := GetTickCount64;
  try
    Result := FTerm.GetInput;
  finally
    Inc(FWaitedMs, Int64(GetTickCount64 - t0));
  end;
end;

procedure TBasic.EndInputLine(suppress: Boolean);
begin
  if FInputNewline and (not suppress) then
    OutputString(#13#10);
end;

{ ---------------------------------------------------------------- errors }

function Has(const m, sub: AnsiString): Boolean;
begin
  Result := Pos(sub, m) > 0;
end;

{ the GW-BASIC error number for one of this interpreter's messages }
function TBasic.ErrorCodeFor(const msg: AnsiString): Integer;
var
  m: AnsiString;
begin
  m := LowerCase(msg);
  if Has(m, 'next without for') then Result := 1
  else if Has(m, 'syntax') or Has(m, 'missing') or Has(m, 'invalid') or Has(m, 'requires') or Has(m, 'must') then Result := 2
  else if Has(m, 'gosub for return') or Has(m, 'return without') then Result := 3
  else if Has(m, 'no more data') or Has(m, 'out of data') then Result := 4
  else if Has(m, 'out of memory') then Result := 7
  else if Has(m, 'string too long') then Result := 15
  else if Has(m, 'undefined line') or Has(m, 'line not found') then Result := 8
  else if Has(m, 'subscript') then Result := 9
  else if Has(m, 'overflow') then Result := 6
  else if Has(m, 'division by zero') then Result := 11
  else if Has(m, 'type mismatch') or Has(m, 'typemismatch') then Result := 13
  else if Has(m, 'undefined user function') then Result := 18
  else if Has(m, 'file not found') then Result := 53
  else Result := 5;
end;

function TBasic.CanTrapError: Boolean;
begin
  Result := (FOnErrorLine > 0) and (not FInErrorHandler) and (FCurrentLine >= 0);
end;

procedure TBasic.PrintError(const msg: AnsiString);
begin
  if FCurrentLine < 0 then
    OutputString(#13#10 + msg + #13#10)
  else
    OutputString(#13#10 + msg + ' in ' + IntToStr(FCurrentLine) + #13#10);
end;

{ Report a runtime error.  code < 0: worked out from the message; empty message: from the table }
procedure TBasic.ReportError(const msg: AnsiString; code: Integer);
var
  m: AnsiString;
begin
  m := msg;
  if code < 0 then
    code := ErrorCodeFor(m);
  if m = '' then
  begin
    m := ErrorText(code);
    if m = '' then
      m := 'Unprintable error';
  end;
  FErr := code;
  if FCurrentLine < 0 then
    FErl := 65535
  else
    FErl := FCurrentLine;
  if CanTrapError then
  begin
    { ON ERROR GOTO is active: abandon this statement, Running jumps to the handler }
    FErrState.lineIdx := FLineIdx;
    FErrState.statementIdx := FStatementIdx;
    FErrState.condStack := FCondStack;
    FPendingTrap := True;
  end
  else
  begin
    PrintError(m);
    FRunStatus := 'error';
  end;
  FStopRun := True;
end;

procedure TBasic.ReportErrorCode(code: Integer);
begin
  ReportError('', code);
end;

{ errors GW-BASIC prints and then carries on from (division by zero, overflow) }
procedure TBasic.SoftError(code: Integer);
begin
  if CanTrapError then
    ReportErrorCode(code)
  else
  begin
    FErr := code;
    if FCurrentLine < 0 then
      FErl := 65535
    else
      FErl := FCurrentLine;
    PrintError(ErrorText(code));
  end;
end;

{ Running calls this when an error was trapped: jump to the ON ERROR handler }
function TBasic.EnterErrorHandler: Boolean;
var
  idx, saved: Integer;
begin
  FPendingTrap := False;
  idx := FindLine(FOnErrorLine);
  if idx < 0 then
  begin
    saved := FOnErrorLine;
    FOnErrorLine := 0;
    ReportError(ErrorText(FErr), FErr);
    FOnErrorLine := saved;
    Result := False;
    Exit;
  end;
  FInErrorHandler := True;
  FLineIdx := idx;
  FStatementIdx := 1;
  FStopRun := False;
  FIgnoreRemainderOfLine := False;
  SetLength(FCondStack, 0);
  Result := True;
end;

{ ---------------------------------------------------------------- limits }

procedure TBasic.StartLimitClock;
begin
  FStmtCount := 0;
  FOutCount := 0;
  FRunStartedAt := Int64(GetTickCount64);
  FWaitedMs := 0;
  FLimitHit := False;
end;

{ End the program because a limit was hit.  Unlike a normal error this cannot be trapped with
  ON ERROR and there is no CONT afterwards. }
procedure TBasic.StopForLimit(const msg: AnsiString);
begin
  FLimitHit := True;
  FPendingTrap := False;
  FInErrorHandler := False;
  FHaveContState := False;
  FErr := 7;
  if FCurrentLine < 0 then
    FErl := 65535
  else
    FErl := FCurrentLine;
  FInOutput := True;     // the message must not be counted (or dropped) by the output limit itself
  try
    if FCurrentLine < 0 then
      RawOutputString(#13#10 + msg + #13#10)
    else
      RawOutputString(#13#10 + msg + ' in ' + IntToStr(FCurrentLine) + #13#10);
  finally
    FInOutput := False;
  end;
  FRunStatus := 'limit';
  FStopRun := True;
end;

procedure TBasic.CheckLimits;
begin
  if (FLimits.MaxRuntimeMs > 0) and (not FLimitHit) and
     ((Int64(GetTickCount64) - FRunStartedAt - FWaitedMs) > FLimits.MaxRuntimeMs) then
    StopForLimit('Time limit exceeded');
end;

{ let the host run now and then }
procedure TBasic.MaybeYield;
begin
  Inc(FYieldCount);
  if FYieldCount >= 100 then
  begin
    FYieldCount := 0;
    FTerm.Idle;
    if FTerm.PollBreak then
      FBreakRequested := True;
    CheckLimits;
  end;
end;

{ sleep for a moment; the time does not count against limits.maxRuntimeMs }
procedure TBasic.IdleMs(ms: Integer);
var
  t0: QWord;
begin
  t0 := GetTickCount64;
  FTerm.Idle;
  Sleep(ms);
  Inc(FWaitedMs, Int64(GetTickCount64 - t0));
end;

function TBasic.MaxStr: Integer;
begin
  if FLimits.MaxStringLength > 0 then
    Result := FLimits.MaxStringLength
  else
    Result := 1048576;
end;

function TBasic.ClipString(const s: AnsiString): AnsiString;
begin
  if (FLimits.MaxStringLength > 0) and (Length(s) > FLimits.MaxStringLength) then
    Result := Copy(s, 1, FLimits.MaxStringLength)
  else
    Result := s;
end;

{ a Pascal exception inside the interpreter: the user sees GW-BASIC's "Internal error", the host
  can see the details through OnInternalError }
procedure TBasic.InternalError(const what: AnsiString);
begin
  if Assigned(FOnInternalError) then
  begin
    try
      FOnInternalError(what);
    except
      { a failing logger must not break the session }
    end;
  end;
  ReportErrorCode(51);
end;

{ statements that a locked session does not allow }
function TBasic.IsLockedOut(const cStmt: TStmt): Boolean;
begin
  Result := False;
  if Length(cStmt) = 0 then
    Exit;
  case cStmt[0].tok of
    147, 158, 148, 188, 189, 190, $FE8C, 169, 171, 153, 162, 163, 166, 170:
      Result := True;
    138:    // RUN: only RUN and RUN n, not RUN "file"
      Result := (Length(cStmt) > 1) and (cStmt[1].tok <> ttNumericLiteral);
  end;
end;

{ Run the loaded program from the start (or from startLine, -1 for the start) and say how it
  ended: end, stop, error, limit, break or system }
function TBasic.RunLocked(startLine: Integer): AnsiString;
begin
  StartLimitClock;
  FRunStatus := 'end';
  FCurrentLine := -1;
  try
    CmdRun(startLine, False);
  except
    on E: Exception do
      InternalError(E.ClassName + ': ' + E.Message);
  end;
  Result := FRunStatus;
end;

{ elements in all arrays (limits.maxArrayElements) }
function TBasic.ArrayElementsInUse: Int64;
var
  t, i: Integer;
  e: TVarEntry;
begin
  Result := 0;
  for t := 0 to 3 do
    for i := 0 to FVars[t].Count - 1 do
    begin
      e := FVars[t].Entry(i);
      if e.HasDims then
        Result := Result + e.Size;
    end;
end;

{ Give an array its dimensions, checking the subscripts and the array limit.
  Returns '' or the message of the error the caller must report. }
function TBasic.ClaimArray(e: TVarEntry; const dims: TValueArray; tableIdx: Integer): AnsiString;
var
  total: Double;
  i: Integer;
  d: Double;
begin
  total := 1;
  for i := 0 to High(dims) do
  begin
    if (dims[i].Kind <> vkNum) or (dims[i].N < 0) or IsNan(dims[i].N) then
    begin
      Result := 'Illegal function call';
      Exit;
    end;
    total := total * (RoundHalfAway(dims[i].N) + 1);
    if total > 4294967296.0 then
      Break;
  end;
  if (FLimits.MaxArrayElements > 0) and ((ArrayElementsInUse + total) > FLimits.MaxArrayElements) then
  begin
    Result := 'Out of memory';
    Exit;
  end;
  if total > MaxDenseElements then
  begin
    { the JavaScript version stores sparse arrays; here an array has to fit in memory }
    Result := 'Out of memory';
    Exit;
  end;
  SetLength(e.Dims, Length(dims));
  for i := 0 to High(dims) do
  begin
    d := dims[i].N;
    e.Dims[i] := d;
  end;
  e.Size := Trunc(total);
  e.HasDims := True;
  e.AllocateData(tableIdx = 0);
  Result := '';
end;

{ Embedders call this when the user presses Ctrl-C / Break }
procedure TBasic.RequestBreak;
begin
  FBreakRequested := True;
end;

{ ---------------------------------------------------------------- clock }

procedure TBasic.ClockParts(out y, mo, d, h, mi, s, ms: Integer);
var
  utcMs: Double;
  dt: TDateTime;
  yy, mm, dd, hh, nn, ss, zz: Word;
begin
  if Assigned(FClock) then
    utcMs := FClock()
  else
    utcMs := (Now - UnixEpochDelphi) * 86400000.0;
  if FHasUtcOffset then
  begin
    dt := UnixEpochDelphi + (utcMs + FUtcOffsetMinutes * 60000.0) / 86400000.0;
  end
  else
  begin
    if Assigned(FClock) then
      dt := UniversalTimeToLocal(UnixEpochDelphi + utcMs / 86400000.0)
    else
      dt := Now;
  end;
  DecodeDate(dt, yy, mm, dd);
  DecodeTime(dt, hh, nn, ss, zz);
  y := yy; mo := mm; d := dd; h := hh; mi := nn; s := ss; ms := zz;
end;

{ seconds since midnight in hundredths, as TIMER returns them }
function TBasic.TimerSeconds: Double;
var
  y, mo, d, h, mi, s, ms: Integer;
begin
  ClockParts(y, mo, d, h, mi, s, ms);
  Result := Floor((h * 3600 + mi * 60 + s + ms / 1000) * 100) / 100;
end;

{ ---------------------------------------------------------------- random numbers }

procedure TBasic.RndCycle;
begin
  FRndSeed := (FRndSeed * RND_MULTIPLIER + RND_INCREMENT) mod RND_PERIOD;
end;

procedure TBasic.CmdRandomize(seed: Double);
var
  q: Int64;
begin
  if IsNan(seed) or IsInfinite(seed) then
    q := 0
  else
    q := Trunc(seed);
  FRndSeed := q and $7FFF;
  RndCycle;
end;

{ ---------------------------------------------------------------- misc helpers }

function TBasic.JsRound(v: Double): Double;
begin
  Result := Floor(v + 0.5);
end;

{ Convert a value to a 16-bit signed integer for the bitwise operators, rounding as BASIC does }
function TBasic.ToInt16(const v: TValue): Integer;
var
  n: Double;
begin
  Result := 0;
  if v.Kind <> vkNum then
  begin
    ReportError('Type mismatch', -1);
    Exit;
  end;
  n := JsRound(v.N);
  if IsNan(n) or (n < -32768) or (n > 32767) then
  begin
    ReportError('Overflow', -1);
    Exit;
  end;
  Result := Trunc(n);
end;

{ the value is a number that can be used as an integer index / count }
function TBasic.IsNum(const v: TValue): Boolean;
begin
  Result := (v.Kind = vkNum) and (not IsNan(v.N));
end;

function TBasic.ImpliedIndex(const name: AnsiString): Integer;
begin
  if name = '' then
    Result := 0
  else
    Result := Ord(UpCase(name[1])) - 65;
  if (Result < 0) or (Result > 25) then
    Result := 0;
end;

{ ---------------------------------------------------------------- JavaScript substring }

{ substring(a, b) of JavaScript: arguments are clamped to 0..length and swapped when a > b }
function JsSubstring(const s: AnsiString; a, b: Double): AnsiString;
var
  len, ia, ib, t: Integer;
begin
  len := Length(s);
  if IsNan(a) or (a < 0) then a := 0;
  if IsNan(b) or (b < 0) then b := 0;
  if a > len then a := len;
  if b > len then b := len;
  ia := Trunc(a);
  ib := Trunc(b);
  if ia > ib then
  begin
    t := ia; ia := ib; ib := t;
  end;
  Result := Copy(s, ia + 1, ib - ia);
end;
