{ SPDX-License-Identifier: GPL-3.0-or-later }
{ basic_lex.inc - tokenizer and parser.  Part of unit Basic. }

function CharAt(const s: AnsiString; i: Integer): Char;   // i is 0 based; #0 beyond the end
begin
  if (i >= 0) and (i < Length(s)) then
    Result := s[i + 1]
  else
    Result := #0;
end;

function IsOperatorCh(c: Char): Boolean;
begin
  Result := (c <> #0) and (Pos(c, '>=<+-*/^\') > 0);
end;

function IsVarTypeCh(c: Char): Boolean;
begin
  Result := (c <> #0) and (Pos(c, '%#$!') > 0);
end;

function IsNumericCh(c: Char): Boolean;
begin
  c := UpCase(c);
  Result := IsDigitCh(c) or ((c <> #0) and (Pos(c, '&H-+E.') > 0));
end;

function TrimJs(const s: AnsiString): AnsiString;
begin
  Result := Trim(s);
end;

{ does the text start with an exponent sign and digits: /^[+-]?[0-9]/ }
function StartsSignedDigit(const s: AnsiString): Boolean;
var
  i: Integer;
begin
  i := 1;
  if (i <= Length(s)) and (s[i] in ['+', '-']) then
    Inc(i);
  Result := (i <= Length(s)) and IsDigitCh(s[i]);
end;

{ length of the &H / &O constant at the start of s, 0 if there is none }
function RadixLiteralLength(const s: AnsiString): Integer;
var
  i, n: Integer;
begin
  Result := 0;
  n := Length(s);
  if (n < 2) or (s[1] <> '&') then
    Exit;
  if (UpCase(s[2]) = 'H') and (n >= 3) and IsHexDigitCh(s[3]) then
  begin
    i := 3;
    while (i <= n) and IsHexDigitCh(s[i]) do
      Inc(i);
    Result := i - 1;
    Exit;
  end;
  i := 2;
  if UpCase(s[i]) = 'O' then
    Inc(i);
  if (i <= n) and (s[i] in ['0'..'7']) then
  begin
    while (i <= n) and (s[i] in ['0'..'7']) do
      Inc(i);
    Result := i - 1;
  end;
end;

function IsKeywordName(const name: AnsiString): Boolean;
begin
  Result := KeywordByName(name) >= 0;
end;

function TBasic.GetNextToken(const lineIn: AnsiString): TLexResult;
var
  line: AnsiString;
  i, n, k, kw: Integer;
  fChar, ch, lc: Char;
  done, validPlusMinus, isHex, expLetter, expOk: Boolean;
  typ: Integer;
  suffix: Char;
  tokenStr, remainStr, twoChar: AnsiString;
  hasType: Boolean;
begin
  line := TrimJs(lineIn);
  n := Length(line);
  typ := ttNone;
  i := 0;
  done := False;
  suffix := #0;
  fChar := CharAt(line, 0);
  if (fChar = '&') and (RadixLiteralLength(line) > 0) then
  begin
    typ := ttNumericLiteral;
    i := RadixLiteralLength(line);
  end
  else if fChar = '"' then
  begin
    typ := ttStringLiteral;
    i := 1;
    while not done do
    begin
      if i = n then
        done := True;       // an unterminated string runs to the end of the line, as in GW-BASIC
      if CharAt(line, i) = '"' then
        done := True;
      Inc(i);
    end;
  end
  else if fChar = '?' then
  begin
    typ := 145;
    i := 1;
  end
  else if fChar = '(' then begin typ := ttOpenParen; i := 1; end
  else if fChar = '[' then begin typ := ttOpenBracket; i := 1; end
  else if fChar = ']' then begin typ := ttCloseBracket; i := 1; end
  else if fChar = ')' then begin typ := ttCloseParen; i := 1; end
  else if fChar = '''' then
  begin
    typ := 217;
    i := n;
  end
  else if IsOperatorCh(fChar) then
  begin
    typ := ttOperator;
    i := 1;
  end
  else if IsNumericCh(fChar) and (UpCase(fChar) <> 'E') and (UpCase(fChar) <> 'H') then
  begin
    typ := ttNumericLiteral;
    validPlusMinus := False;
    isHex := False;
    while not done do
    begin
      Inc(i);
      ch := UpCase(CharAt(line, i));
      if ch = 'H' then
        isHex := True;
      { E and D start an exponent (1E5, 1.5D-3) only when digits follow, so 30ELSE is 30 then ELSE }
      expLetter := (not isHex) and ((ch = 'E') or (ch = 'D'));
      expOk := expLetter and StartsSignedDigit(Copy(line, i + 2, n));
      if expLetter then
      begin
        if not expOk then done := True;
      end
      else if (ch <> #0) and (not IsNumericCh(ch)) then
        done := True;
      if done and IsHexDigitCh(ch) and isHex then
        done := False;
      if i = n then
        done := True;
      if (ch = '-') and (not validPlusMinus) then
        done := True;
      if (ch = '+') and (not validPlusMinus) then
        done := True;
      validPlusMinus := False;
      if expLetter and expOk then
        validPlusMinus := True;
    end;
    { optional type suffix: 1# is double, 1! is single }
    if (CharAt(line, i) = '#') or (CharAt(line, i) = '!') then
      suffix := CharAt(line, i);
  end
  else if fChar = ':' then
  begin
    typ := ttSeparator;
    i := 1;
  end
  else if (fChar = ';') or (fChar = ',') then
  begin
    typ := ttArgSeparator;
    i := 1;
  end
  else if IsLetterCh(fChar) then
  begin
    typ := ttAlpha;
    while not done do
    begin
      Inc(i);
      if not IsNameCh(CharAt(line, i)) then
        done := True;
      if i = n then
        done := True;
      if IsVarTypeCh(CharAt(line, i)) then
      begin
        done := True;
        if (CharAt(line, i) = '#') and IsKeywordName(UpperCase(Copy(line, 1, i))) then
          Break;          // keyword directly followed by a file number, as in PRINT#1
        Inc(i);
        typ := ttVariable;
      end;
    end;
  end
  else if fChar = '#' then
  begin
    typ := ttFileHash;
    i := 1;
  end
  else
  begin
    Inc(i);
    FLineError := True;
    ReportError('Syntax error', 2);     // a character BASIC does not know
    typ := 143;
  end;

  if (typ = ttStringLiteral) or (typ = 217) then
    tokenStr := Copy(line, 1, i)         // strings and remarks keep their case
  else
    tokenStr := UpperCase(Copy(line, 1, i));
  remainStr := Copy(line, i + 1, n);
  if suffix <> #0 then
    remainStr := Copy(line, i + 2, n);
  if (typ = ttAlpha) or (typ = ttOperator) or (typ = ttVariable) then
  begin
    kw := KeywordByName(tokenStr);
    if kw >= 0 then
      typ := Keywords[kw].token
    else
      typ := ttVariable;
  end;
  if typ = 143 then
  begin
    { the text after REM (one space is only a separator); REMARK is REM ARK in GW-BASIC }
    remainStr := '';
    tokenStr := Copy(line, 4, n);
    if (Length(tokenStr) > 0) and (tokenStr[1] = ' ') then
      tokenStr := Copy(tokenStr, 2, Length(tokenStr));
  end;
  if typ = 217 then
    tokenStr := Copy(tokenStr, 2, Length(tokenStr));
  if typ = ttVariable then
  begin
    twoChar := Copy(tokenStr, 1, 2);
    lc := #0;
    if Length(tokenStr) > 0 then
      lc := tokenStr[Length(tokenStr)];
    hasType := True;
    case lc of
      '$': if twoChar = 'FN' then typ := ttUserFunctionString else typ := ttVariableString;
      '%': if twoChar = 'FN' then typ := ttUserFunctionInteger else typ := ttVariableInteger;
      '!': if twoChar = 'FN' then typ := ttUserFunctionSP else typ := ttVariableSP;
      '#': if twoChar = 'FN' then typ := ttUserFunctionDP else typ := ttVariableDP;
    else
      begin
        hasType := False;
        if twoChar = 'FN' then typ := ttUserFunctionImplied else typ := ttVariableImplied;
      end;
    end;
    if hasType then
      SetLength(tokenStr, Length(tokenStr) - 1);
  end;
  Result.typ := typ;
  Result.tokenStr := tokenStr;
  Result.remainStr := remainStr;
  Result.suffix := suffix;
end;

{ Number(s) of JavaScript for the numeric strings the tokenizer produces; False for NaN }
function ParseJsNumber(const s: AnsiString; out v: Double): Boolean;
var
  i, n, k, p10, ex, used: Integer;
  mant: AnsiString;
  seen, expNeg: Boolean;
  fracDigits: Integer;
begin
  Result := False;
  v := 0;
  n := Length(s);
  i := 1;
  mant := '';
  seen := False;
  while (i <= n) and IsDigitCh(s[i]) do begin mant := mant + s[i]; seen := True; Inc(i); end;
  fracDigits := 0;
  if (i <= n) and (s[i] = '.') then
  begin
    Inc(i);
    while (i <= n) and IsDigitCh(s[i]) do begin mant := mant + s[i]; seen := True; Inc(fracDigits); Inc(i); end;
  end;
  if not seen then Exit;
  p10 := -fracDigits;
  if (i <= n) and (UpCase(s[i]) = 'E') then
  begin
    k := i + 1;
    expNeg := False;
    if (k <= n) and (s[k] in ['+', '-']) then begin expNeg := s[k] = '-'; Inc(k); end;
    if (k > n) or (not IsDigitCh(s[k])) then Exit;
    ex := 0;
    used := 0;
    while (k <= n) and IsDigitCh(s[k]) do
    begin
      if used < 6 then ex := ex * 10 + (Ord(s[k]) - 48);
      Inc(used);
      Inc(k);
    end;
    if expNeg then ex := -ex;
    p10 := p10 + ex;
    i := k;
  end;
  if i <= n then Exit;     // trailing junk: NaN
  v := DecToDouble(mant, p10);
  Result := True;
end;

{ Tokenize the items of a DATA statement.  GW-BASIC treats them as raw text: "quoted" strings,
  numbers, or unquoted text that keeps its case, internal spaces and punctuation.  Items are
  appended to toks separated by comma tokens.  Returns the rest of the line (starting at the ':'
  if any). }
function TBasic.TokenizeDataItems(const text: AnsiString; var toks: TTokenList): AnsiString;
var
  items: array of AnsiString;
  cur, item, rest, numS: AnsiString;
  inQuote: Boolean;
  i, n, close, q: Integer;
  ch: Char;
  t: TToken;
  v: Double;
  ok, signOk: Boolean;
  j: Integer;

  procedure AddTok(const x: TToken);
  begin
    SetLength(toks, Length(toks) + 1);
    toks[High(toks)] := x;
  end;

begin
  SetLength(items, 0);
  cur := '';
  inQuote := False;
  i := 1;
  n := Length(text);
  while i <= n do
  begin
    ch := text[i];
    if ch = '"' then
    begin
      inQuote := not inQuote;
      cur := cur + ch;
    end
    else if (ch = ':') and (not inQuote) then
      Break
    else if (ch = ',') and (not inQuote) then
    begin
      SetLength(items, Length(items) + 1);
      items[High(items)] := cur;
      cur := '';
    end
    else
      cur := cur + ch;
    Inc(i);
  end;
  rest := Copy(text, i, n);
  if (Length(Trim(cur)) > 0) or (Length(items) > 0) then
  begin
    SetLength(items, Length(items) + 1);
    items[High(items)] := cur;
  end;
  for q := 0 to High(items) do
  begin
    item := Trim(items[q]);
    if q > 0 then
    begin
      t := NewToken(ttArgSeparator);
      t.sarg := ',';
      AddTok(t);
    end;
    if (Length(item) > 0) and (item[1] = '"') then
    begin
      close := Pos('"', Copy(item, 2, Length(item)));
      if close = 0 then
        close := Length(item)       // as JS: indexOf("\"", 1) < 0 -> item.length
      else
        close := close + 1;
      t := NewToken(ttStringLiteral);
      t.sarg := Copy(item, 2, close - 2);
      AddTok(t);
      Continue;
    end;
    { number: [+-] (digits[.digits] | .digits) [eE[+-]digits] }
    numS := item;
    signOk := True;
    ok := False;
    if (Length(numS) > 0) then
    begin
      j := 1;
      if numS[j] in ['+', '-'] then Inc(j);
      numS := Copy(numS, j, Length(numS));
      ok := ParseJsNumber(numS, v) and (Length(numS) > 0) and (IsDigitCh(numS[1]) or (numS[1] = '.'));
      if ok and (item[1] = '-') then v := -v;
    end;
    if ok then
    begin
      t := NewToken(ttNumericLiteral);
      t.narg := v;
      AddTok(t);
    end
    else if (RadixLiteralLength(item) = Length(item)) and (Length(item) > 2) then
    begin
      t := NewToken(ttNumericLiteral);
      v := 0;
      if UpCase(item[2]) = 'H' then
        for j := 3 to Length(item) do v := v * 16 + StrToInt('$' + item[j])
      else
      begin
        j := 2;
        if UpCase(item[j]) = 'O' then Inc(j);
        for j := j to Length(item) do v := v * 8 + (Ord(item[j]) - 48);
      end;
      t.narg := v;
      AddTok(t);
    end
    else
    begin
      t := NewToken(ttStringLiteral);
      t.sarg := item;
      t.unquoted := True;
      AddTok(t);
    end;
  end;
  Result := rest;
end;

function TBasic.TokenizeLine(const line: AnsiString): TTokenList;
var
  wLine, lineNum, ts, octStr: AnsiString;
  ctr: Integer;
  hasLineNum, isRadix, hasD: Boolean;
  radixKind: Char;
  res: TLexResult;
  cTok: TToken;
  toks: TTokenList;
  v: Double;
  j: Integer;
  ok: Boolean;

  procedure AddTok(const x: TToken);
  begin
    SetLength(toks, Length(toks) + 1);
    toks[High(toks)] := x;
  end;

begin
  SetLength(toks, 0);
  wLine := Trim(line);
  FLineError := False;
  FCurrentLine := -1;      // errors while tokenizing are reported without a line number
  ctr := 1;
  lineNum := '';
  hasLineNum := False;
  while (ctr <= Length(wLine)) and IsDigitCh(wLine[ctr]) do
  begin
    lineNum := lineNum + wLine[ctr];
    hasLineNum := True;
    Inc(ctr);
  end;
  wLine := Trim(Copy(wLine, ctr, Length(wLine)));
  cTok := NewToken(ttLineNumber);
  if hasLineNum then
    cTok.narg := DecToDouble(lineNum, 0)
  else
    cTok.narg := -1;
  AddTok(cTok);
  while Length(wLine) > 0 do
  begin
    res := GetNextToken(wLine);
    cTok := NewToken(res.typ);
    cTok.sarg := res.tokenStr;
    case res.typ of
      ttNumericLiteral:
        begin
          ts := Trim(res.tokenStr);
          isRadix := (Length(ts) > 0) and (ts[1] = '&');
          radixKind := #0;
          if isRadix then
          begin
            if (Length(ts) > 1) and (UpCase(ts[2]) = 'H') then radixKind := 'H' else radixKind := 'O';
          end;
          hasD := (not isRadix) and (Pos('D', UpperCase(ts)) > 0);
          if hasD then
            ts := StringReplace(UpperCase(ts), 'D', 'E', []);
          ok := False;
          v := 0;
          if isRadix then
          begin
            if radixKind = 'H' then
            begin
              if Length(ts) > 2 then
              begin
                ok := True;
                for j := 3 to Length(ts) do
                  if IsHexDigitCh(ts[j]) then v := v * 16 + StrToInt('$' + ts[j]) else ok := False;
              end;
            end
            else
            begin
              octStr := Copy(ts, 2, Length(ts));
              if (Length(octStr) > 0) and (UpCase(octStr[1]) = 'O') then
                octStr := Copy(octStr, 2, Length(octStr));
              if Length(octStr) > 0 then
              begin
                ok := True;
                for j := 1 to Length(octStr) do
                  if octStr[j] in ['0'..'7'] then v := v * 8 + (Ord(octStr[j]) - 48) else ok := False;
              end;
            end;
          end
          else
            ok := ParseJsNumber(ts, v);
          if not ok then
            ReportError('Invalid numeric: ' + ts, -1)
          else
          begin
            cTok.narg := v;
            if isRadix and (v >= 32768) and (v <= 65535) then
              cTok.narg := v - 65536;       // &HFFFF is -1
            if radixKind <> #0 then
              cTok.radix := radixKind;      // so LIST shows &HFF, not 255
            if hasD then
              cTok.dbl := True;
            if res.suffix = '#' then
              cTok.dbl := True              // double precision constant
            else if res.suffix = '!' then
              cTok.sng := True;             // single precision constant
          end;
        end;
      ttStringLiteral:
        begin
          // a string without a closing quote runs to the end of the line (GW-BASIC allows it)
          if (Length(res.tokenStr) >= 2) and (res.tokenStr[Length(res.tokenStr)] = '"') then
            cTok.sarg := Copy(res.tokenStr, 2, Length(res.tokenStr) - 2)
          else
            cTok.sarg := Copy(res.tokenStr, 2, Length(res.tokenStr));
        end;
    end;
    AddTok(cTok);
    wLine := res.remainStr;
    if res.typ = 132 then     // DATA: items are raw text up to an unquoted ':'
      wLine := TokenizeDataItems(wLine, toks);
  end;
  Result := toks;
end;

{ ---------------------------------------------------------------- parser }

{ attach the subscripts / arguments in (...) to the variable or function in front of them }
function TBasic.FixArrayVars(const lineObj: TTokenList): TTokenList;
var
  ctr, pCtr, n: Integer;
  dimObj: TTokenList;
  tmpToken: TToken;
  fixed: TTokenList;
begin
  SetLength(fixed, 0);
  ctr := 0;
  n := Length(lineObj);
  while ctr < n do
  begin
    if (ctr < n - 1) and (IsTokenVariable(lineObj[ctr].tok) or IsTokenUserFunction(lineObj[ctr].tok)) and
       ((lineObj[ctr + 1].tok = ttOpenParen) or (lineObj[ctr + 1].tok = ttOpenBracket)) then
    begin
      tmpToken := lineObj[ctr];
      Inc(ctr, 2);
      pCtr := 1;
      SetLength(dimObj, 0);
      while (pCtr > 0) and (ctr < n) do
      begin
        if (lineObj[ctr].tok = ttOpenParen) or (lineObj[ctr].tok = ttOpenBracket) then
          Inc(pCtr);
        if (lineObj[ctr].tok = ttCloseParen) or (lineObj[ctr].tok = ttCloseBracket) then
          Dec(pCtr);
        if pCtr > 0 then
        begin
          SetLength(dimObj, Length(dimObj) + 1);
          dimObj[High(dimObj)] := lineObj[ctr];
        end;
        Inc(ctr);
      end;
      Dec(ctr);
      tmpToken.dims := FixArrayVars(dimObj);
      tmpToken.hasDims := True;
      SetLength(fixed, Length(fixed) + 1);
      fixed[High(fixed)] := tmpToken;
    end
    else
    begin
      SetLength(fixed, Length(fixed) + 1);
      fixed[High(fixed)] := lineObj[ctr];
    end;
    Inc(ctr);
  end;
  Result := fixed;
end;

{ split a tokenized line into statements at :, THEN and ELSE (stmts[0] is the line number) }
function TBasic.ParseLine(const tokens: TTokenList): TProgramLine;
var
  lineObj: TTokenList;
  ctr: Integer;
  lineStart: Boolean;
  currLine: TStmt;
  stmts: TStmtArray;

  procedure PushStmt(const st: TStmt);
  begin
    SetLength(stmts, Length(stmts) + 1);
    stmts[High(stmts)] := st;
  end;

  procedure AddTok(const x: TToken);
  begin
    SetLength(currLine, Length(currLine) + 1);
    currLine[High(currLine)] := x;
  end;

begin
  SetLength(stmts, 0);
  SetLength(currLine, 0);
  lineObj := FixArrayVars(tokens);
  { the line number token is first and has no subscripts }
  SetLength(currLine, 1);
  currLine[0] := lineObj[0];
  PushStmt(currLine);
  SetLength(currLine, 0);
  ctr := 1;
  lineStart := True;
  while ctr < Length(lineObj) do
  begin
    if lineStart and IsTokenVariable(lineObj[ctr].tok) then
    begin
      if ctr < Length(lineObj) - 1 then
        if lineObj[ctr + 1].tok = 231 then
          AddTok(NewToken(ttImpliedLet));
      { A statement that starts with a name but has no = is a Syntax error when it runs
        (ProcessStatement).  GW-BASIC does not check lines as they are entered or loaded. }
    end;
    if lineObj[ctr].tok = ttSeparator then
    begin
      lineStart := True;
      PushStmt(currLine);
      SetLength(currLine, 0);
    end
    else if lineObj[ctr].tok = 205 then        // THEN
    begin
      AddTok(lineObj[ctr]);
      lineStart := True;
      PushStmt(currLine);
      SetLength(currLine, 0);
    end
    else if lineObj[ctr].tok = 161 then        // ELSE
    begin
      lineStart := True;
      PushStmt(currLine);
      SetLength(currLine, 0);
      AddTok(lineObj[ctr]);
      PushStmt(currLine);
      SetLength(currLine, 0);
    end
    else
    begin
      AddTok(lineObj[ctr]);
      lineStart := False;
    end;
    Inc(ctr);
  end;
  if Length(currLine) > 0 then
    PushStmt(currLine);
  Result.number := Trunc(lineObj[0].narg);
  Result.stmts := stmts;
end;

{ ---------------------------------------------------------------- expression parser }

{ turn an infix token list into RPN (shunting yard).  Function calls get a functionArgEnd marker
  in front of their arguments; separators stay in the output. }
function TBasic.ParseExpression(const lineIn: TTokenList): TTokenList;
var
  lineObj, outQ, opStack: TTokenList;
  ctr, pState, sp: Integer;
  t: TToken;
  prec1, prec2: Double;
  r1, r2: Boolean;
  merged: TToken;
  nxt: Integer;

  procedure PushOut(const x: TToken);
  begin
    SetLength(outQ, Length(outQ) + 1);
    outQ[High(outQ)] := x;
  end;

  procedure PushOp(const x: TToken);
  begin
    SetLength(opStack, Length(opStack) + 1);
    opStack[High(opStack)] := x;
  end;

  function PopOp: TToken;
  begin
    Result := opStack[High(opStack)];
    SetLength(opStack, Length(opStack) - 1);
  end;

  procedure Merge(newTok: Integer; const txt: AnsiString);
  var
    j: Integer;
  begin
    merged := NewToken(newTok);
    merged.sarg := txt;
    lineObj[ctr] := merged;
    for j := ctr + 1 to High(lineObj) - 1 do
      lineObj[j] := lineObj[j + 1];
    SetLength(lineObj, Length(lineObj) - 1);
  end;

begin
  SetLength(outQ, 0);
  SetLength(opStack, 0);
  lineObj := Copy(lineIn, 0, Length(lineIn));
  { fix unary minus tokens and <> <= >= }
  pState := 1;
  ctr := 0;
  while ctr < Length(lineObj) do
  begin
    if lineObj[ctr].tok = 234 then           // -
    begin
      if pState = 1 then
        lineObj[ctr].tok := 26;              // unary minus
      pState := 1;                           // an operand must follow, so another - is unary
    end
    else if (lineObj[ctr].tok = 19) or (lineObj[ctr].tok = 21) then
      pState := 1
    else if IsTokenArgSeparator(lineObj[ctr].tok) then
      pState := 1
    else if IsTokenOperator(lineObj[ctr].tok) then
      pState := 1
    else
      pState := 0;
    if ctr < Length(lineObj) - 1 then
    begin
      nxt := lineObj[ctr + 1].tok;
      case lineObj[ctr].tok of
        231:      // =
          if nxt = 232 then Merge(29, '<=')
          else if nxt = 230 then Merge(28, '>=');
        232:      // <
          if nxt = 231 then Merge(29, '<=')
          else if nxt = 230 then Merge(27, '<>');
        230:      // >
          if nxt = 231 then Merge(28, '>=')
          else if nxt = 232 then Merge(27, '<>');
      end;
    end;
    Inc(ctr);
  end;
  for ctr := 0 to High(lineObj) do
  begin
    t := lineObj[ctr];
    if IsTokenLiteral(t.tok) or IsTokenFunctionNoArgs(t.tok) or (t.tok = 30) or
       IsTokenUserFunction(t.tok) or IsTokenVariable(t.tok) then
      PushOut(t)
    else if IsTokenFunction(t.tok) then
    begin
      PushOp(t);
      PushOut(NewToken(ttFunctionArgEnd));
    end
    else if IsTokenOpen(t.tok) then
      PushOp(t)
    else if IsTokenClose(t.tok) then
    begin
      while (Length(opStack) > 0) and (not IsTokenOpen(opStack[High(opStack)].tok)) do
        PushOut(PopOp);
      if (Length(opStack) > 0) and IsTokenOpen(opStack[High(opStack)].tok) then
        PopOp;                                 // remove the (
      if (Length(opStack) > 0) and IsTokenFunction(opStack[High(opStack)].tok) then
        PushOut(PopOp);
    end
    else if IsTokenArgSeparator(t.tok) then
    begin
      while (Length(opStack) > 0) and (not IsTokenOpen(opStack[High(opStack)].tok)) do
        PushOut(PopOp);
      PushOut(t);
    end
    else if IsTokenOperator(t.tok) then
    begin
      { prefix operators (unary minus, NOT) never pop pending operators }
      OperatorInfo(t.tok, prec1, r1);
      while (Length(opStack) > 0) and (t.tok <> 26) and (t.tok <> 211) and
            IsTokenOperator(opStack[High(opStack)].tok) do
      begin
        OperatorInfo(opStack[High(opStack)].tok, prec2, r2);
        if (prec2 > prec1) or ((prec2 = prec1) and (not r1)) then
          PushOut(PopOp)
        else
          Break;
      end;
      PushOp(t);
    end;
  end;
  while Length(opStack) > 0 do
    PushOut(PopOp);
  Result := outQ;
end;
