{ SPDX-License-Identifier: GPL-3.0-or-later }
{ basic_num.inc - static types of expressions, arithmetic, VAL.  Part of unit Basic. }

{ ---- static types: i integer, s single, d double, t string (o separator / TAB) ---- }

{ type and value of a numeric literal token, cached on the token }
procedure TBasic.LitInfo(var tk: TToken);
var
  a: Double;
begin
  a := tk.narg;
  if tk.dbl then
  begin
    tk.lt := 'd';
    tk.lv := a;
  end
  else if tk.sng then
  begin
    tk.lt := 's';
    tk.lv := FRoundS(a);
  end
  else if not FitsDigits(a, 7) then
  begin
    tk.lt := 'd';       // more than 7 digits: double precision constant
    tk.lv := a;
  end
  else
  begin
    if (Frac(a) = 0) and (Abs(a) <= 32767) then
      tk.lt := 'i'
    else
      tk.lt := 's';
    tk.lv := FRoundS(a);
  end;
end;

{ a numeric constant as LIST shows it: hex and octal as typed, the rest in the same format as PRINT }
function TBasic.ListNumber(var item: TToken): AnsiString;
var
  u: Double;
begin
  if item.radix <> #0 then
  begin
    u := item.narg;
    if u < 0 then
      u := u + 65536;
    if (Frac(u) = 0) and (u >= 0) and (u <= 65535) then
    begin
      if item.radix = 'H' then
        Result := '&H' + UpperCase(IntToHex(Trunc(u), 1))
      else
        Result := '&O' + OctStr(Trunc(u));
      Exit;
    end;
  end;
  LitInfo(item);
  if item.dbl then
    Result := FmtNum(item.narg, True) + '#'
  else if item.sng then
    Result := FmtNum(item.lv, False) + '!'
  else if item.lt = 'd' then
    Result := FmtNum(item.narg, True)
  else
    Result := FmtNum(item.lv, False);
end;

{ is the - at list[k] a unary minus (-A, 2^-1) rather than a subtraction (A-B)? }
function TBasic.IsUnaryMinusAt(const list: TTokenList; k: Integer): Boolean;
var
  p: TToken;
  operand: Boolean;
begin
  if (list[k].tok <> 234) or (k = 0) then
  begin
    Result := list[k].tok = 234;
    Exit;
  end;
  p := list[k - 1];
  operand := (p.tok = ttNumericLiteral) or (p.tok = ttStringLiteral) or
    IsTokenVariable(p.tok) or IsTokenUserFunction(p.tok) or IsTokenClose(p.tok) or
    IsTokenFunctionNoArgs(p.tok);
  Result := not operand;
end;

function TBasic.VarType(const tk: TToken): Char;
var
  t: Integer;
begin
  t := tk.tok;
  if (t = ttVariableImplied) or (t = ttUserFunctionImplied) then
    t := FImpliedType[ImpliedIndex(tk.sarg)];
  case t of
    ttVariableDP, ttUserFunctionDP: Result := 'd';
    ttVariableInteger, ttUserFunctionInteger: Result := 'i';
    ttVariableString, ttUserFunctionString: Result := 't';
  else
    Result := 's';
  end;
end;

{ Walk an RPN expression the way EvaluateExpression does, but with types instead of values.  Sets
  rt (result type) on operator and function tokens, at (type of the first argument) on function
  tokens, and returns the type of every element EvaluateExpression will return (separators and
  TAB are 'o'). }
function TBasic.TypeExpression(var expObj: TTokenList): AnsiString;
var
  ts: AnsiString;       // type stack; 'm' is the function argument marker
  outT: AnsiString;
  fdepth, i, t: Integer;
  first, rt, a, b, r: Char;
  c: Char;
