{ SPDX-License-Identifier: GPL-3.0-or-later }
{ basic_file.inc - file, printer and keyboard statements.  Part of unit Basic.
  All file access goes through the TBasicFiles adapter (see BasicFiles.pas). }

{ ---------------------------------------------------------------- helpers }

function ErrnoToBasic(const code: string): Integer;
begin
  if code = 'ENOENT' then Result := 53
  else if code = 'EEXIST' then Result := 58
  else if code = 'EACCES' then Result := 75
  else if code = 'ENOTDIR' then Result := 76
  else if code = 'EINVAL' then Result := 64
  else if code = 'ENOSPC' then Result := 61
  else if code = 'EISDIR' then Result := 75
  else if code = 'EPERM' then Result := 70
  else Result := 57;
end;

procedure TBasic.FileError(const code: string);
begin
  ReportError('', ErrnoToBasic(code));
end;

{ is a file of this many bytes over limits.maxFileBytes? }
function TBasic.FileTooBig(bytes: Int64): Boolean;
begin
  Result := (FLimits.MaxFileBytes > 0) and (bytes > FLimits.MaxFileBytes);
end;

function TBasic.FileNumber(const v: TValue): Integer;
var
  n: Double;
begin
  Result := 0;
  if (v.Kind <> vkNum) or IsNan(v.N) then
  begin
    ReportError('Type mismatch', 13);
    Exit;
  end;
  n := JsRound(v.N);
  if (n < 1) or (n > MaxFiles) then
  begin
    ReportError('', 52);
    Exit;
  end;
  Result := Trunc(n);
end;

{ the open file for a file number; modes lists the allowed modes ('IR' ...), '' for any }
function TBasic.GetFile(const v: TValue; const modes: AnsiString): TOpenFile;
var
  n: Integer;
  f: TOpenFile;
begin
  Result := nil;
  n := FileNumber(v);
  if n = 0 then
    Exit;
  f := FFiles[n];
  if f = nil then
  begin
    ReportError('', 52);
    Exit;
  end;
  if (modes <> '') and (Pos(f.Mode, modes) = 0) then
  begin
    ReportError('', 54);
    Exit;
  end;
  Result := f;
end;

