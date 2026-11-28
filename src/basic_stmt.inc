{ SPDX-License-Identifier: GPL-3.0-or-later }
{ basic_stmt.inc - statement execution.  Part of unit Basic. }

{ ---------------------------------------------------------------- helpers }

{ evaluate a token list; the result still holds separators }
function TBasic.EvalTokens(const toks: TTokenList): TValueArray;
var
  rpn: TTokenList;
begin
  rpn := ParseExpression(toks);
  Result := EvaluateExpression(rpn, []);
end;

{ evaluate an expression list, dropping the separators; the types of the values are left in
  FLastValueTypes }
function TBasic.EvalList(const toks: TTokenList): TValueArray;
var
  r: TValueArray;
  i, n: Integer;
begin
  SetLength(Result, 0);
  FLastValueTypes := '';
  if Length(toks) = 0 then
    Exit;
  r := EvalTokens(toks);
  SetLength(Result, Length(r));
  n := 0;
  for i := 0 to High(r) do
    if (r[i].Kind = vkNum) or (r[i].Kind = vkStr) then
    begin
      Result[n] := r[i];
      if i < Length(FLastTypes) then
        FLastValueTypes := FLastValueTypes + FLastTypes[i + 1]
      else
        FLastValueTypes := FLastValueTypes + 's';
      Inc(n);
    end;
  SetLength(Result, n);
end;

{ the first value of an expression list, or an "undefined" value }
function TBasic.EvalFirst(const toks: TTokenList): TValue;
var
  r: TValueArray;
begin
  r := EvalList(toks);
  if Length(r) > 0 then
    Result := r[0]
  else
  begin
    Result := NumV(0);
    Result.Kind := vkMark;
  end;
end;

function TBasic.SliceTokens(const t: TTokenList; fromI, toI: Integer): TTokenList;
var
  i: Integer;
begin
  if fromI < 0 then fromI := 0;
  if toI > Length(t) then toI := Length(t);
  if toI < fromI then toI := fromI;
  SetLength(Result, toI - fromI);
  for i := fromI to toI - 1 do
    Result[i - fromI] := t[i];
end;

{ split tokens at top level commas/semicolons }
function TBasic.SplitTopLevel(const tokens: TTokenList): TTokenListArray;
var
  depth, i: Integer;
  tk: TToken;
begin
  SetLength(Result, 1);
  depth := 0;
  for i := 0 to High(tokens) do
  begin
    tk := tokens[i];
    if IsTokenOpen(tk.tok) then
      Inc(depth)
    else if IsTokenClose(tk.tok) then
      Dec(depth);
    if (depth = 0) and (tk.tok = ttArgSeparator) then
      SetLength(Result, Length(Result) + 1)
    else
    begin
      SetLength(Result[High(Result)], Length(Result[High(Result)]) + 1);
      Result[High(Result)][High(Result[High(Result)])] := tk;
    end;
  end;
end;

{ split a PRINT item list at its top level separators into expression and separator entries }
function TBasic.SplitPrintItems(const tokens: TTokenList): TPrintEntryArray;
var
  cur: TTokenList;
  depth, i: Integer;
  tk: TToken;
  e: TPrintEntry;

  procedure AddEntry(const x: TPrintEntry);
  begin
    SetLength(Result, Length(Result) + 1);
    Result[High(Result)] := x;
  end;

begin
  SetLength(Result, 0);
  SetLength(cur, 0);
  depth := 0;
  for i := 0 to High(tokens) do
  begin
    tk := tokens[i];
    if IsTokenOpen(tk.tok) then
      Inc(depth)
    else if IsTokenClose(tk.tok) then
      Dec(depth);
    if (depth = 0) and (tk.tok = ttArgSeparator) then
    begin
      if Length(cur) > 0 then
      begin
        e.isSep := False;
        e.expr := cur;
        AddEntry(e);
        SetLength(cur, 0);
      end;
      e.isSep := True;
      e.sep := tk;
      SetLength(e.expr, 0);
      AddEntry(e);
    end
    else
    begin
      SetLength(cur, Length(cur) + 1);
      cur[High(cur)] := tk;
    end;
  end;
  if Length(cur) > 0 then
  begin
    e.isSep := False;
    e.expr := cur;
    AddEntry(e);
  end;
end;

{ ---------------------------------------------------------------- INPUT }

procedure TBasic.AskRandomSeed(out seed: Double);
var
  inDone: Boolean;
  inStr: AnsiString;
  v: Double;
begin
  inDone := False;
  seed := 0;
  while not inDone do
  begin
    OutputString('Random number seed (-32768 to 32767)? ');
    inStr := Trim(GetInputLine);
    EndInputLine(False);
    if Length(inStr) > 0 then
    begin
      if ParseJsNumberSigned(inStr, v) then
      begin
        seed := v;
        inDone := True;
      end;
    end
    else
    begin
      inDone := True;
      seed := 0;
    end;
  end;
end;

{ Number(s) of JavaScript for a user typed string: optional sign, decimal; False for NaN }
function ParseJsNumberSigned(const s: AnsiString; out v: Double): Boolean;
var
  t: AnsiString;
  neg: Boolean;
begin
  t := Trim(s);
  neg := False;
  Result := False;
  v := 0;
  if t = '' then
  begin
    Result := True;     // Number("") is 0
    Exit;
  end;
  if t[1] in ['+', '-'] then
  begin
    neg := t[1] = '-';
    t := Copy(t, 2, Length(t));
  end;
  if ParseJsNumber(t, v) then
  begin
    Result := True;
    if neg then v := -v;
  end;
end;

procedure TBasic.HandleInput(const inVars: TTokenList; const inPrompt: AnsiString; noNewline: Boolean);
var
  inDone, haveQuote, inputOk, endQuote: Boolean;
  inData: array of AnsiString;
  inStr, tmpStr: AnsiString;
  j: Integer;
  v: Double;

  procedure AddData(const x: AnsiString);
  begin
    SetLength(inData, Length(inData) + 1);
    inData[High(inData)] := x;
  end;