begin
  ts := '';
  outT := '';
  fdepth := 0;
  first := #0;
  for i := 0 to High(expObj) do
  begin
    t := expObj[i].tok;
    if (t >= 206) and IsTokenFunction(t) then
    begin
      Dec(fdepth);
      first := #0;
      while (Length(ts) > 0) and (ts[Length(ts)] <> 'm') do
      begin
        first := ts[Length(ts)];
        SetLength(ts, Length(ts) - 1);
      end;
      if Length(ts) > 0 then
        SetLength(ts, Length(ts) - 1);
      if t = 206 then      // TAB goes straight to the output
      begin
        if fdepth = 0 then
        begin
          if Length(ts) > 0 then
          begin
            outT := outT + ts[Length(ts)];
            SetLength(ts, Length(ts) - 1);
          end;
          outT := outT + 'o';
        end;
        Continue;
      end;
      case t of
        $FF81, $FF82, $FF83, $FF93, $FF96, $FF99, $FF9A, 214, $FF98, $FFA6, $FFA7, $FD84, $FD85, $FD86, 210:
          rt := 't';
        $FF92, $FF95, 216, $FF9C, $FFA3, $FFA4, $FFA5, $FF91, $FF9B, $FD81, $FF84, $FF8F:
          rt := 'i';
        $FF88, $FF9D, $FD82, $FF94:
          rt := 's';
        $FF9E, $FD83:
          rt := 'd';
        $FF85, $FF9F, $FF86:    // INT FIX ABS keep the type of their argument
          if first = 'd' then rt := 'd'
          else if first = 'i' then rt := 'i'
          else rt := 's';
      else                      // SQR SIN COS TAN ATN LOG EXP: double for a double argument
        if first = 'd' then rt := 'd' else rt := 's';
      end;
      expObj[i].rt := rt;
      expObj[i].at := first;
      ts := ts + rt;
      Continue;
    end;
    case t of
      25:
        begin
          Inc(fdepth);
          ts := ts + 'm';
        end;
      26, 19: ;             // unary minus keeps its type
      8:
        if fdepth = 0 then
        begin
          if Length(ts) > 0 then
          begin
            outT := outT + ts[Length(ts)];
            SetLength(ts, Length(ts) - 1);
          end;
          outT := outT + 'o';
        end;
      ttNumericLiteral:
        begin
          LitInfo(expObj[i]);
          ts := ts + expObj[i].lt;
        end;
      ttStringLiteral: ts := ts + 't';
      30:                   // user function argument, typed by the DEF FN parameter
        begin
          c := expObj[i].at;
          if c = #0 then c := 's';
          ts := ts + c;
        end;
      211:                  // NOT
        begin
          if Length(ts) > 0 then
            SetLength(ts, Length(ts) - 1);
          ts := ts + 'i';
        end;
    else
      if IsTokenVariable(t) or IsTokenUserFunction(t) then
        ts := ts + VarType(expObj[i])
      else if IsTokenFunctionNoArgs(t) then
      begin
        case t of
          $FE94: ts := ts + 's';                // TIMER
          $FE8D, $FE8E, 222: ts := ts + 't';    // DATE$ TIME$ INKEY$
        else
          ts := ts + 'i';                       // ERL ERR CSRLIN
        end;
      end
      else if IsTokenOperator(t) then
      begin
        b := #0; a := #0;
        if Length(ts) > 0 then begin b := ts[Length(ts)]; SetLength(ts, Length(ts) - 1); end;
        if Length(ts) > 0 then begin a := ts[Length(ts)]; SetLength(ts, Length(ts) - 1); end;
        case t of
          233: if (a = 't') or (b = 't') then r := 't' else r := MxType(a, b);
          234, 235: r := MxType(a, b);
          236, 237:
            begin
              r := MxType(a, b);
              if r = 'i' then r := 's';
            end;
        else
          r := 'i';         // comparisons, logic, \ and MOD
        end;
        expObj[i].rt := r;
        ts := ts + r;
      end;
    end;
  end;
  if Length(ts) > 0 then
    outT := outT + ts[Length(ts)];
  Result := outT;
end;

{ BASIC arithmetic on two values.  If the result is not double precision (rt) and both operands
  are single precision, the result is rounded to single precision (as GW-BASIC does); overflow is
  reported like GW-BASIC (message, then carry on with the largest value).  op is + - * / ^ }
function TBasic.Arith(const a, b: TValue; op: Char; rt: Char): TValue;
var
  r, maxv: Double;
  single: Boolean;