{ PRINT #n, ... : the file number and the tokens after the comma }
function TBasic.SplitFileNumber(const cStmt: TStmt): TSplitFile;
var
  depth, sep, i: Integer;
  tk: TToken;
begin
  depth := 0;
  sep := -1;
  for i := 2 to High(cStmt) do
  begin
    tk := cStmt[i];
    if IsTokenOpen(tk.tok) then
      Inc(depth)
    else if IsTokenClose(tk.tok) then
      Dec(depth)
    else if (depth = 0) and (tk.tok = ttArgSeparator) then
    begin
      sep := i;
      Break;
    end;
  end;
  if sep < 0 then
  begin
    Result.num := EvalFirst(SliceTokens(cStmt, 2, Length(cStmt)));
    SetLength(Result.rest, 0);
  end
  else
  begin
    Result.num := EvalFirst(SliceTokens(cStmt, 2, sep));
    Result.rest := SliceTokens(cStmt, sep + 1, Length(cStmt));
  end;
end;

function TBasic.WithoutFileHash(const t: TTokenList): TTokenList;
var
  i, n: Integer;
begin
  SetLength(Result, Length(t));
  n := 0;
  for i := 0 to High(t) do
    if t[i].tok <> ttFileHash then
    begin
      Result[n] := t[i];
      Inc(n);
    end;
  SetLength(Result, n);
end;

{ ---------------------------------------------------------------- output }

function TBasic.GetPrinter: TOpenFile;
begin
  if FPrinter = nil then
  begin
    FPrinter := TOpenFile.Create;
    FPrinter.Dev := 'LPT';
    FPrinter.Mode := 'O';
  end;
  Result := FPrinter;
end;

procedure TBasic.PrinterWrite(const s: AnsiString);
begin
  if FTerm.HasPrinter then
    FTerm.PrinterWrite(s)
  else if not FStopRun then
    ReportError('', 68);
end;

{ write text to the screen (pf nil), a device or a file object }
procedure TBasic.WriteTo(pf: TOpenFile; const s: AnsiString);
var
  i: Integer;
  ch: Char;
begin
  if pf = nil then
  begin
    OutputString(s);
    Exit;
  end;
  for i := 1 to Length(s) do
  begin
    ch := s[i];
    if (ch = #10) or (ch = #13) then
      pf.Col := 0
    else if ch = #8 then
    begin
      if pf.Col > 0 then
        Dec(pf.Col);
    end
    else
      Inc(pf.Col);
  end;
  if pf.Dev = 'SCRN' then
    OutputString(s)
  else if pf.Dev = 'LPT' then
    PrinterWrite(s)
  else if FileTooBig(Length(pf.Base) + Length(pf.Out) + Length(s)) then
    ReportError('', 61)        // Disk full
  else
    pf.Out := pf.Out + s;
end;

function TBasic.GetOutputFile(const v: TValue): TOpenFile;
begin
  Result := GetFile(v, 'OA');
end;

{ WRITE [#n,] list }
procedure TBasic.CmdWrite(const cStmt: TStmt);
var
  toks: TTokenList;
  pf: TOpenFile;
  sp: TSplitFile;
  values: TValueArray;
  types, line: AnsiString;
  i: Integer;
  tt: Char;
begin
  toks := SliceTokens(cStmt, 1, Length(cStmt));
  pf := nil;
  if (Length(toks) > 0) and (toks[0].tok = ttFileHash) then
  begin
    sp := SplitFileNumber(cStmt);
    pf := GetOutputFile(sp.num);
    if pf = nil then
      Exit;
    toks := sp.rest;
  end;
  values := EvalList(toks);
  types := FLastValueTypes;
  if FStopRun then
    Exit;
  line := '';
  for i := 0 to High(values) do
  begin
    if i > 0 then
      line := line + ',';
    if values[i].Kind = vkStr then
      line := line + '"' + values[i].S + '"'
    else
    begin
      if i < Length(types) then tt := types[i + 1] else tt := 's';
      line := line + FmtNum(values[i].N, tt = 'd');
    end;
  end;
  WriteTo(pf, line + #13#10);
end;

{ ---------------------------------------------------------------- OPEN / CLOSE }

procedure TBasic.CmdOpen(const cStmt: TStmt);
var
  t: TTokenList;
  asIdx, forIdx, lenIdx, i: Integer;
  mode: Char;
  modeS: AnsiString;
  name, numVal, recLenV, mv: TValue;
  recLen: Double;
  rest, tmpl: TTokenList;
  parts: TTokenListArray;
  f: TOpenFile;
  dn: AnsiString;
  num: Integer;
  mt: TToken;
begin
  t := SliceTokens(cStmt, 1, Length(cStmt));
  asIdx := -1;
  for i := 0 to High(t) do
    if IsTokenVariable(t[i].tok) and (t[i].sarg = 'AS') then
    begin
      asIdx := i;
      Break;
    end;
  recLen := 128;
  if asIdx >= 0 then
  begin
    { OPEN file$ [FOR mode] AS [#]n [LEN=n] }
    forIdx := -1;
    for i := 0 to asIdx - 1 do
      if t[i].tok = 130 then
      begin
        forIdx := i;
        Break;
      end;
    mode := 'R';
    if forIdx >= 0 then
    begin
      mode := #0;
      if forIdx + 1 < Length(t) then
      begin
        mt := t[forIdx + 1];
        if mt.tok = 133 then
          mode := 'I'
        else if IsTokenVariable(mt.tok) then
        begin
          if mt.sarg = 'OUTPUT' then mode := 'O'
          else if mt.sarg = 'APPEND' then mode := 'A'
          else if mt.sarg = 'RANDOM' then mode := 'R';
        end;
      end;
      if mode = #0 then
      begin
        ReportError('Syntax error in OPEN', 2);
        Exit;
      end;
    end;
    rest := SliceTokens(t, asIdx + 1, Length(t));
    lenIdx := -1;
    for i := 0 to High(rest) do
      if rest[i].tok = $FF92 then
      begin
        lenIdx := i;
        Break;
      end;
    recLenV := NumV(128);
    if lenIdx >= 0 then
    begin
      tmpl := SliceTokens(rest, lenIdx + 1, Length(rest));
      tmpl := RemoveToken(tmpl, 231);
      recLenV := EvalFirst(tmpl);
      rest := SliceTokens(rest, 0, lenIdx);
    end;
    numVal := EvalFirst(WithoutFileHash(rest));
    if forIdx >= 0 then
      name := EvalFirst(SliceTokens(t, 0, forIdx))
    else
      name := EvalFirst(SliceTokens(t, 0, asIdx));
  end
  else
  begin
    { OPEN mode$, [#]n, file$ [, reclen] }
    parts := SplitTopLevel(t);
    if Length(parts) < 3 then
    begin
      ReportError('Syntax error in OPEN', 2);
      Exit;
    end;
    mv := EvalFirst(parts[0]);
    mode := #0;
    if (mv.Kind = vkStr) and (Length(mv.S) > 0) then
      mode := UpCase(mv.S[1]);
    if (mode = #0) or (Pos(mode, 'IOAR') = 0) then
    begin
      ReportError('', 54);
      Exit;
    end;
    numVal := EvalFirst(WithoutFileHash(parts[1]));
    name := EvalFirst(parts[2]);
    recLenV := NumV(128);
    if (Length(parts) > 3) and (Length(parts[3]) > 0) then
      recLenV := EvalFirst(parts[3]);
  end;
  if FStopRun then
    Exit;
  num := FileNumber(numVal);
  if num = 0 then
    Exit;
  if FFiles[num] <> nil then
  begin
    ReportError('', 55);
    Exit;
  end;
  if name.Kind <> vkStr then
  begin
    ReportError('Type mismatch', 13);
    Exit;
  end;
  if (recLenV.Kind <> vkNum) or (recLenV.N < 1) or (recLenV.N > 32767) then
  begin
    ReportError('Illegal function call', 5);
    Exit;
  end;
  recLen := recLenV.N;
  f := TOpenFile.Create;
  f.Num := num;
  f.Mode := mode;
  f.Name := name.S;
  f.RecLen := Trunc(JsRound(recLen));
  f.Buf := StringOfChar(' ', f.RecLen);
  dn := UpperCase(name.S);
  if (Length(dn) > 0) and (dn[Length(dn)] = ':') then
  begin
    { devices }
    if ((dn = 'SCRN:') or (dn = 'CONS:')) and (mode = 'O') then
      f.Dev := 'SCRN'
    else if (Length(dn) = 5) and (Copy(dn, 1, 3) = 'LPT') and (dn[4] in ['1'..'3']) and (mode = 'O') then
      f.Dev := 'LPT'
    else
    begin
      if (dn = 'SCRN:') or (dn = 'CONS:') or ((Length(dn) = 5) and (Copy(dn, 1, 3) = 'LPT') and (dn[4] in ['1'..'3'])) then
        ReportError('', 54)
      else
        ReportError('', 68);
      f.Free;
      Exit;
    end;
  end
  else
  begin
    try
      case mode of
        'I':
          begin
            f.Data := FFileAdapter.ReadFile(name.S);
            if FileTooBig(Length(f.Data)) then
            begin
              f.Data := '';
              ReportError('', 57);
              f.Free;
              Exit;
            end;
          end;
        'O': FFileAdapter.WriteFile(name.S, '');
        'A':
          if FFileAdapter.Exists(name.S) then
          begin
            f.Base := FFileAdapter.ReadFile(name.S);
            if FileTooBig(Length(f.Base)) then
            begin
              ReportError('', 57);
              f.Free;
              Exit;
            end;
          end
          else
            FFileAdapter.WriteFile(name.S, '');
        'R':
          if FFileAdapter.Exists(name.S) then
          begin
            f.Data := FFileAdapter.ReadFile(name.S);
            if FileTooBig(Length(f.Data)) then
            begin
              ReportError('', 57);
              f.Free;
              Exit;
            end;
          end
          else
            FFileAdapter.WriteFile(name.S, '');
      end;
    except
      on E: EBasicFS do
      begin
        FileError(E.Code);
        f.Free;
        Exit;
      end;
    end;
  end;
  FFiles[num] := f;
end;

function TBasic.RemoveToken(const t: TTokenList; tok: Integer): TTokenList;
var
  i, n: Integer;
begin
  SetLength(Result, Length(t));
  n := 0;
  for i := 0 to High(t) do
    if t[i].tok <> tok then
    begin
      Result[n] := t[i];
      Inc(n);
    end;
  SetLength(Result, n);
end;

function TBasic.CloseFile(num: Integer): Boolean;
var
  f: TOpenFile;
begin
  Result := True;
  f := FFiles[num];
  if f = nil then
    Exit;
  FFiles[num] := nil;
  try
    if f.Dev <> '' then
      { nothing to flush }
    else if f.Mode = 'O' then
      FFileAdapter.WriteFile(f.Name, f.Out)
    else if f.Mode = 'A' then
      FFileAdapter.WriteFile(f.Name, f.Base + f.Out)
    else if (f.Mode = 'R') and f.Dirty then
      FFileAdapter.WriteFile(f.Name, f.Data);
  except
    on E: EBasicFS do
    begin
      FileError(E.Code);
      Result := False;
    end;
  end;
  f.Free;
end;

procedure TBasic.CloseAllFiles;
var
  n: Integer;
begin
  for n := 1 to MaxFiles do
    CloseFile(n);
end;

{ CLOSE [#]n [, [#]n ...] }
procedure TBasic.CmdClose(const cStmt: TStmt);
var
  parts: TTokenListArray;
  i, n: Integer;
  v: TValue;
begin
  if Length(cStmt) < 2 then
  begin
    CloseAllFiles;
    Exit;
  end;
  parts := SplitTopLevel(SliceTokens(cStmt, 1, Length(cStmt)));
  for i := 0 to High(parts) do
  begin
    v := EvalFirst(WithoutFileHash(parts[i]));
    n := FileNumber(v);
    if n = 0 then
      Exit;
    CloseFile(n);
  end;
end;

{ ---------------------------------------------------------------- reading sequential files }

{ the next INPUT# item as text; False at the end of the file }
function TBasic.ReadInputItem(f: TOpenFile; out item: AnsiString): Boolean;
var
  d: AnsiString;
  len, qs, st: Integer;
begin
  Result := False;
  d := f.Data;
  len := Length(d);
  while (f.Pos < len) and (d[f.Pos + 1] in [' ', #9, #13, #10]) do
    Inc(f.Pos);
  if (f.Pos >= len) or (Ord(d[f.Pos + 1]) = 26) then
    Exit;
  if d[f.Pos + 1] = '"' then
  begin
    Inc(f.Pos);
    qs := f.Pos;
    while (f.Pos < len) and (d[f.Pos + 1] <> '"') do
      Inc(f.Pos);
    item := Copy(d, qs + 1, f.Pos - qs);
    Inc(f.Pos);
    while (f.Pos < len) and (d[f.Pos + 1] = ' ') do
      Inc(f.Pos);
  end
  else
  begin
    st := f.Pos;
    while (f.Pos < len) and (not (d[f.Pos + 1] in [',', #13, #10])) do
      Inc(f.Pos);
    item := Copy(d, st + 1, f.Pos - st);
  end;
  { consume the delimiter }
  if f.Pos < len then
  begin
    if d[f.Pos + 1] = ',' then
      Inc(f.Pos)
    else if d[f.Pos + 1] = #13 then
    begin
      Inc(f.Pos);
      if (f.Pos < len) and (d[f.Pos + 1] = #10) then
        Inc(f.Pos);
    end
    else if d[f.Pos + 1] = #10 then
      Inc(f.Pos);
  end;
  Result := True;
end;

function TBasic.ReadLineFrom(f: TOpenFile; out line: AnsiString): Boolean;
var
  d: AnsiString;
  len, st: Integer;
begin
  d := f.Data;
  len := Length(d);
  if f.Pos >= len then
  begin
    Result := False;
    Exit;
  end;
  st := f.Pos;
  while (f.Pos < len) and (d[f.Pos + 1] <> #13) and (d[f.Pos + 1] <> #10) do
    Inc(f.Pos);
  line := Copy(d, st + 1, f.Pos - st);
  if f.Pos < len then
  begin
    if d[f.Pos + 1] = #13 then
    begin
      Inc(f.Pos);
      if (f.Pos < len) and (d[f.Pos + 1] = #10) then
        Inc(f.Pos);
    end
    else if d[f.Pos + 1] = #10 then
      Inc(f.Pos);
  end;
  Result := True;
end;

{ INPUT #n, var [, var ...] }
procedure TBasic.CmdInputFile(const cStmt: TStmt);
var
  sp: TSplitFile;
  f: TOpenFile;
  vars: TTokenList;
  i: Integer;
  item: AnsiString;
begin
  sp := SplitFileNumber(cStmt);
  f := GetFile(sp.num, 'I');
  if (f = nil) or FStopRun then
    Exit;
  SetLength(vars, 0);
  for i := 0 to High(sp.rest) do
    if IsTokenVariable(sp.rest[i].tok) then
    begin
      SetLength(vars, Length(vars) + 1);
      vars[High(vars)] := sp.rest[i];
    end;
  for i := 0 to High(vars) do
  begin
    if not ReadInputItem(f, item) then
    begin
      ReportError('', 62);
      Exit;
    end;
    if VarIsString(vars[i]) then
      SaveVar(vars[i], StrV(ClipString(item)))
    else
      SaveVar(vars[i], NumV(ValOf(item)));
  end;
end;

{ LINE INPUT ["prompt";] var$   and   LINE INPUT #n, var$ }
procedure TBasic.CmdLineInput(const cStmt: TStmt);
var
  toks: TTokenList;
  line: AnsiString;
  vt: TToken;
  haveVt: Boolean;
  sp: TSplitFile;
  f: TOpenFile;
  noNewline: Boolean;
  k: Integer;
begin
  if (Length(cStmt) < 2) or (cStmt[1].tok <> 133) then
  begin
    ReportError('LINE graphics are not supported', 5);
    Exit;
  end;
  toks := SliceTokens(cStmt, 2, Length(cStmt));
  haveVt := False;
  if (Length(toks) > 0) and (toks[0].tok = ttFileHash) then
  begin
    sp := SplitFileNumber(SliceTokens(cStmt, 1, Length(cStmt)));
    f := GetFile(sp.num, 'I');
    if (f = nil) or FStopRun then
      Exit;
    if Length(sp.rest) > 0 then
    begin
      vt := sp.rest[0];
      haveVt := True;
    end;
    if not ReadLineFrom(f, line) then
    begin
      ReportError('', 62);
      Exit;
    end;
  end
  else
  begin
    { LINE INPUT ;"prompt";A$ keeps the cursor on the same line after the entry }
    noNewline := (Length(toks) > 0) and (toks[0].tok = ttArgSeparator) and (toks[0].sarg = ';');
    if noNewline then
      toks := SliceTokens(toks, 1, Length(toks));
    k := 0;
    if (Length(toks) > 0) and (toks[0].tok = ttStringLiteral) then
    begin
      OutputString(toks[0].sarg);
      k := 1;
      if (Length(toks) > 1) and (toks[1].tok = ttArgSeparator) then
        k := 2;
    end;
    if (k < Length(toks)) and IsTokenVariable(toks[k].tok) then
    begin
      vt := toks[k];
      haveVt := True;
    end
    else
    begin
      ReportError('Syntax error in LINE INPUT', 2);
      Exit;
    end;
    line := GetInputLine;
    EndInputLine(noNewline);
  end;
  if (not haveVt) or (not IsTokenVariable(vt.tok)) then
  begin
    ReportError('Syntax error in LINE INPUT', 2);
    Exit;
  end;
  if not VarIsString(vt) then
  begin
    ReportError('Type mismatch', 13);
    Exit;
  end;
  SaveVar(vt, StrV(ClipString(line)));
end;

{ EOF(n) LOC(n) LOF(n) }
function TBasic.FileFunction(token: Integer; const args: TValueArray): Double;
var
  f: TOpenFile;
  size: Int64;
  a0: TValue;
begin
  Result := 0;
  if Length(args) > 0 then
    a0 := args[0]
  else
  begin
    a0 := NumV(0);
    a0.Kind := vkMark;
  end;
  f := GetFile(a0, '');
  if f = nil then
    Exit;
  if (f.Mode = 'I') or (f.Mode = 'R') then
    size := Length(f.Data)
  else
    size := Length(f.Base) + Length(f.Out);
  case token of
    $FFA5:    // LOF
      if f.Dev <> '' then Result := 0 else Result := size;
    $FFA4:    // LOC
      begin
        if f.Mode = 'R' then
          Result := f.RecNum
        else if f.Mode = 'I' then
          Result := Ceil(f.Pos / 128)
        else
          Result := Ceil(size / 128);
      end;
  else        // EOF
    if f.Mode = 'I' then
    begin
      if f.Pos >= Length(f.Data) then Result := -1 else Result := 0;
    end
    else if f.Mode = 'R' then
    begin
      if Int64(f.RecNum) * f.RecLen >= Length(f.Data) then Result := -1 else Result := 0;
    end
    else
      ReportError('', 54);
  end;
end;

{ ---------------------------------------------------------------- keyboard }

function TBasic.ReadKey(blocking: Boolean): AnsiString;
var
  line: AnsiString;
  t0: QWord;
begin
  if Length(FKeyBuffer) > 0 then
  begin
    Result := FKeyBuffer[1];
    Delete(FKeyBuffer, 1, 1);
    Exit;
  end;
  if FTerm.HasKeys then
  begin
    if FTerm.KeysAvailable then
    begin
      Result := FTerm.GetKey;
      Exit;
    end;
    if not blocking then
    begin
      { let other sessions (and the socket this key will arrive on) run }
      IdleMs(1);
      Result := '';
      Exit;
    end;
    t0 := GetTickCount64;
    try
      Result := FTerm.GetKey;
    finally
      Inc(FWaitedMs, Int64(GetTickCount64 - t0));
    end;
    Exit;
  end;
  { line based terminal: no key events, only whole lines }
  if (not blocking) and (not FTerm.InputAvailable) then
  begin
    IdleMs(1);
    Result := '';
    Exit;
  end;
  line := GetInputLine;
  FKeyBuffer := line + #13;
  Result := FKeyBuffer[1];
  Delete(FKeyBuffer, 1, 1);
end;

{ INPUT$(n [, #file]) }
function TBasic.InputDollar(const args: TValueArray): AnsiString;
var
  n, i: Integer;
  f: TOpenFile;
begin
  Result := '';
  if (Length(args) < 1) or (args[0].Kind <> vkNum) then
  begin
    ReportError('Type mismatch', 13);
    Exit;
  end;
  n := Trunc(JsRound(args[0].N));
  if (n < 1) or (n > MaxStr) then
  begin
    ReportError('Illegal function call', 5);
    Exit;
  end;
  if Length(args) > 1 then
  begin
    f := GetFile(args[1], 'IR');
    if f = nil then
      Exit;
    if f.Mode = 'R' then
    begin
      ReportError('', 54);
      Exit;
    end;
    if f.Pos + n > Length(f.Data) then
    begin
      ReportError('', 62);
      Exit;
    end;
    Result := Copy(f.Data, f.Pos + 1, n);
    Inc(f.Pos, n);
    Exit;
  end;
  for i := 1 to n do
    Result := Result + ReadKey(True);
end;

{ ---------------------------------------------------------------- random access files }

function TBasic.VarKey(const vt: TToken): AnsiString;
var
  ix: TValueArray;
  i: Integer;
begin
  Result := IntToStr(TableIndex(vt)) + ':' + vt.sarg;
  if vt.hasDims then
  begin
    ix := EvalToArray(EvalTokens(vt.dims));
    Result := Result + '(';
    for i := 0 to High(ix) do
    begin
      if i > 0 then Result := Result + ',';
      if ix[i].Kind = vkNum then Result := Result + JsStr(ix[i].N) else Result := Result + ix[i].S;
    end;
    Result := Result + ')';
  end;
end;

{ FIELD [#]n, w AS var$ [, w AS var$ ...] }
procedure TBasic.CmdField(const cStmt: TStmt);
var
  parts: TTokenListArray;
  fv, wv: TValue;
  f: TOpenFile;
  offset, i, j, asI, w: Integer;
  seg: TTokenList;
  vt: TToken;
  fd: TFieldDef;
begin
  parts := SplitTopLevel(SliceTokens(cStmt, 1, Length(cStmt)));
  fv := EvalFirst(WithoutFileHash(parts[0]));
  f := GetFile(fv, 'R');
  if f = nil then
    Exit;
  offset := 0;
  for i := 1 to High(parts) do
  begin
    seg := parts[i];
    asI := -1;
    for j := 0 to High(seg) do
      if IsTokenVariable(seg[j].tok) and (seg[j].sarg = 'AS') and (not seg[j].hasDims) then
      begin
        asI := j;
        Break;
      end;
    if (asI < 1) or (asI + 1 >= Length(seg)) or (not IsTokenVariable(seg[asI + 1].tok)) then
    begin
      ReportError('Syntax error in FIELD', 2);
      Exit;
    end;
    vt := seg[asI + 1];
    wv := EvalFirst(SliceTokens(seg, 0, asI));
    if (wv.Kind <> vkNum) or (wv.N < 0) then
    begin
      ReportError('Illegal function call', 5);
      Exit;
    end;
    w := Trunc(JsRound(wv.N));
    if w > MaxStr then
    begin
      ReportError('', 15);       // String too long
      Exit;
    end;
    if offset + w > f.RecLen then
    begin
      ReportError('', 50);
      Exit;
    end;
    fd.Key := VarKey(vt);
    fd.Tok := CloneToken(vt);
    fd.Offset := offset;
    fd.Width := w;
    SetLength(f.Fields, Length(f.Fields) + 1);
    f.Fields[High(f.Fields)] := fd;
    SaveVar(vt, StrV(Copy(f.Buf, offset + 1, w)));
    Inc(offset, w);
  end;
end;

{ LSET / RSET var$ = expr }
procedure TBasic.CmdLset(const cStmt: TStmt; right: Boolean);
var
  vt: TToken;
  val: TValue;
  key, str: AnsiString;
  hitFile: TOpenFile;
  hitField: TFieldDef;
  hit: Boolean;
  n, j: Integer;
  cur: TValue;
  len: Integer;

  function Fit(const s: AnsiString; w: Integer): AnsiString;
  begin
    if Length(s) >= w then
      Result := Copy(s, 1, w)
    else if right then
      Result := StringOfChar(' ', w - Length(s)) + s
    else
      Result := s + StringOfChar(' ', w - Length(s));
  end;

begin
  if (Length(cStmt) < 3) or (not IsTokenVariable(cStmt[1].tok)) or (cStmt[2].tok <> 231) then
  begin
    ReportError('Syntax error in LSET/RSET', 2);
    Exit;
  end;
  vt := cStmt[1];
  val := EvalFirst(SliceTokens(cStmt, 3, Length(cStmt)));
  if FStopRun then
    Exit;
  if val.Kind <> vkStr then
  begin
    ReportError('Type mismatch', 13);
    Exit;
  end;
  key := VarKey(vt);
  hit := False;
  hitFile := nil;
  for n := 1 to MaxFiles do
    if FFiles[n] <> nil then
      for j := 0 to High(FFiles[n].Fields) do
        if FFiles[n].Fields[j].Key = key then
        begin
          hit := True;
          hitFile := FFiles[n];
          hitField := FFiles[n].Fields[j];
        end;
  if hit then
  begin
    str := Fit(val.S, hitField.Width);
    hitFile.Buf := Copy(hitFile.Buf, 1, hitField.Offset) + str +
      Copy(hitFile.Buf, hitField.Offset + hitField.Width + 1, Length(hitFile.Buf));
    SaveVar(vt, StrV(str));
  end
  else
  begin
    cur := GetVar(vt, []);
    if (cur.Kind = vkStr) and (Length(cur.S) > 0) then
      len := Length(cur.S)
    else
      len := Length(val.S);
    SaveVar(vt, StrV(Fit(val.S, len)));
  end;
end;

{ GET [#]n [, record]   PUT [#]n [, record] }
procedure TBasic.CmdGetPut(const cStmt: TStmt; isPut: Boolean);
var
  parts: TTokenListArray;
  fv, rv: TValue;
  f: TOpenFile;
  rec, off, i: Integer;
  d, chunk: AnsiString;
  maxLen: Int64;
begin
  parts := SplitTopLevel(SliceTokens(cStmt, 1, Length(cStmt)));
  fv := EvalFirst(WithoutFileHash(parts[0]));
  f := GetFile(fv, 'R');
  if f = nil then
    Exit;
  rec := f.RecNum + 1;
  if (Length(parts) > 1) and (Length(parts[1]) > 0) then
  begin
    rv := EvalFirst(parts[1]);
    if (rv.Kind <> vkNum) or (JsRound(rv.N) < 1) or (JsRound(rv.N) > 16777215) then
    begin
      ReportError('', 63);
      Exit;
    end;
    rec := Trunc(JsRound(rv.N));
  end;
  off := (rec - 1) * f.RecLen;
  if isPut then
  begin
    maxLen := Length(f.Data);
    if off + f.RecLen > maxLen then
      maxLen := off + f.RecLen;
    if FileTooBig(maxLen) then
    begin
      ReportError('', 61);     // Disk full
      Exit;
    end;
    d := f.Data;
    if Length(d) < off then
      d := d + StringOfChar(#0, off - Length(d));
    f.Data := Copy(d, 1, off) + f.Buf + Copy(d, off + f.RecLen + 1, Length(d));
    f.Dirty := True;
  end
  else
  begin
    chunk := Copy(f.Data, off + 1, f.RecLen);
    if Length(chunk) < f.RecLen then
      chunk := chunk + StringOfChar(' ', f.RecLen - Length(chunk));
    f.Buf := chunk;
    for i := 0 to High(f.Fields) do
      SaveVar(f.Fields[i].Tok, StrV(Copy(f.Buf, f.Fields[i].Offset + 1, f.Fields[i].Width)));
  end;
  f.RecNum := rec;
end;

{ MKI$ MKS$ MKD$ CVI CVS CVD }
function TBasic.BinaryConvert(token: Integer; const args: TValueArray): TValue;
var
  a: TValue;
  isMk, ovf: Boolean;
  need: Integer;
  r: AnsiString;
begin
  Result := NumV(0);
  if Length(args) <> 1 then
  begin
    ReportError('Syntax error', 2);
    Exit;
  end;
  a := args[0];
  isMk := token >= $FD84;
  if isMk and ((a.Kind <> vkNum) or IsNan(a.N)) then
  begin
    ReportError('Type mismatch', 13);
    Result := StrV('');
    Exit;
  end;
  if (not isMk) and (a.Kind <> vkStr) then
  begin
    ReportError('Type mismatch', 13);
    Exit;
  end;
  case token of
    $FD81: need := 2;
    $FD82: need := 4;
    $FD83: need := 8;
  else
    need := 0;
  end;
  if (not isMk) and (Length(a.S) < need) then
  begin
    ReportError('Illegal function call', 5);
    Exit;
  end;
  ovf := False;
  case token of
    $FD84:    // MKI$
      begin
        if (JsRound(a.N) < -32768) or (JsRound(a.N) > 32767) then
        begin
          ReportError('Overflow', 6);
          Result := StrV('');
          Exit;
        end;
        Result := StrV(Mki(a.N));
        Exit;
      end;
    $FD85: r := Mks(a.N, ovf);
    $FD86: r := Mkd(a.N, ovf);
    $FD81: begin Result := NumV(Cvi(a.S)); Exit; end;
    $FD82: begin Result := NumV(Cvs(a.S)); Exit; end;
  else
    begin
      Result := NumV(Cvd(a.S));
      Exit;
    end;
  end;
  if ovf then
  begin
    ReportError('Overflow', 6);
    Result := StrV('');
    Exit;
  end;
  Result := StrV(r);
end;

{ ---------------------------------------------------------------- program files }

{ GW-BASIC adds .BAS when a program file name has no extension }
function TBasic.ProgramName(const name: AnsiString): AnsiString;
var
  i: Integer;
begin
  { an extension is a dot followed by characters that are neither / \ nor . until the end }
  i := Length(name);
  while (i > 0) and (not (name[i] in ['.', '/', '\'])) do
    Dec(i);
  if (i > 0) and (name[i] = '.') then
    Result := name
  else
    Result := name + '.BAS';
end;

{ read a program file into the program (merge: keep the lines already there) }
function TBasic.LoadProgram(const v: TValue; merge: Boolean): Boolean;
var
  text: AnsiString;
begin
  Result := False;
  if v.Kind <> vkStr then
  begin
    ReportError('Type mismatch', 13);
    Exit;
  end;
  try
    text := FFileAdapter.ReadFile(ProgramName(v.S));
  except
    on E: EBasicFS do
    begin
      FileError(E.Code);
      Exit;
    end;
  end;
  if FileTooBig(Length(text)) then
  begin
    ReportError('', 57);
    Exit;
  end;
  Result := LoadProgramText(text, merge);
end;

{ Load program text (numbered lines) given as a string.  This is how a host loads a program
  without a file adapter, e.g. for a locked session.  merge keeps the lines already in the
  program.  Returns False (after reporting the error) if a line cannot be loaded. }
function TBasic.LoadProgramText(const textIn: AnsiString; merge: Boolean): Boolean;
var
  text, cstr: AnsiString;
  wasProtected: Boolean;
  lines: TStringList;
  i: Integer;
  cTokens: TTokenList;
  parsed: TProgramLine;
begin
  Result := False;
  text := textIn;
  FStopRun := False;     // an earlier error must not make the load give up at once
  { a program saved by GW-BASIC without ,A is tokenized: turn it back into program text }
  wasProtected := False;
  if IsProtectedProgram(text) then
  begin
    if merge then
    begin
      ReportError('', 54);
      Exit;
    end;
    text := Unprotect(text);
    wasProtected := True;
  end;
  if IsBinaryProgram(text) then
  begin
    if merge then
    begin
      ReportError('', 54);       // GW-BASIC only merges ASCII files
      Exit;
    end;
    try
      text := Detokenize(text);
    except
      on E: EBinaryProgram do
      begin
        ReportError('', 54);     // damaged or unknown program file
        Exit;
      end;
    end;
  end;
  if not merge then
  begin
    SetLength(FProgram, 0);
    FProtectedProgram := wasProtected;
  end;
  FHaveContState := False;
  lines := TStringList.Create;
  try
    SplitLines(text, lines);
    for i := 0 to lines.Count - 1 do
    begin
      cstr := Trim(StringReplace(lines[i], #26, '', [rfReplaceAll]));
      if Length(cstr) = 0 then
        Continue;
      if (FLimits.MaxLineLength > 0) and (Length(cstr) > FLimits.MaxLineLength) then
      begin
        FCurrentLine := -1;
        ReportError('', 23);
        Exit;
      end;
      cTokens := TokenizeLine(cstr);
      if FStopRun then
        Exit;
      parsed := ParseLine(cTokens);
      if parsed.number < 0 then
      begin
        ReportError('', 66);
        Exit;
      end;
      if Length(parsed.stmts) > 1 then
      begin
        AddLine(parsed);
        if FStopRun then
          Exit;      // for instance the program is longer than limits.maxProgramLines
      end
      else
        DeleteLine(parsed.number);
    end;
  finally
    lines.Free;
  end;
  Result := True;
end;

{ split on CR LF, LF or CR }
procedure SplitLines(const text: AnsiString; lines: TStringList);
var
  i, st, n: Integer;
begin
  n := Length(text);
  st := 1;
  i := 1;
  while i <= n do
  begin
    if text[i] = #13 then
    begin
      lines.Add(Copy(text, st, i - st));
      if (i < n) and (text[i + 1] = #10) then
        Inc(i);
      st := i + 1;
    end
    else if text[i] = #10 then
    begin
      lines.Add(Copy(text, st, i - st));
      st := i + 1;
    end;
    Inc(i);
  end;
  lines.Add(Copy(text, st, n));
end;

{ LOAD "file" [, R] }
procedure TBasic.CmdLoad(const cStmt: TStmt);
var
  parts: TTokenListArray;
  name: TValue;
  keepOpen: Boolean;
begin
  parts := SplitTopLevel(SliceTokens(cStmt, 1, Length(cStmt)));
  name := EvalFirst(parts[0]);
  keepOpen := (Length(parts) > 1) and (Length(parts[1]) > 0) and (parts[1][0].sarg = 'R');
  if FStopRun then
    Exit;
  CmdClear(keepOpen);
  LoadProgram(name, False);
  FStopRun := True;       // LOAD ends a running program
end;

{ RUN "file" [, R] }
procedure TBasic.CmdRunFile(const cStmt: TStmt);
var
  parts: TTokenListArray;
  name: TValue;
  keepOpen: Boolean;
begin
  parts := SplitTopLevel(SliceTokens(cStmt, 1, Length(cStmt)));
  name := EvalFirst(parts[0]);
  keepOpen := (Length(parts) > 1) and (Length(parts[1]) > 0) and (parts[1][0].sarg = 'R');
  if FStopRun then
    Exit;
  CmdClear(keepOpen);
  if LoadProgram(name, False) then
    CmdRun(-1, keepOpen)
  else
    FStopRun := True;
end;

{ SAVE "file" [, A | B | P]
    ,A  program text          ,B  GW-BASIC's tokenized format (our extension, GW-BASIC has no ,B)
    ,P  protected (encrypted) tokenized program
    no flag: whatever the save format option says (text by default) }
procedure TBasic.CmdSave(const cStmt: TStmt);
var
  parts: TTokenListArray;
  name: TValue;
  flag: AnsiString;
  protect, binary: Boolean;
  lines: TNameList;
  prog: TProgLines;
  i, p: Integer;
  data, l: AnsiString;
begin
  parts := SplitTopLevel(SliceTokens(cStmt, 1, Length(cStmt)));
  name := EvalFirst(parts[0]);
  if FStopRun then
    Exit;
  if name.Kind <> vkStr then
  begin
    ReportError('Type mismatch', 13);
    Exit;
  end;
  flag := '';
  if (Length(parts) > 1) and (Length(parts[1]) > 0) then
    flag := UpperCase(parts[1][0].sarg);
  protect := flag = 'P';
  binary := protect or (flag = 'B') or ((flag <> 'A') and (FSaveFormat = sfBinary));
  if FProtectedProgram and (not protect) then
  begin
    ReportError('', 5);        // a protected program can only be saved protected
    Exit;
  end;
  lines := ListLines(0, 999999, True);
  if binary then
  begin
    SetLength(prog, Length(lines));
    for i := 0 to High(lines) do
    begin
      l := lines[i];
      p := 1;
      while (p <= Length(l)) and IsDigitCh(l[p]) do
        Inc(p);
      prog[i].number := StrToInt(Copy(l, 1, p - 1));
      if (p <= Length(l)) and (l[p] = ' ') then
        Inc(p);
      prog[i].text := Copy(l, p, Length(l));
    end;
    try
      data := Tokenize(prog);
    except
      on E: EBinaryProgram do
      begin
        ReportError(E.Message, -1);       // a constant that does not fit
        Exit;
      end;
    end;
    if protect then
      data := BasicBinary.Protect(data);
  end
  else
  begin
    data := '';
    for i := 0 to High(lines) do
      data := data + lines[i] + #13#10;
  end;
  try
    FFileAdapter.WriteFile(ProgramName(name.S), data);
  except
    on E: EBasicFS do
      FileError(E.Code);
  end;
end;

{ MERGE "file" }
procedure TBasic.CmdMerge(const cStmt: TStmt);
var
  name: TValue;
begin
  name := EvalFirst(SliceTokens(cStmt, 1, Length(cStmt)));
  if FStopRun then
    Exit;
  LoadProgram(name, True);
end;

{ COMMON var [, var ...] (names are remembered for CHAIN) }
procedure TBasic.CmdCommon(const cStmt: TStmt);
var
  i: Integer;
begin
  for i := 1 to High(cStmt) do
    if IsTokenVariable(cStmt[i].tok) then
    begin
      SetLength(FCommonVars, Length(FCommonVars) + 1);
      FCommonVars[High(FCommonVars)] := cStmt[i];
    end;
end;

{ CHAIN [MERGE] "file" [, [line] [, ALL]] }
procedure TBasic.CmdChain(const cStmt: TStmt);
var
  t: TTokenList;
  merge, all, fromDirect: Boolean;
  parts: TTokenListArray;
  name, lineV: TValue;
  haveLine: Boolean;
  kept: array of TVarEntry;
  keptTbl: array of Integer;
  keptName: array of AnsiString;
  i, tbl, idx: Integer;
  e: TVarEntry;
begin
  t := SliceTokens(cStmt, 1, Length(cStmt));
  merge := False;
  if (Length(t) > 0) and (t[0].tok = 189) then
  begin
    merge := True;
    t := SliceTokens(t, 1, Length(t));
  end;
  parts := SplitTopLevel(t);
  name := EvalFirst(parts[0]);
  haveLine := False;
  if (Length(parts) > 1) and (Length(parts[1]) > 0) then
  begin
    lineV := EvalFirst(parts[1]);
    haveLine := True;
  end;
  all := (Length(parts) > 2) and (Length(parts[2]) > 0) and (parts[2][0].sarg = 'ALL');
  if FStopRun then
    Exit;
  { remember the variables that survive the chain }
  SetLength(kept, 0);
  if not all then
    for i := 0 to High(FCommonVars) do
    begin
      tbl := TableIndex(FCommonVars[i]);
      if tbl < 0 then Continue;
      e := FVars[tbl].Find(FCommonVars[i].sarg);
      if e <> nil then
      begin
        SetLength(kept, Length(kept) + 1);
        SetLength(keptTbl, Length(kept));
        SetLength(keptName, Length(kept));
        kept[High(kept)] := TVarEntry.Create;
        kept[High(kept)].CopyFrom(e);
        keptTbl[High(kept)] := tbl;
        keptName[High(kept)] := FCommonVars[i].sarg;
      end;
    end;
  try
    if not LoadProgram(name, merge) then
      Exit;
    if all then
    begin
      { keep every variable, only the control state is reset }
      SetLength(FWhileStack, 0);
      SetLength(FForStack, 0);
      SetLength(FGosubStack, 0);
    end
    else
    begin
      CmdClear(True);
      for i := 0 to High(kept) do
        FVars[keptTbl[i]].GetOrCreate(keptName[i]).CopyFrom(kept[i]);
    end;
    idx := 0;
    if haveLine then
    begin
      if lineV.Kind = vkNum then
        idx := FindLine(Trunc(lineV.N))
      else
        idx := -1;
      if idx < 0 then
      begin
        ReportError('Undefined line number', 8);
        Exit;
      end;
    end;
    if Length(FProgram) = 0 then
    begin
      FStopRun := True;
      Exit;
    end;
    { continue with the new program (same as a GOTO into it) }
    fromDirect := FLineIdx = -1;
    FLineIdx := idx;
    FStatementIdx := 1;
    SetLength(FCondStack, 0);
    FIgnoreRemainderOfLine := True;
    if fromDirect then
      FDirectJump := True;
  finally
    for i := 0 to High(kept) do
      kept[i].Free;
  end;
end;

{ ---------------------------------------------------------------- FILES, KILL, NAME }

{ does a DOS style pattern (* and ?) match the name, ignoring case }
function WildMatch(const pat, name: AnsiString): Boolean;
  function M(pi, ni: Integer): Boolean;
  begin
    if pi > Length(pat) then
    begin
      Result := ni > Length(name);
      Exit;
    end;
    if pat[pi] = '*' then
    begin
      Result := M(pi + 1, ni) or ((ni <= Length(name)) and M(pi, ni + 1));
      Exit;
    end;
    if ni > Length(name) then
    begin
      Result := False;
      Exit;
    end;
    Result := ((pat[pi] = '?') or (UpCase(pat[pi]) = UpCase(name[ni]))) and M(pi + 1, ni + 1);
  end;
begin
  Result := M(1, 1);
end;

function TBasic.MatchingFiles(const pat: AnsiString): TNameList;
var
  names: TNameList;
  i, n, j: Integer;
  tmp: AnsiString;
begin
  SetLength(Result, 0);
  try
    names := FFileAdapter.List;
  except
    on E: EBasicFS do
    begin
      FileError(E.Code);
      Exit;
    end;
  end;
  n := 0;
  SetLength(Result, Length(names));
  for i := 0 to High(names) do
    if (pat = '') or WildMatch(pat, names[i]) then
    begin
      Result[n] := names[i];
      Inc(n);
    end;
  SetLength(Result, n);
  { sort by upper case name }
  for i := 1 to n - 1 do
  begin
    tmp := Result[i];
    j := i - 1;
    while (j >= 0) and (UpperCase(Result[j]) > UpperCase(tmp)) do
    begin
      Result[j + 1] := Result[j];
      Dec(j);
    end;
    Result[j + 1] := tmp;
  end;
end;

{ FILES ["pattern"] }
procedure TBasic.CmdFiles(const cStmt: TStmt);
var
  pat: TValue;
  names: TNameList;
  width, perLine, i: Integer;
  line: AnsiString;
begin
  pat := StrV('');
  if Length(cStmt) > 1 then
  begin
    pat := EvalFirst(SliceTokens(cStmt, 1, Length(cStmt)));
    if pat.Kind <> vkStr then
    begin
      ReportError('Type mismatch', 13);
      Exit;
    end;
  end;
  names := MatchingFiles(pat.S);
  if FStopRun then
    Exit;
  if Length(names) = 0 then
  begin
    ReportError('', 53);
    Exit;
  end;
  width := 0;
  for i := 0 to High(names) do
    if Length(names[i]) > width then
      width := Length(names[i]);
  Inc(width, 2);
  perLine := 80 div width;
  if perLine < 1 then perLine := 1;
  line := '';
  for i := 0 to High(names) do
  begin
    line := line + names[i] + StringOfChar(' ', width - Length(names[i]));
    if (((i + 1) mod perLine) = 0) or (i = High(names)) then
    begin
      OutputString(line + #13#10);
      line := '';
    end;
  end;
end;

{ KILL "file" (wildcards allowed) }
procedure TBasic.CmdKill(const cStmt: TStmt);
var
  pat: TValue;
  names: TNameList;
  i: Integer;
begin
  pat := EvalFirst(SliceTokens(cStmt, 1, Length(cStmt)));
  if pat.Kind <> vkStr then
  begin
    ReportError('Type mismatch', 13);
    Exit;
  end;
  if (Pos('*', pat.S) > 0) or (Pos('?', pat.S) > 0) then
    names := MatchingFiles(pat.S)
  else
  begin
    SetLength(names, 1);
    names[0] := pat.S;
  end;
  if FStopRun then
    Exit;
  if Length(names) = 0 then
  begin
    ReportError('', 53);
    Exit;
  end;
  for i := 0 to High(names) do
  begin
    try
      FFileAdapter.Remove(names[i]);
    except
      on E: EBasicFS do
      begin
        FileError(E.Code);
        Exit;
      end;
    end;
  end;
end;

{ NAME "old" AS "new" }
procedure TBasic.CmdName(const cStmt: TStmt);
var
  t: TTokenList;
  asIdx, i: Integer;
  fromV, toV: TValue;
begin
  t := SliceTokens(cStmt, 1, Length(cStmt));
  asIdx := -1;
  for i := 0 to High(t) do
    if IsTokenVariable(t[i].tok) and (t[i].sarg = 'AS') then
    begin
      asIdx := i;
      Break;
    end;
  if asIdx < 1 then
  begin
    ReportError('Syntax error in NAME', 2);
    Exit;
  end;
  fromV := EvalFirst(SliceTokens(t, 0, asIdx));
  toV := EvalFirst(SliceTokens(t, asIdx + 1, Length(t)));
  if (fromV.Kind <> vkStr) or (toV.Kind <> vkStr) then
  begin
    ReportError('Type mismatch', 13);
    Exit;
  end;
  try
    FFileAdapter.Rename(fromV.S, toV.S);
  except
    on E: EBasicFS do
      FileError(E.Code);
  end;
end;