begin
  inDone := False;
  haveQuote := False;
  while not inDone do
  begin
    SetLength(inData, 0);
    { quotes removed around strings, quotes and commas allowed after the initial quote }
    OutputString(inPrompt);
    inStr := GetInputLine;
    EndInputLine(noNewline);
    tmpStr := '';
    endQuote := False;
    for j := 1 to Length(inStr) do
    begin
      case inStr[j] of
        '"':
          if haveQuote then
          begin
            AddData(tmpStr);
            tmpStr := '';
            haveQuote := False;
            endQuote := True;
          end
          else if Length(tmpStr) = 0 then
            haveQuote := True
          else
          begin
            AddData(tmpStr);
            tmpStr := '';
            haveQuote := True;
          end;
        ' ':
          if haveQuote or (Length(tmpStr) > 0) then
            tmpStr := tmpStr + inStr[j];
        ',':
          if haveQuote then
            tmpStr := tmpStr + inStr[j]
          else if (not endQuote) or (j = 1) then
          begin
            AddData(tmpStr);
            tmpStr := '';
          end;
      else
        begin
          tmpStr := tmpStr + inStr[j];
          endQuote := False;
        end;
      end;
    end;
    if Length(tmpStr) > 0 then
      AddData(tmpStr);
    inputOk := True;
    if Length(inData) = Length(inVars) then
    begin
      for j := 0 to High(inData) do
      begin
        if inVars[j].tok = ttVariableString then
          SaveVar(inVars[j], StrV(ClipString(inData[j])))
        else if inData[j] = '' then
          SaveVar(inVars[j], NumV(0))
        else if not ParseJsNumberSigned(inData[j], v) then
          inputOk := False
        else
          SaveVar(inVars[j], NumV(v));
      end;
    end
    else
      inputOk := False;
    if inputOk then
      inDone := True
    else
      OutputString('?Redo from start' + #13#10);
    if FStopRun then
      Break;
  end;
end;

{ ---------------------------------------------------------------- PRINT USING }

function IsUsingStringChar(c: Char): Boolean;
begin
  Result := c in ['!', '\', '&'];
end;

function IsUsingNumChar(c: Char): Boolean;
begin
  Result := c in ['#', '.', '+', '-', '*', '$', ',', '^'];
end;

function IsUsingChar(c: Char): Boolean;
begin
  Result := IsUsingStringChar(c) or IsUsingNumChar(c);
end;

function SignStr(c: Char): AnsiString;
begin
  if c = #0 then Result := '' else Result := c;
end;

function TBasic.FormatNumber(nIn: Double; before, after: Integer; useDollar, useStar: Boolean; bSign, aSign: Char; useCommas: Boolean; dbl: Boolean): AnsiString;
var
  n, pn: Double;
  digitsAfter, decPos, fc, cPos: Integer;
  st: AnsiString;
  overflow: Boolean;
  all: AnsiString;
begin
  n := nIn;
  pn := Abs(n);
  if (pn > 0) and (pn < 1e21) then
  begin
    { round on the digits that PRINT would show: 7 for single precision, 16 for double }
    if dbl or (not IsSingleExact(pn)) then
      pn := RoundDigits(pn, 16)
    else
      pn := RoundDigits(pn, 7);
  end;
  if after < 0 then digitsAfter := 0 else digitsAfter := after;
  if pn >= 1e21 then
  begin
    { the value cannot fit a field anyway }
    st := JsToFixed(pn, 0);
    if digitsAfter > 0 then
      st := st + '.' + StringOfChar('0', digitsAfter);
  end
  else
    st := JsToFixed(pn, digitsAfter);
  decPos := Pos('.', st) - 1;
  if decPos < 0 then
    decPos := Length(st);
  if (before = 0) and (Length(st) > 0) and (st[1] = '0') and (decPos = 1) and (digitsAfter > 0) then
  begin
    st := Copy(st, 2, Length(st));       // ".##" prints .50, not 0.50
    decPos := 0;
  end;
  fc := before - decPos;
  overflow := False;
  if useDollar then
  begin
    st := '$' + st;
    Dec(fc);
  end;
  if bSign = '+' then
  begin
    if n < 0 then st := '-' + st else st := '+' + st;
  end
  else
  begin
    if (aSign <> '+') and (aSign <> '-') then
      if n < 0 then
      begin
        st := '-' + st;
        Dec(fc);            // the minus sign takes one of the digit positions
      end;
  end;
  if fc > 0 then
  begin
    if useStar then
      st := StringOfChar('*', fc) + st
    else
      st := StringOfChar(' ', fc) + st;
  end
  else if fc < 0 then
    overflow := True;       // the number does not fit the field
  if after = 0 then
    st := st + '.';
  if useCommas then
  begin
    cPos := Pos('.', st) - 1;
    if cPos < 0 then
      cPos := Length(st);
    Dec(cPos);
    while cPos > 2 do
    begin
      if IsDigitCh(st[cPos + 1]) and IsDigitCh(st[cPos]) and IsDigitCh(st[cPos - 1]) and
         IsDigitCh(st[cPos - 2]) then
        st := Copy(st, 1, cPos - 2) + ',' + Copy(st, cPos - 1, Length(st));
      cPos := cPos - 3;
    end;
  end;
  case aSign of
    '+': if n < 0 then st := st + '-' else st := st + '+';
    '-': if n < 0 then st := st + '-' else st := st + ' ';
  end;
  if overflow then
    st := '%' + st;         // GW-BASIC marks a number that is too big for its field with a leading %
  Result := st;
end;

function TBasic.ParseUsing(const fmt: AnsiString; out ok: Boolean): TUsingArray;
var
  list: TUsingArray;
  state, i, n: Integer;
  leading: AnsiString;
  f: TUsingField;
  have: Boolean;
  c: Char;
begin
  SetLength(list, 0);
  state := 0;
  leading := '';
  have := False;
  f := Default(TUsingField);
  i := 1;
  n := Length(fmt);
  while i <= n do
  begin
    c := fmt[i];
    case state of
      0:    // check for the format type
        if IsUsingStringChar(c) then
        begin
          f := Default(TUsingField);
          have := True;
          f.typ := 'S';
          f.leading := leading;
          f.len := 1;
          if c = '!' then
            state := 4
          else if c = '&' then
          begin
            state := 4;
            f.len := -1;
          end
          else
            state := 1;
        end
        else if IsUsingNumChar(c) then
        begin
          f := Default(TUsingField);
          have := True;
          f.typ := 'N';
          f.leading := leading;
          f.aLen := -1;
          state := 2;
          Dec(i);
        end
        else
        begin
          leading := leading + c;
          state := 3;
        end;
      1:    // accumulate \ string \
        begin
          Inc(f.len);
          if c = '\' then
            state := 4;
        end;
      2:    // accumulate numeric
        if IsUsingNumChar(c) then
        begin
          case c of
            '#':
              if f.afterDec then Inc(f.aLen) else Inc(f.bLen);
            '-', '+':
              if f.afterDec or (f.bLen > 0) then f.aSign := c else f.bSign := c;
            '$':
              if f.afterDec then
              begin
                state := 4;
                Dec(i);
              end
              else
              begin
                if (i < n) and (fmt[i + 1] = '$') then
                  f.useDollar := True;
                Inc(f.bLen);
              end;
            '^':
              if (i < n - 2) and (fmt[i + 1] = '^') and (fmt[i + 2] = '^') and (fmt[i + 3] = '^') then
              begin
                f.useExp := True;
                i := i + 3;
              end
              else
              begin
                state := 4;
                f.trailing := c;
              end;
            '*':
              if f.afterDec then
              begin
                state := 4;
                Dec(i);
              end
              else
              begin
                if (i < n) and (fmt[i + 1] = '*') then
                begin
                  Inc(f.bLen);
                  f.useStar := True;
                  if (i < n - 1) and (fmt[i + 2] = '$') then
                    f.useDollar := True;
                end
                else
                  Inc(f.bLen);
              end;
            ',':
              if f.afterDec then
              begin
                state := 4;
                Dec(i);
              end
              else
                f.useCommas := True;
            '.':
              begin
                f.afterDec := True;
                f.aLen := 0;
              end;
          end;
        end
        else
        begin
          state := 4;
          f.trailing := '';
          Dec(i);
        end;
      3:    // accumulate leading text
        if IsUsingChar(c) then
        begin
          Dec(i);
          state := 0;
        end
        else
          leading := leading + c;
      4:    // accumulate trailing text
        if IsUsingChar(c) then
        begin
          SetLength(list, Length(list) + 1);
          list[High(list)] := f;
          leading := '';
          Dec(i);
          state := 0;
        end
        else
          f.trailing := f.trailing + c;
    end;
    Inc(i);
  end;
  ok := True;
  if state <> 0 then
  begin
    if have and (state <> 3) then
    begin
      SetLength(list, Length(list) + 1);
      list[High(list)] := f;
    end
    else
      ok := False;
  end;
  Result := list;
end;

{ ---------------------------------------------------------------- PRINT }

procedure TBasic.CmdPrint(cStmtIn: TStmt);
var
  cStmt: TStmt;
  pf: TOpenFile;
  sp: TSplitFile;
  u, k, pe, j, n: Integer;
  uDone, haveUsing, usingOk: Boolean;
  usingFormat: AnsiString;
  usingEx, ex: TTokenList;
  lastIsObj: Boolean;
  entries: TPrintEntryArray;
  vals: TValueArray;
  types, s: AnsiString;
  semi: TToken;
  usingFA: TUsingArray;
  fCtr: Integer;
  px, py: Integer;

  procedure Pout(const str: AnsiString);
  begin
    WriteTo(pf, str);
  end;

  procedure Pxy(out ax, ay: Integer);
  begin
    if pf <> nil then
    begin
      ax := pf.Col + 1;
      ay := 1;
    end
    else
      FTerm.GetXY(ax, ay);
  end;

  { insert the ; between adjacent literals and variables }
  procedure AddImplicitSeparators(var lst: TTokenList);
  var
    kk, m: Integer;
  begin
    kk := 0;
    while kk < Length(lst) - 1 do
    begin
      if (IsTokenLiteral(lst[kk].tok) or IsTokenVariable(lst[kk].tok)) and
         (IsTokenLiteral(lst[kk + 1].tok) or IsTokenVariable(lst[kk + 1].tok)) then
      begin
        SetLength(lst, Length(lst) + 1);
        for m := High(lst) downto kk + 2 do
          lst[m] := lst[m - 1];
        lst[kk + 1] := semi;
      end;
      Inc(kk);
    end;
  end;

  procedure PrintValues(const tmp: TValueArray; const ty: AnsiString);
  var
    jj, nn, x, y: Integer;
    out: AnsiString;
    tt: Char;
  begin
    for jj := 0 to High(tmp) do
    begin
      lastIsObj := (tmp[jj].Kind = vkSep) or (tmp[jj].Kind = vkTab);
      case tmp[jj].Kind of
        vkNum:
          begin
            if jj < Length(ty) then tt := ty[jj + 1] else tt := 's';
            if tmp[jj].N >= 0 then out := ' ' else out := '';
            out := out + FmtNum(tmp[jj].N, tt = 'd') + ' ';
          end;
        vkStr: out := tmp[jj].S;
        vkSep:
          if tmp[jj].S = ';' then
            out := ''
          else if tmp[jj].S = ',' then
          begin
            Pxy(x, y);
            nn := 14 - ((x - 1) mod 14);        // next print zone, zones are 14 wide
            out := StringOfChar(' ', nn);
          end
          else
            out := ' ';
        vkTab:
          begin
            nn := Trunc(tmp[jj].N);
            if nn > 80 then nn := nn mod 80;
            if nn < 1 then nn := 1;
            Pxy(x, y);
            if x > nn then
              out := #13#10 + StringOfChar(' ', nn - 1)
            else
              out := StringOfChar(' ', nn - x);
          end;
      else
        out := ' ';
      end;
      Pout(out);
      if FStopRun then
        Exit;
    end;
  end;

  procedure UsingValues(const tmp: TValueArray; const ty: AnsiString; var stop: Boolean);
  var
    jj: Integer;
    out, st, a, b, ch: AnsiString;
    e, aL: Integer;
    tt: Char;
    x: Double;
    fa: TUsingField;
  begin
    for jj := 0 to High(tmp) do
    begin
      lastIsObj := (tmp[jj].Kind = vkSep) or (tmp[jj].Kind = vkTab);
      out := '';
      case tmp[jj].Kind of
        vkNum:
          begin
            fa := usingFA[fCtr];
            if fa.typ = 'S' then
            begin
              ReportError('Type mismatch', 13);       // a number in a string field
              stop := True;
              Exit;
            end;
            if jj < Length(ty) then tt := ty[jj + 1] else tt := 's';
            if fa.useExp then
            begin
              aL := fa.aLen;
              if aL < 0 then aL := 0;
              st := JsToExponential(tmp[jj].N, aL);
              e := Pos('e', st);
              a := Copy(st, 1, e - 1);
              ParseJsNumberSigned(a, x);
              a := FormatNumber(x, fa.bLen, fa.aLen, fa.useDollar, fa.useStar, fa.bSign, fa.aSign, fa.useCommas, False);
              b := Copy(st, e + 1, Length(st));
              ParseJsNumberSigned(b, x);
              b := FormatNumber(x, 2, -1, False, False, '+', #0, False, False);
              if (Length(b) > 0) and (b[1] = ' ') then
                b := Copy(b, 2, 1) + '0' + Copy(b, 3, Length(b));
              ch := '';
              if Length(a) > 0 then
                ch := a[Length(a)];
              if (ch = ' ') or (ch = '+') or (ch = '-') then
              begin
                a := Copy(a, 1, Length(a) - 1);
                b := b + ch;
              end;
              out := a + 'E' + b;
            end
            else
              out := FormatNumber(tmp[jj].N, fa.bLen, fa.aLen, fa.useDollar, fa.useStar,
                fa.bSign, fa.aSign, fa.useCommas, tt = 'd');
            out := fa.leading + out + fa.trailing;
            Inc(fCtr);
            if fCtr >= Length(usingFA) then fCtr := 0;
          end;
        vkStr:
          begin
            out := tmp[jj].S;
            if fCtr < Length(usingFA) then
            begin
              fa := usingFA[fCtr];
              if fa.typ = 'S' then
              begin
                if fa.len > 0 then
                  out := Copy(out + StringOfChar(' ', fa.len), 1, fa.len);
              end
              else
              begin
                ReportError('Type mismatch', 13);
                stop := True;
                Exit;           // nothing more to print for this statement
              end;
              out := fa.leading + out + fa.trailing;
            end;
            Inc(fCtr);
            if fCtr >= Length(usingFA) then fCtr := 0;
          end;
      else
        out := '';
      end;
      Pout(out);
      if FStopRun then
      begin
        stop := True;
        Exit;
      end;
    end;
  end;

var
  stopU: Boolean;
begin
  cStmt := cStmtIn;
  pf := nil;
  if cStmt[0].tok = 157 then
    pf := GetPrinter
  else if (Length(cStmt) > 1) and (cStmt[1].tok = ttFileHash) then
  begin
    sp := SplitFileNumber(cStmt);
    pf := GetOutputFile(sp.num);
    if (pf = nil) or FStopRun then
      Exit;
    cStmt := GotoStmtNone(cStmt[0], sp.rest);
  end;
  semi := NewToken(ttArgSeparator);
  semi.sarg := ';';
  u := 1;
  uDone := False;
  haveUsing := False;
  usingFormat := '';
  SetLength(usingEx, 0);
  if Length(cStmt) < 2 then
  begin
    uDone := True;
    SetLength(ex, 0);
  end;
  while not uDone do
  begin
    if cStmt[u].tok = 215 then
    begin
      uDone := True;
      if u < Length(cStmt) - 3 then
      begin
        if cStmt[u + 1].tok = ttStringLiteral then
        begin
          usingFormat := cStmt[u + 1].sarg;
          haveUsing := True;
        end
        else
          ReportError('PRINT USING requires string literal format', -1);
        if cStmt[u + 2].tok = ttArgSeparator then
          usingEx := SliceTokens(cStmt, u + 3, Length(cStmt))
        else
        begin
          ReportError('PRINT USING requires ; after format', -1);
          SetLength(usingEx, 0);
        end;
      end
      else
        ReportError('Syntax Error on PRINT USING', -1);
    end
    else
    begin
      Inc(u);
      if u = Length(cStmt) then
        uDone := True;           // USING not found
    end;
  end;
  if FStopRun then
    Exit;
  ex := SliceTokens(cStmt, 1, u);
  AddImplicitSeparators(ex);
  lastIsObj := False;
  { evaluate and print one item at a time, so a soft error (division by zero, overflow) prints its
    message after the items before it, as GW-BASIC does }
  entries := SplitPrintItems(ex);
  for pe := 0 to High(entries) do
  begin
    if entries[pe].isSep then
    begin
      SetLength(vals, 1);
      vals[0] := NumV(0);
      vals[0].Kind := vkSep;
      vals[0].S := entries[pe].sep.sarg;
      types := 'o';
    end
    else
    begin
      vals := EvalTokens(entries[pe].expr);
      types := FLastTypes;
    end;
    if FStopRun then
      Exit;
    PrintValues(vals, types);
    if FStopRun then
      Exit;
  end;
  if haveUsing then
  begin
    ex := usingEx;
    AddImplicitSeparators(ex);
    usingFA := ParseUsing(usingFormat, usingOk);
    if (Length(usingFA) < 1) or (not usingOk) then
      ReportError('Syntax Error in USING format', -1);
    if FStopRun then
      Exit;
    fCtr := 0;
    stopU := False;
    entries := SplitPrintItems(ex);
    for pe := 0 to High(entries) do
    begin
      if entries[pe].isSep then
      begin
        SetLength(vals, 1);
        vals[0] := NumV(0);
        vals[0].Kind := vkSep;
        vals[0].S := entries[pe].sep.sarg;
        types := 'o';
      end
      else
      begin
        vals := EvalTokens(entries[pe].expr);
        types := FLastTypes;
      end;
      if FStopRun then
        Exit;
      UsingValues(vals, types, stopU);
      if stopU or FStopRun then
        Exit;
    end;
  end;
  if not lastIsObj then
    Pout(#13#10);
end;

{ cStmt with the keyword first and then the given tokens }
function TBasic.GotoStmtNone(const first: TToken; const rest: TTokenList): TStmt;
var
  i: Integer;
begin
  SetLength(Result, Length(rest) + 1);
  Result[0] := first;
  for i := 0 to High(rest) do
    Result[i + 1] := rest[i];
end;

{ ---------------------------------------------------------------- the statements }

procedure TBasic.StmtFor(const cStmt: TStmt);
var
  j, k: Integer;
  valueV, toV, stepV: TValue;
  e: TForEntry;
begin
  valueV := NumV(0);
  toV := NumV(0);
  stepV := NumV(1);
  if (Length(cStmt) > 2) and (cStmt[2].tok = 231) then
  begin
    j := 3;
    while (j < Length(cStmt)) and (cStmt[j].tok <> 204) do
      Inc(j);
    if j = Length(cStmt) then
    begin
      ReportError('FOR statement has missing TO', -1);
      Exit;
    end;
    valueV := EvalFirst(SliceTokens(cStmt, 3, j));
    k := j + 1;
    while (k < Length(cStmt)) and (cStmt[k].tok <> 207) do
      Inc(k);
    toV := EvalFirst(SliceTokens(cStmt, j + 1, k));
    if k < Length(cStmt) then
      stepV := EvalFirst(SliceTokens(cStmt, k + 1, Length(cStmt)));
  end
  else
  begin
    ReportError('Missing = in for loop assign statement', -1);
    Exit;
  end;
  if FStopRun then
    Exit;
  SaveVar(cStmt[1], valueV);
  if FStopRun then
    Exit;
  if (toV.Kind <> vkNum) or (stepV.Kind <> vkNum) then
  begin
    ReportError('Type mismatch', 13);
    Exit;
  end;
  e.lineIdx := FLineIdx;
  e.statementIdx := FStatementIdx;
  e.forVar := CloneToken(cStmt[1]);
  e.toLimit := toV.N;
  e.step := stepV.N;
  if (FLimits.MaxStackDepth > 0) and (Length(FForStack) >= FLimits.MaxStackDepth) then
    ReportError('Out of memory', 7)
  else
  begin
    SetLength(FForStack, Length(FForStack) + 1);
    FForStack[High(FForStack)] := e;
  end;
end;

procedure TBasic.StmtNext(const cStmt: TStmt);
var
  nextArgs: TTokenList;
  i, j: Integer;
  doneArgs, forDone: Boolean;
  tmp: TForEntry;
  cur: TValue;
  nv: Double;
begin
  SetLength(nextArgs, 0);
  for i := 1 to High(cStmt) do
    if IsTokenVariable(cStmt[i].tok) then
    begin
      SetLength(nextArgs, Length(nextArgs) + 1);
      nextArgs[High(nextArgs)] := cStmt[i];
    end;
  doneArgs := False;
  i := 0;
  while not doneArgs do
  begin
    if Length(FForStack) = 0 then
    begin
      ReportError('NEXT without FOR', -1);
      Break;
    end;
    if Length(nextArgs) > 0 then
    begin
      { find the FOR loop for this variable, discarding inner loops }
      j := High(FForStack);
      while (j >= 0) and (FForStack[j].forVar.sarg <> nextArgs[i].sarg) do
        Dec(j);
      if j < 0 then
      begin
        ReportError('NEXT without FOR', -1);
        Break;
      end;
      SetLength(FForStack, j + 1);
    end;
    tmp := FForStack[High(FForStack)];
    forDone := False;
    cur := GetVar(tmp.forVar, []);
    nv := cur.N + tmp.step;
    SaveVar(tmp.forVar, NumV(nv));
    if FStopRun then
      Break;
    cur := GetVar(tmp.forVar, []);
    if tmp.step < 0 then
    begin
      if cur.N < tmp.toLimit then
        forDone := True;
    end
    else if cur.N > tmp.toLimit then
      forDone := True;
    if not forDone then
    begin
      FLineIdx := tmp.lineIdx;
      if FLineIdx < 0 then
        FCurrentLine := -1
      else
        FCurrentLine := FProgram[FLineIdx].number;
      if FTrace then
        OutputString('[' + IntToStr(FCurrentLine) + '] ');
      FStatementIdx := tmp.statementIdx + 1;
      FIgnoreRemainderOfLine := True;
      doneArgs := True;
    end
    else
    begin
      SetLength(FForStack, Length(FForStack) - 1);
      Inc(i);
      { a bare NEXT only closes the innermost loop }
      if i >= Length(nextArgs) then
        doneArgs := True;
    end;
  end;
end;

procedure TBasic.StmtInput(const cStmt: TStmt);
var
  inVars: TTokenList;
  j: Integer;
  inPrompt: AnsiString;
  noNewline: Boolean;
begin
  if (Length(cStmt) > 1) and (cStmt[1].tok = ttFileHash) then
  begin
    CmdInputFile(cStmt);
    Exit;
  end;
  SetLength(inVars, 0);
  j := 1;
  inPrompt := '? ';
  { INPUT ;A$ keeps the cursor on the same line after the entry }
  noNewline := (Length(cStmt) > 1) and (cStmt[1].tok = ttArgSeparator) and (cStmt[1].sarg = ';');
  while j < Length(cStmt) do
  begin
    if IsTokenVariable(cStmt[j].tok) then
    begin
      SetLength(inVars, Length(inVars) + 1);
      inVars[High(inVars)] := cStmt[j];
    end
    else if IsTokenArgSeparator(cStmt[j].tok) then
      { ignore }
    else if (cStmt[j].tok = ttStringLiteral) and (j = IfThen(noNewline, 2, 1)) then
    begin
      { INPUT "prompt";A  shows "prompt? "   INPUT "prompt",A  shows "prompt" }
      inPrompt := cStmt[j].sarg;
      if (j + 1 < Length(cStmt)) and (cStmt[j + 1].sarg = ';') then
        inPrompt := inPrompt + '? ';
    end
    else
    begin
      j := 999999;
      ReportError('Invalid input arguments', -1);
    end;
    Inc(j);
  end;
  if j <= Length(cStmt) then
    HandleInput(inVars, inPrompt, noNewline);
end;

procedure TBasic.StmtDim(const cStmt: TStmt);
var
  j: Integer;
  dims: TValueArray;
  e: TVarEntry;
  tbl: Integer;
  claimErr: AnsiString;
  stopIt: Boolean;
begin
  stopIt := False;
  j := 1;
  if Length(cStmt) < 2 then
  begin
    ReportError('Syntax error in DIM statement', -1);
    Exit;
  end;
  while (j < Length(cStmt)) and (not stopIt) do
  begin
    if IsTokenVariable(cStmt[j].tok) then
    begin
      if not cStmt[j].hasDims then
      begin
        ReportError('Syntax error in DIM statement', -1);
        Exit;
      end;
      dims := EvalToArray(EvalTokens(cStmt[j].dims));
      tbl := TableIndex(cStmt[j]);
      e := FVars[tbl].GetOrCreate(cStmt[j].sarg);
      if e.HasDims then
        ReportError('Duplicate Definition', 10)
      else
      begin
        claimErr := ClaimArray(e, dims, tbl);
        if claimErr <> '' then
        begin
          ReportError(claimErr, -1);
          stopIt := True;
        end;
      end;
    end
    else if IsTokenArgSeparator(cStmt[j].tok) then
      { ignore separator }
    else
    begin
      ReportError('Syntax error in DIM statement', -1);
      stopIt := True;
    end;
    if FStopRun then
      stopIt := True;
    Inc(j);
  end;
end;

procedure TBasic.StmtRead(const cStmt: TStmt);
var
  j: Integer;
  item: TValue;
begin
  j := 1;
  while j < Length(cStmt) do
  begin
    if IsTokenVariable(cStmt[j].tok) then
    begin
      if not GetNextDataItem(item) then
        Break;     // out of DATA, error already reported
      if (item.Kind = vkNum) and VarIsString(cStmt[j]) then
        item := StrV(JsStr(item.N));      // DATA 42 read into A$ gives "42"
      SaveVar(cStmt[j], item);
    end
    else if not IsTokenArgSeparator(cStmt[j].tok) then
    begin
      ReportError('Syntax error in READ statement', -1);
      Break;
    end;
    Inc(j);
  end;
end;

procedure TBasic.StmtLet(const cStmt: TStmt);
var
  v: TValueArray;
  value: TValue;
begin
  if (Length(cStmt) > 2) and (cStmt[2].tok = 231) then
  begin
    v := EvalTokens(SliceTokens(cStmt, 3, Length(cStmt)));
    if Length(v) > 0 then
      value := v[0]
    else
    begin
      value := NumV(0);
      value.Kind := vkMark;
    end;
    if FStopRun then
      Exit;      // error while evaluating, do not assign
    SaveVar(cStmt[1], value);
  end
  else
    ReportError('Missing = in assign statement', -1);
end;

procedure TBasic.StmtIf(const cStmt: TStmt);
var
  j: Integer;
  cond: TValue;
  ce: TCondEntry;
  v: TValueArray;
begin
  j := 1;
  while (j < Length(cStmt)) and (cStmt[j].tok <> 205) do
    Inc(j);
  if j >= Length(cStmt) then
  begin
    ReportError('Missing THEN in IF statement', -1);
    Exit;
  end;
  v := EvalTokens(SliceTokens(cStmt, 1, j));
  if FStopRun then
    Exit;
  if Length(v) > 0 then
    cond := v[0]
  else
    cond := NumV(0);
  ce.nestedIf := 0;
  if IsTruthy(cond) then
    ce.state := 0       // process until ELSE then skip until EOL
  else
    ce.state := 1;      // skip until ELSE
  SetLength(FCondStack, Length(FCondStack) + 1);
  FCondStack[High(FCondStack)] := ce;
end;

procedure TBasic.StmtReturn;
var
  e: TGosubEntry;
begin
  if Length(FGosubStack) < 1 then
  begin
    ReportError('Missing GOSUB for RETURN', -1);
    Exit;
  end;
  e := FGosubStack[High(FGosubStack)];
  SetLength(FGosubStack, Length(FGosubStack) - 1);
  if e.lineIdx < 0 then
  begin
    { GOSUB was called from a direct-mode line: end the program run and resume the direct line
      after the GOSUB }
    FHaveDirectReturn := True;
    FDirectReturn.statementIdx := e.statementIdx + 1;
    FDirectReturn.condStack := e.condStack;
    FStopRun := True;
  end
  else
  begin
    FLineIdx := e.lineIdx;
    FStatementIdx := e.statementIdx + 1;
    FCondStack := e.condStack;
    FKeepCondStack := True;
    FIgnoreRemainderOfLine := True;
  end;
end;

procedure TBasic.StmtResume(const cStmt: TStmt);
var
  errSt: TErrState;
begin
  if not FInErrorHandler then
  begin
    ReportError('RESUME without error', 20);
    Exit;
  end;
  errSt := FErrState;
  FInErrorHandler := False;
  if (Length(cStmt) > 1) and (cStmt[1].tok = ttNumericLiteral) and (cStmt[1].narg > 0) then
    CmdGoto(Trunc(cStmt[1].narg))
  else
  begin
    FLineIdx := errSt.lineIdx;
    FStatementIdx := errSt.statementIdx;
    if (Length(cStmt) > 1) and (cStmt[1].tok = 131) then      // RESUME NEXT
      Inc(FStatementIdx);
    FCondStack := errSt.condStack;
    FKeepCondStack := True;
    FIgnoreRemainderOfLine := True;
  end;
end;

procedure TBasic.StmtOn(const cStmt: TStmt);
var
  j, action, q: Integer;
  done: Boolean;
  errorMsg: AnsiString;
  tmpV: TValue;
  idx: Integer;
  targets: array of Integer;
  handlerLine: Integer;
begin
  if (Length(cStmt) > 1) and (cStmt[1].tok = 167) then       // ON ERROR
  begin
    if (Length(cStmt) >= 4) and (cStmt[2].tok = 137) then    // ON ERROR GOTO
    begin
      if cStmt[3].tok = ttNumericLiteral then
      begin
        if (cStmt[3].narg = 0) and FInErrorHandler then
        begin
          { ON ERROR GOTO 0 in a handler: report the error that was trapped }
          FOnErrorLine := 0;
          FInErrorHandler := False;
          handlerLine := FCurrentLine;
          FCurrentLine := FErl;
          ReportError(ErrorText(FErr), FErr);
          FCurrentLine := handlerLine;
        end
        else
          FOnErrorLine := Trunc(cStmt[3].narg);
      end
      else
        ReportError('Syntax Error must give line number', -1);
    end
    else
      ReportError('Syntax Error ON ERROR GOTO', -1);
    Exit;
  end;
  j := 1;
  done := False;
  errorMsg := '';
  action := 0;
  tmpV := NumV(0);
  tmpV.Kind := vkMark;
  while not done do
  begin
    if j >= Length(cStmt) then
    begin
      done := True;
      errorMsg := 'Syntax Error Mising GOTO GOSUB';
    end
    else if (cStmt[j].tok = 137) or (cStmt[j].tok = 141) then
    begin
      done := True;
      action := cStmt[j].tok;
      tmpV := EvalFirst(SliceTokens(cStmt, 1, j));
      Inc(j);
    end
    else
      Inc(j);
  end;
  if (errorMsg = '') and (not IsNum(tmpV)) then
    errorMsg := 'Type mismatch';
  idx := 0;
  if errorMsg = '' then
  begin
    idx := Trunc(JsRound(tmpV.N));
    if (idx < 0) or (idx > 255) then
      errorMsg := 'Illegal function call';
  end;
  if errorMsg = '' then
  begin
    SetLength(targets, 0);
    for q := j to High(cStmt) do
      if cStmt[q].tok = ttNumericLiteral then
      begin
        SetLength(targets, Length(targets) + 1);
        targets[High(targets)] := Trunc(cStmt[q].narg);
      end;
    { a value of 0 or beyond the last line number just continues with the next statement }
    if (idx >= 1) and (idx <= Length(targets)) then
    begin
      if action = 137 then
        CmdGoto(targets[idx - 1])
      else
        CmdGosub(targets[idx - 1]);
    end;
  end;
  if errorMsg <> '' then
    ReportError(errorMsg, -1);
end;

procedure TBasic.StmtDef(const cStmtIn: TStmt);
var
  cStmt: TStmt;
  j, k, tbl: Integer;
  name: AnsiString;
  args: TTokenList;
  exp: TTokenList;
  e: TVarEntry;
  types: AnsiString;

  procedure UseParams(var list: TTokenList);
  var
    kk, m: Integer;
  begin
    for kk := 0 to High(list) do
    begin
      list[kk].tok := GetImpliedType(list[kk]);
      if IsTokenVariable(list[kk].tok) and (not list[kk].hasDims) then
        for m := 0 to High(args) do
          if (list[kk].tok = args[m].tok) and (list[kk].sarg = args[m].sarg) then
          begin
            list[kk].tok := ttUserFunctionArg;
            list[kk].narg := m;
            list[kk].at := VarType(args[m]);   // type of the DEF FN parameter
          end;
      if Length(list[kk].dims) > 0 then
        UseParams(list[kk].dims);
    end;
  end;

begin
  if (Length(cStmtIn) > 1) and (cStmtIn[1].sarg = 'SEG') then
    Exit;       // DEF SEG has no meaning here (no PEEK/POKE)
  { work on a copy: the code below rewrites tokens, which must not change the stored program }
  cStmt := CloneList(cStmtIn);
  if Length(cStmt) < 2 then
  begin
    ReportError('Syntax Error in DEF FN', -1);
    Exit;
  end;
  if cStmt[1].tok = 209 then
    j := 2
  else
    j := 1;
  if (j < Length(cStmt)) and (Length(cStmt) > j + 2) and (cStmt[j + 1].tok = 231) then
  begin
    if j = 1 then
      name := Copy(cStmt[j].sarg, 3, Length(cStmt[j].sarg))
    else
    begin
      name := cStmt[j].sarg;
      case cStmt[j].tok of
        ttVariableString: cStmt[j].tok := ttUserFunctionString;
        ttVariableInteger: cStmt[j].tok := ttUserFunctionInteger;
        ttVariableSP: cStmt[j].tok := ttUserFunctionSP;
        ttVariableDP: cStmt[j].tok := ttUserFunctionDP;
        ttVariableImplied: cStmt[j].tok := ttUserFunctionImplied;
      end;
    end;
    cStmt[j].tok := GetFunctionImpliedType(cStmt[j]);
    SetLength(args, 0);
    for k := 0 to High(cStmt[j].dims) do
      if IsTokenVariable(cStmt[j].dims[k].tok) then
      begin
        cStmt[j].dims[k].tok := GetImpliedType(cStmt[j].dims[k]);
        SetLength(args, Length(args) + 1);
        args[High(args)] := cStmt[j].dims[k];
      end;
    exp := SliceTokens(cStmt, j + 2, Length(cStmt));
    { Replace every use of a parameter by an argument token (userFunctionArg).  Calls of other
      functions and array subscripts hold their own expressions in dims, so the replacement has
      to go inside those as well: FNC(Y)=FNB(Y)+1, FND(I)=A(I)*2. }
    UseParams(exp);
    case cStmt[j].tok of
      ttUserFunctionString: tbl := 0;
      ttUserFunctionInteger: tbl := 1;
      ttUserFunctionSP: tbl := 2;
      ttUserFunctionDP: tbl := 3;
    else
      begin
        ReportError('Internal Error Unknown Function Type', -1);
        Exit;
      end;
    end;
    e := FVars[tbl].GetOrCreate(name);
    e.HasUF := True;
    e.UF := exp;
    types := '';
    for k := 0 to High(args) do
      types := types + VarType(args[k]);
    e.ArgTypes := types;
  end
  else
    ReportError('Syntax Error in DEF FN', -1);
end;

procedure TBasic.StmtWhile(const cStmt: TStmt);
var
  rpn: TTokenList;
  res: TValueArray;
  w: TWhileEntry;
begin
  rpn := ParseExpression(SliceTokens(cStmt, 1, Length(cStmt)));
  res := EvaluateExpression(rpn, []);
  w.expr := CloneList(rpn);
  w.lineIdx := FLineIdx;
  w.statementIdx := FStatementIdx;
  w.state := (Length(res) > 0) and IsTruthy(res[0]);
  w.nested := 0;
  if (FLimits.MaxStackDepth > 0) and (Length(FWhileStack) >= FLimits.MaxStackDepth) then
    ReportError('Out of memory', 7)
  else
  begin
    SetLength(FWhileStack, Length(FWhileStack) + 1);
    FWhileStack[High(FWhileStack)] := w;
  end;
end;

procedure TBasic.StmtWend;
var
  rpn: TTokenList;
  res: TValueArray;
  w: TWhileEntry;
begin
  if Length(FWhileStack) = 0 then
  begin
    ReportError('WEND without matching WHILE', -1);
    Exit;
  end;
  w := FWhileStack[High(FWhileStack)];
  if w.nested > 0 then
    Dec(FWhileStack[High(FWhileStack)].nested)
  else
  begin
    rpn := CloneList(w.expr);
    res := EvaluateExpression(rpn, []);
    if (Length(res) > 0) and IsTruthy(res[0]) then
    begin
      FLineIdx := w.lineIdx;
      FStatementIdx := w.statementIdx + 1;
      FIgnoreRemainderOfLine := True;
    end
    else
      SetLength(FWhileStack, Length(FWhileStack) - 1);
  end;
end;

{ MID$(a$, n[, m]) = expr }
procedure TBasic.StmtMidAssign(const cStmt: TStmt);
var
  errMsg: AnsiString;
  j: Integer;
  args: TValueArray;
  arg1, arg2: Double;
  value: TValueArray;
  inStr, repl: AnsiString;
  nn: Integer;
begin
  errMsg := '';
  arg1 := 0;
  arg2 := -1;
  if (Length(cStmt) < 4) or (not IsTokenOpen(cStmt[1].tok)) or (cStmt[2].tok <> ttVariableString) or
     (cStmt[3].tok <> ttArgSeparator) then
    errMsg := 'Syntax Error in MID$ assignment';
  j := 4;
  if errMsg = '' then
  begin
    while (j < Length(cStmt)) and (not IsTokenClose(cStmt[j].tok)) do
      Inc(j);
    if j >= Length(cStmt) then
      errMsg := 'MID$ missing close parenthesis';
  end;
  if errMsg = '' then
  begin
    args := EvalList(SliceTokens(cStmt, 4, j));
    { args also holds the argument separators, keep only the numbers }
    arg1 := 0;
    arg2 := -1;       // -1 = use the whole replacement string
    if (Length(args) > 0) and (args[0].Kind = vkNum) then
    begin
      arg1 := args[0].N;
      if (Length(args) > 1) and (args[1].Kind = vkNum) then
        arg2 := args[1].N;
    end;
    if (arg1 < 1) or (arg1 > 255) or (arg2 > 255) then
      errMsg := 'Illegal function call in MID$';
  end;
  if errMsg = '' then
  begin
    Inc(j);
    if (j >= Length(cStmt)) or (cStmt[j].tok <> 231) then
      errMsg := 'Syntax Error - MID$ statement missing assignment';
  end;
  if errMsg = '' then
  begin
    value := EvalTokens(SliceTokens(cStmt, j + 1, Length(cStmt)));
    if (Length(value) = 0) or (value[0].Kind <> vkStr) then
      errMsg := 'Type mismatch';
  end;
  if errMsg = '' then
  begin
    inStr := GetVar(cStmt[2], []).S;
    if arg1 > Length(inStr) then
      errMsg := 'Error ' + JsStr(arg1) + ' is greater then string length'
    else
    begin
      { replace in place: never changes the length of the target string }
      repl := value[0].S;
      if arg2 >= 0 then
        nn := Trunc(Min(arg2, Length(repl)))
      else
        nn := Length(repl);
      nn := Min(nn, Length(inStr) - (Trunc(arg1) - 1));
      SaveVar(cStmt[2], StrV(Copy(inStr, 1, Trunc(arg1) - 1) + Copy(repl, 1, nn) +
        Copy(inStr, Trunc(arg1) + nn, Length(inStr))));
    end;
  end;
  if errMsg <> '' then
    ReportError(errMsg, -1);
end;

{ LIST / DELETE range: n, n-m, -m, n- }
procedure TBasic.ParseRange(const cStmt: TStmt; out lo, hi: Integer; out ok: Boolean);
var
  k, lstate: Integer;
begin
  lo := 0;
  hi := 999999;
  lstate := 0;
  ok := True;
  for k := 1 to High(cStmt) do
    case cStmt[k].tok of
      ttNumericLiteral:
        if lstate = 0 then lo := Trunc(cStmt[k].narg) else hi := Trunc(cStmt[k].narg);
      234: lstate := 1;
    else
      ok := False;
    end;
  if (Length(cStmt) = 2) and (cStmt[1].tok = ttNumericLiteral) then
  begin
    lo := Trunc(cStmt[1].narg);
    hi := lo;
  end;
end;

procedure TBasic.StmtRenum(const cStmt: TStmt);
var
  lnNew, lnStart, lnIncr, v, j: Integer;
begin
  lnNew := 10;
  lnStart := 0;
  lnIncr := 10;
  v := 0;
  j := 1;
  while j < Length(cStmt) do
  begin
    case cStmt[j].tok of
      ttNumericLiteral:
        case v of
          0: lnNew := Trunc(cStmt[j].narg);
          1: lnStart := Trunc(cStmt[j].narg);
          2: lnIncr := Trunc(cStmt[j].narg);
        end;
      ttArgSeparator: Inc(v);
    else
      begin
        ReportError('Syntax Error in RENUM', -1);
        j := Length(cStmt);
      end;
    end;
    Inc(j);
  end;
  if not FStopRun then
    CmdRenum(lnNew, lnStart, lnIncr);
end;

procedure TBasic.StmtWidth(const cStmt: TStmt);
var
  vals: TValueArray;
  i: Integer;
  dev: AnsiString;
  haveDev, haveN: Boolean;
  widthN: Double;
begin
  if (Length(cStmt) > 1) and ((cStmt[1].tok = ttFileHash) or (cStmt[1].tok = 157)) then
    Exit;      // width of a file or the printer is ignored
  vals := EvalList(SliceTokens(cStmt, 1, Length(cStmt)));
  haveDev := False;
  haveN := False;
  dev := '';
  widthN := 0;
  for i := 0 to High(vals) do
  begin
    if (vals[i].Kind = vkStr) and (not haveDev) then
    begin
      haveDev := True;
      dev := vals[i].S;
    end
    else if (vals[i].Kind = vkNum) and (not haveN) then
    begin
      haveN := True;
      widthN := vals[i].N;
    end;
  end;
  if haveDev and (Length(dev) >= 3) and (UpperCase(Copy(dev, 1, 3)) = 'LPT') then
    Exit;
  if (not haveN) or (widthN < 1) or (widthN > 255) then
    ReportError('Illegal function call', 5)
  else
  begin
    FWidth := Trunc(JsRound(widthN));
    FTerm.SetWidth(FWidth);
  end;
end;

procedure TBasic.StmtRandomize(const cStmt: TStmt);
var
  seed: Double;
  v: TValueArray;
begin
  seed := 1;
  if Length(cStmt) > 1 then
  begin
    v := EvalTokens(SliceTokens(cStmt, 1, Length(cStmt)));
    if (Length(v) > 0) and (v[0].Kind = vkNum) then
      seed := v[0].N
    else
      seed := 0;
  end
  else if FRandomizeMode = rmNone then
    Exit      // keep the sequence, the run stays reproducible
  else if FRandomizeMode = rmClock then
    seed := FRoundS(TimerSeconds)       // same as RANDOMIZE TIMER
  else
    AskRandomSeed(seed);
  CmdRandomize(seed);
end;

procedure TBasic.StmtOption(const cStmt: TStmt);
begin
  if (Length(cStmt) = 3) and (cStmt[1].sarg = 'BASE') and (cStmt[2].tok = ttNumericLiteral) and
     ((cStmt[2].narg = 0) or (cStmt[2].narg = 1)) then
  begin
    if ArraysDefined then
      ReportError('', 10)
    else
      FOptionBase := Trunc(cStmt[2].narg);
  end
  else
    ReportError('Syntax error in OPTION BASE', 2);
end;

procedure TBasic.StmtSwap(const cStmt: TStmt);
var
  v1, v2: TValue;
begin
  if (Length(cStmt) > 3) and IsTokenVariable(cStmt[1].tok) and (cStmt[1].tok = cStmt[3].tok) and
     IsTokenArgSeparator(cStmt[2].tok) then
  begin
    v1 := GetVar(cStmt[1], []);
    v2 := GetVar(cStmt[3], []);
    SaveVar(cStmt[1], v2);
    SaveVar(cStmt[3], v1);
  end
  else
    ReportError('Type mismatch', 13);
end;

{ ---------------------------------------------------------------- ProcessStatement }

procedure TBasic.ProcessStatement(cStmtIn: TStmt);
var
  cStmt: TStmt;
  t, j: Integer;
  lo, hi: Integer;
  ok: Boolean;
  v: TValueArray;
  tmp: TValueArray;
  x, y: Integer;
begin
  cStmt := cStmtIn;
  if Length(cStmt) = 0 then
    Exit;
  if FLocked and IsLockedOut(cStmt) then
  begin
    ReportError('Permission denied', 70);
    Exit;
  end;
  t := cStmt[0].tok;
  case t of
    9, 10, 11, 12, 13:
      ReportError('Syntax error', 2);
    129:    // END
      begin
        FStopRun := True;
        FRunStatus := 'end';
        if FCurrentLine >= 0 then
        begin
          FHaveContState := True;
          FContState.lineIdx := FLineIdx;
          FContState.statementIdx := FStatementIdx + 1;
        end;
        CloseAllFiles;
      end;
    130: StmtFor(cStmt);
    131: StmtNext(cStmt);
    132: ;     // DATA: all processing is done by READ
    133: StmtInput(cStmt);
    134: StmtDim(cStmt);
    135: StmtRead(cStmt);
    24, 136: StmtLet(cStmt);
    137:    // GOTO
      if (Length(cStmt) > 1) and (cStmt[1].tok = ttNumericLiteral) then
        CmdGoto(Trunc(cStmt[1].narg))
      else
        ReportError('GOTO must have line number', -1);
    138:    // RUN
      if (Length(cStmt) > 1) and (cStmt[1].tok = ttNumericLiteral) then
        CmdRun(Trunc(cStmt[1].narg), False)
      else if Length(cStmt) > 1 then
        CmdRunFile(cStmt)       // RUN "file" [,R]
      else
        CmdRun(-1, False);
    139: StmtIf(cStmt);
    140:    // RESTORE [line]
      if (Length(cStmt) > 1) and (cStmt[1].tok = ttNumericLiteral) then
        CmdRestore(Trunc(cStmt[1].narg))
      else
        CmdRestore(-1);
    141:    // GOSUB
      if (Length(cStmt) > 1) and (cStmt[1].tok = ttNumericLiteral) then
        CmdGosub(Trunc(cStmt[1].narg))
      else
        ReportError('GOSUB must have line number', -1);
    142: StmtReturn;
    217, 143: ;     // ' and REM
    144:    // STOP
      begin
        if FLocked then
        begin
          FRunStatus := 'stop';     // no prompt to stop at: the run simply ends
          FStopRun := True;
        end
        else
        begin
          if FCurrentLine < 0 then
            OutputString(#13#10 + 'Break' + #13#10)
          else
          begin
            OutputString(#13#10 + 'Break in ' + IntToStr(FCurrentLine) + #13#10);
            FHaveContState := True;
            FContState.lineIdx := FLineIdx;
            FContState.statementIdx := FStatementIdx + 1;
          end;
          FStopRun := True;
        end;
      end;
    153:    // CONT
      if not FHaveContState then
        ReportError('Can''t continue', 17)
      else
      begin
        FDirectResume := FContState;
        FHaveDirectResume := True;
        FHaveContState := False;
      end;
    168: StmtResume(cStmt);
    167:    // ERROR n
      begin
        v := EvalTokens(SliceTokens(cStmt, 1, Length(cStmt)));
        if (Length(v) = 0) or (v[0].Kind <> vkNum) or (v[0].N < 1) or (v[0].N > 255) then
          ReportError('Illegal function call', 5)
        else
          ReportError('', Trunc(JsRound(v[0].N)));
      end;
    145, 157: CmdPrint(cStmt);
    146: CmdClear(False);
    147:    // LIST
      begin
        ParseRange(cStmt, lo, hi, ok);
        if ok then
          ListProgram(lo, hi);
      end;
    148:    // NEW
      begin
        FProtectedProgram := False;
        FHaveContState := False;
        FOnErrorLine := 0;
        FInErrorHandler := False;
        SetLength(FProgram, 0);
        FStopRun := True;
        CmdClear(False);
      end;
    149: StmtOn(cStmt);
    151: StmtDef(cStmt);
    161:    // ELSE
      if Length(FCondStack) > 0 then
      begin
        case FCondStack[High(FCondStack)].state of
          0: FCondStack[High(FCondStack)].state := 2;
          1: FCondStack[High(FCondStack)].state := 3;
          2: ReportError('Internal Error on ELSE 2', -1);
          3: ReportError('Internal Error on ELSE 3', -1);
        end;
      end
      else
        ReportError('ELSE without IF', -1);
    162: FTrace := True;      // TRON
    163: FTrace := False;     // TROFF
    164: StmtSwap(cStmt);
    165:    // ERASE
      for j := 1 to High(cStmt) do
        if IsTokenVariable(cStmt[j].tok) then
          EraseVar(cStmt[j]);
    169:    // DELETE
      begin
        ParseRange(cStmt, lo, hi, ok);
        if ok then
          DeleteLines(lo, hi);
      end;
    171: StmtRenum(cStmt);
    172: CmdDefType(cStmt, ttVariableString);
    173: CmdDefType(cStmt, ttVariableInteger);
    174: CmdDefType(cStmt, ttVariableSP);
    175: CmdDefType(cStmt, ttVariableDP);
    177: StmtWhile(cStmt);
    178: StmtWend;
    185: StmtRandomize(cStmt);
    188: CmdLoad(cStmt);
    191:    // COLOR
      begin
        tmp := EvalList(SliceTokens(cStmt, 1, Length(cStmt)));
        x := 0;
        y := 0;
        if (Length(tmp) > 0) and (tmp[0].Kind = vkNum) then x := Trunc(tmp[0].N);
        if (Length(tmp) > 1) and (tmp[1].Kind = vkNum) then y := Trunc(tmp[1].N);
        FTerm.SetColor(x, y);
      end;
    192: FTerm.ClearScreen;      // CLS
    197: OutputString(#8);       // BEEP
    200: ;                       // SCREEN: no effect on terminal programs
    202:    // LOCATE
      begin
        tmp := EvalList(SliceTokens(cStmt, 1, Length(cStmt)));
        FTerm.GetXY(x, y);
        if (Length(tmp) > 0) and (tmp[0].Kind = vkNum) then x := Trunc(tmp[0].N);
        if (Length(tmp) > 1) and (tmp[1].Kind = vkNum) then y := Trunc(tmp[1].N);
        FTerm.GotoXY(x, y);
      end;
    $FFFA, $FE83:    // QUIT, SYSTEM
      begin
        if FSystemMode = smDeny then
          ReportError('Permission denied', 70)
        else
        begin
          FRunStatus := 'system';
          CloseAllFiles;
          if FSystemMode = smExit then
            FTerm.EndSession;
          FStopRun := True;     // SYSTEM leaves BASIC: nothing more runs, whatever the terminal does
        end;
      end;
    158:    // LLIST
      begin
        tmp := nil;
        ListLLIST;
      end;
    160: StmtWidth(cStmt);
    176: CmdLineInput(cStmt);
    183: CmdWrite(cStmt);
    184: StmtOption(cStmt);
    186: CmdOpen(cStmt);
    187: CmdClose(cStmt);
    189: CmdMerge(cStmt);
    190: CmdSave(cStmt);
    201: ;    // KEY: no function key line in a socket session
    $FE81: CmdFiles(cStmt);
    $FE82: CmdField(cStmt);
    $FE84: CmdName(cStmt);
    $FE85: CmdLset(cStmt, False);
    $FE86: CmdLset(cStmt, True);
    $FE87: CmdKill(cStmt);
    $FE88: CmdGetPut(cStmt, True);
    $FE89: CmdGetPut(cStmt, False);
    $FE8A: CloseAllFiles;       // RESET
    $FE8B: CmdCommon(cStmt);
    $FE8C: CmdChain(cStmt);
    $FF83: StmtMidAssign(cStmt);
  else
    if ((t >= 204) and (t <= 244)) or (t >= $FF80) or ((t >= $FD80) and (t < $FE00)) then
      { TO, THEN, STEP, USING, operators and functions cannot start a statement }
      ReportError('Syntax error', 2)
    else
      ReportError('Cmd not implemented: ' + IntToStr(t), -1);
  end;
end;

procedure TBasic.ListLLIST;
var
  lines: TNameList;
  i: Integer;
begin
  lines := ListLines(0, 999999, False);
  i := 0;
  while (i <= High(lines)) and (not FStopRun) do
  begin
    PrinterWrite(lines[i] + #13#10);
    Inc(i);
  end;
end;