begin
  if (a.Kind <> vkNum) or (b.Kind <> vkNum) then
  begin
    if (op = '+') and (a.Kind = vkStr) and (b.Kind = vkStr) then
    begin
      Result := StrV(a.S + b.S);
      if (FLimits.MaxStringLength > 0) and (Length(Result.S) > FLimits.MaxStringLength) then
      begin
        ReportError('String too long', 15);
        Result := StrV('');
      end;
      Exit;
    end;
    ReportError('Type mismatch', 13);
    Result := NumV(0);
    Exit;
  end;
  case op of
    '+': r := a.N + b.N;
    '-': r := a.N - b.N;
    '*': r := a.N * b.N;
    '/': r := a.N / b.N;
  else
    r := CPow(a.N, b.N);
  end;
  if IsNan(r) then
  begin
    ReportError('Illegal function call', 5);
    Result := NumV(0);
    Exit;
  end;
  single := (rt <> 'd') and IsSingleExact(a.N) and IsSingleExact(b.N);
  if single then
    maxv := SINGLE_MAX
  else
    maxv := MaxDouble;
  if IsInfinite(r) or (Abs(r) > maxv) then
  begin
    SoftError(6);
    if r < 0 then
      Result := NumV(-maxv)
    else
      Result := NumV(maxv);
    Exit;
  end;
  if single then
    Result := NumV(FRoundS(r))
  else
    Result := NumV(r);
end;

{ single precision result for a function of a single precision argument (rt from TypeExpression) }
function TBasic.Sf(x, r: Double; rt: Char): Double;
begin
  if rt = 'd' then
    Result := r
  else if IsSingleExact(x) then
    Result := FRoundS(r)
  else
    Result := r;
end;

{ VAL(): leading number of a string, 0 if there is none }
function TBasic.ValOf(const str: AnsiString): Double;
var
  i, n, j, st: Integer;
  t: AnsiString;
  h: Double;
  digits, mant: AnsiString;
  p10, k: Integer;
  neg, seenDigit: Boolean;
  ex: Integer;
  expNeg: Boolean;
begin
  Result := 0;
  i := 1;
  n := Length(str);
  while (i <= n) and (str[i] in [' ', #9, #13, #10]) do
    Inc(i);
  t := Copy(str, i, n);
  n := Length(t);
  if n = 0 then Exit;
  if (t[1] = '&') and (n >= 2) and (UpCase(t[2]) = 'H') and (n >= 3) and IsHexDigitCh(t[3]) then
  begin
    h := 0;
    j := 3;
    while (j <= n) and IsHexDigitCh(t[j]) do
    begin
      h := h * 16 + StrToInt('$' + t[j]);
      Inc(j);
    end;
    if (h >= 32768) and (h <= 65535) then h := h - 65536;
    Result := h;
    Exit;
  end;
  if t[1] = '&' then
  begin
    j := 2;
    if (j <= n) and (UpCase(t[j]) = 'O') then Inc(j);
    if (j <= n) and (t[j] in ['0'..'7']) then
    begin
      h := 0;
      while (j <= n) and (t[j] in ['0'..'7']) do
      begin
        h := h * 8 + (Ord(t[j]) - 48);
        Inc(j);
      end;
      if (h >= 32768) and (h <= 65535) then h := h - 65536;
      Result := h;
    end;
    Exit;
  end;
  { [+-] digits [. digits] [e|d [+-] digits] }
  j := 1;
  neg := False;
  if t[j] in ['+', '-'] then
  begin
    neg := t[j] = '-';
    Inc(j);
  end;
  mant := '';
  p10 := 0;
  seenDigit := False;
  while (j <= n) and IsDigitCh(t[j]) do
  begin
    mant := mant + t[j];
    seenDigit := True;
    Inc(j);
  end;
  if (j <= n) and (t[j] = '.') then
  begin
    Inc(j);
    st := j;
    while (j <= n) and IsDigitCh(t[j]) do
    begin
      mant := mant + t[j];
      seenDigit := True;
      Inc(j);
    end;
    p10 := -(j - st);
  end;
  if not seenDigit then Exit;
  if (j <= n) and (UpCase(t[j]) in ['E', 'D']) then
  begin
    k := j + 1;
    expNeg := False;
    if (k <= n) and (t[k] in ['+', '-']) then
    begin
      expNeg := t[k] = '-';
      Inc(k);
    end;
    if (k <= n) and IsDigitCh(t[k]) then
    begin
      ex := 0;
      while (k <= n) and IsDigitCh(t[k]) do
      begin
        if ex < 100000 then ex := ex * 10 + (Ord(t[k]) - 48);
        Inc(k);
      end;
      if expNeg then ex := -ex;
      p10 := p10 + ex;
    end;
  end;
  digits := mant;
  Result := DecToDouble(digits, p10);
  if neg then Result := -Result;
  if IsNan(Result) then
    Result := 0;
  Result := SingleOrDouble(Result);
end;
