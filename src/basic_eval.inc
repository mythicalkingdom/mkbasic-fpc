{ SPDX-License-Identifier: GPL-3.0-or-later }
{ basic_eval.inc - expression evaluator, variables, user functions.  Part of unit Basic. }

{ keep only the numbers and strings of an expression result (drop separators and TAB) }
function TBasic.EvalToArray(const v: TValueArray): TValueArray;
var
  i, n: Integer;
begin
  SetLength(Result, Length(v));
  n := 0;
  for i := 0 to High(v) do
    if (v[i].Kind = vkNum) or (v[i].Kind = vkStr) then
    begin
      Result[n] := v[i];
      Inc(n);
    end;
  SetLength(Result, n);
end;

function TBasic.DefaultValue(isString: Boolean): TValue;
begin
  if isString then
    Result := StrV('')
  else
    Result := NumV(0);
end;

{ ---------------------------------------------------------------- variable types and tables }

function TBasic.GetImpliedType(const tk: TToken): Integer;
begin
  Result := tk.tok;
  if Result = ttVariableImplied then
    Result := FImpliedType[ImpliedIndex(tk.sarg)];
end;

function TBasic.GetFunctionImpliedType(const tk: TToken): Integer;
begin
  Result := tk.tok;
  if Result = ttUserFunctionImplied then
    case FImpliedType[ImpliedIndex(tk.sarg)] of
      ttVariableString: Result := ttUserFunctionString;
      ttVariableInteger: Result := ttUserFunctionInteger;
      ttVariableSP: Result := ttUserFunctionSP;
      ttVariableDP: Result := ttUserFunctionDP;
    end;
end;

{ index of the table (0 string, 1 integer, 2 single, 3 double) of a variable token, -1 for a
  token that is not a variable }
function TBasic.TableIndex(const tk: TToken): Integer;
var
  t: Integer;
begin
  t := tk.tok;
  if t = ttVariableImplied then
    t := GetImpliedType(tk);
  case t of
    ttVariableString, ttUserFunctionString: Result := 0;
    ttVariableInteger, ttUserFunctionInteger: Result := 1;
    ttVariableSP, ttUserFunctionSP: Result := 2;
    ttVariableDP, ttUserFunctionDP: Result := 3;
  else
    Result := -1;
  end;
end;

function TBasic.VarIsString(const tk: TToken): Boolean;
begin
  Result := TableIndex(tk) = 0;
end;

{ ---------------------------------------------------------------- arrays }

{ Evaluate the subscripts of an array variable, create the array when it does not exist yet (10
  per subscript) and check the subscripts.  Returns the flat index, or -1 after reporting an error. }
function TBasic.ArrayIndex(const vt: TToken; const ufArgs: TValueArray; out e: TVarEntry; out tbl: Integer): Int64;
var
  lv: TValueArray;
  rpn: TTokenList;
  autoDims: TValueArray;
  i: Integer;
  claimErr, errMsg: AnsiString;
  sub: Double;
  stride: Int64;
begin
  Result := -1;
  rpn := ParseExpression(vt.dims);
  lv := EvalToArray(EvaluateExpression(rpn, ufArgs));
  tbl := TableIndex(vt);
  if tbl < 0 then
  begin
    ReportError('Unknown Var Type: ' + IntToStr(vt.tok), -1);
    Exit;
  end;
  e := FVars[tbl].GetOrCreate(vt.sarg);
  claimErr := '';
  if not e.HasDims then
  begin
    SetLength(autoDims, Length(lv));
    for i := 0 to High(autoDims) do
      autoDims[i] := NumV(10);
    claimErr := ClaimArray(e, autoDims, tbl);
  end;
  errMsg := claimErr;
  if errMsg = '' then
  begin
    if Length(lv) <> Length(e.Dims) then
      errMsg := 'SUBSCRIPT ERROR'
    else
      for i := 0 to High(lv) do
      begin
        if (lv[i].Kind <> vkNum) or IsNan(lv[i].N) then
        begin
          errMsg := 'Type mismatch';
          Break;
        end;
        sub := JsRound(lv[i].N);
        if (sub < FOptionBase) or (sub > e.Dims[i]) then
        begin
          errMsg := 'SUBSCRIPT ERROR';
          Break;
        end;
        lv[i].N := sub;
      end;
  end;
  if errMsg <> '' then
  begin
    ReportError(errMsg, -1);
    Exit;
  end;
  { row major index; every dimension has Floor(dim) + 1 slots }
  Result := 0;
  stride := 1;
  for i := High(lv) downto 0 do
  begin
    Result := Result + Trunc(lv[i].N) * stride;
    stride := stride * (Floor(e.Dims[i]) + 1);
  end;
  if (Result < 0) or (Result >= e.Size) then
  begin
    { only when the dimensions were fractional }
    Result := -1;
    ReportError('SUBSCRIPT ERROR', -1);
  end;
end;

function TBasic.GetArrayVar(const vt: TToken; const ufArgs: TValueArray): TValue;
var
  e: TVarEntry;
  idx: Int64;
  tbl: Integer;
begin
  idx := ArrayIndex(vt, ufArgs, e, tbl);
  if idx < 0 then
  begin
    { keep the expression evaluator happy; the error has stopped the run }
    Result := DefaultValue(vt.tok = ttVariableString);
    Exit;
  end;
  if tbl = 0 then
    Result := StrV(e.Strs[idx])
  else
    Result := NumV(e.Nums[idx]);
end;

procedure TBasic.SaveArrayVar(const vt: TToken; const value: TValue);
var
  e: TVarEntry;
  idx: Int64;
  tbl: Integer;
  r: Double;
begin
  idx := ArrayIndex(vt, [], e, tbl);
  if idx < 0 then
    Exit;
  case tbl of
    0:
      if value.Kind <> vkStr then
        ReportError('Type mismatch', 13)
      else if (FLimits.MaxStringLength > 0) and (Length(value.S) > FLimits.MaxStringLength) then
        ReportError('String too long', 15)
      else
        e.Strs[idx] := value.S;
    1:
      if not IsNum(value) then
        ReportError('Type mismatch', 13)
      else
      begin
        r := RoundHalfAway(value.N);
        if (r < -32768) or (r > 32767) then
          ReportError('Overflow', 6)
        else
          e.Nums[idx] := r;
      end;
    2:
      if not IsNum(value) then
        ReportError('Type mismatch', 13)
      else
        e.Nums[idx] := FRoundS(value.N);
    3:
      if not IsNum(value) then
        ReportError('Type mismatch', 13)
      else
        e.Nums[idx] := value.N;
  end;
end;

{ ---------------------------------------------------------------- scalar variables }

function TBasic.GetVar(const vt: TToken; const ufArgs: TValueArray): TValue;
var
  tbl: Integer;
  e: TVarEntry;
begin
  tbl := TableIndex(vt);
  if tbl < 0 then
  begin
    ReportError('Unknown Var Type: ' + IntToStr(vt.tok), -1);
    Result := NumV(0);
    Exit;
  end;
  if vt.hasDims then
  begin
    Result := GetArrayVar(vt, ufArgs);
    Exit;
  end;
  e := FVars[tbl].Find(vt.sarg);
  if (e = nil) or (not e.HasValue) then
    Result := DefaultValue(tbl = 0)
  else
    Result := e.Value;
end;

procedure TBasic.SaveVar(const vt: TToken; const value: TValue);
var
  tbl: Integer;
  e: TVarEntry;
  r: Double;
begin
  tbl := TableIndex(vt);
  if tbl < 0 then
  begin
    ReportError('Unknown Var Type: ' + IntToStr(vt.tok), -1);
    Exit;
  end;
  if vt.hasDims then
  begin
    SaveArrayVar(vt, value);
    Exit;
  end;
  e := FVars[tbl].GetOrCreate(vt.sarg);
  case tbl of
    0:
      if value.Kind <> vkStr then
        ReportError('Type mismatch', 13)
      else if (FLimits.MaxStringLength > 0) and (Length(value.S) > FLimits.MaxStringLength) then
        ReportError('String too long', 15)
      else
      begin
        e.Value := value;
        e.HasValue := True;
      end;
    1:
      if not IsNum(value) then
        ReportError('Type mismatch', 13)
      else
      begin
        r := RoundHalfAway(value.N);
        if (r < -32768) or (r > 32767) then
          ReportError('Overflow', 6)
        else
        begin
          e.Value := NumV(r);
          e.HasValue := True;
        end;
      end;
    2:
      if not IsNum(value) then
        ReportError('Type mismatch', 13)
      else
      begin
        e.Value := NumV(FRoundS(value.N));
        e.HasValue := True;
      end;
    3:
      if not IsNum(value) then
        ReportError('Type mismatch', 13)
      else
      begin
        e.Value := NumV(value.N);
        e.HasValue := True;
      end;
  end;
end;

procedure TBasic.EraseVar(const vt: TToken);
var
  tbl: Integer;
  e: TVarEntry;
begin
  tbl := TableIndex(vt);
  if tbl < 0 then
    Exit;
  e := FVars[tbl].Find(vt.sarg);
  if e <> nil then
    e.EraseArray;
end;

{ ---------------------------------------------------------------- user functions }

function TBasic.EvalUserFunction(const uf: TToken; const outerArgs: TValueArray): TValue;
begin
  if FUfDepth >= 100 then
  begin
    ReportError('Out of memory', 7);
    if (uf.tok = ttUserFunctionString) then
      Result := StrV('')
    else
      Result := NumV(0);
    Exit;
  end;
  Inc(FUfDepth);
  try
    Result := EvalUserFunctionBody(uf, outerArgs);
  finally
    Dec(FUfDepth);
  end;
end;

function TBasic.EvalUserFunctionBody(const uf: TToken; const outerArgs: TValueArray): TValue;
var
  tk: TToken;
  tbl, ai: Integer;
  fname: AnsiString;
  e: TVarEntry;
  ufArgs, answer: TValueArray;
  rpn, body: TTokenList;
  r: TValue;
begin
  tk := uf;
  tk.tok := GetFunctionImpliedType(tk);
  fname := Copy(tk.sarg, 3, Length(tk.sarg));
  case tk.tok of
    ttUserFunctionString: tbl := 0;
    ttUserFunctionInteger: tbl := 1;
    ttUserFunctionSP: tbl := 2;
    ttUserFunctionDP: tbl := 3;
  else
    tbl := -1;
  end;
  e := nil;
  if tbl >= 0 then
    e := FVars[tbl].Find(fname);
  if (e = nil) or (not e.HasUF) then
  begin
    ReportError('Undefined user function', 18);
    if tk.tok = ttUserFunctionString then Result := StrV('') else Result := NumV(0);
    Exit;
  end;
  body := e.UF;
  { the arguments of this call may use the parameters of the function that contains the call }
  rpn := ParseExpression(tk.dims);
  ufArgs := EvalToArray(EvaluateExpression(rpn, outerArgs));
  { arguments are converted to the types of the DEF FN parameters }
  for ai := 0 to High(ufArgs) do
    if (ai < Length(e.ArgTypes)) and (ufArgs[ai].Kind = vkNum) then
    begin
      if e.ArgTypes[ai + 1] = 's' then
        ufArgs[ai].N := FRoundS(ufArgs[ai].N)
      else if e.ArgTypes[ai + 1] = 'i' then
        ufArgs[ai].N := RoundHalfAway(ufArgs[ai].N);
    end;
  rpn := ParseExpression(body);
  answer := EvaluateExpression(rpn, ufArgs);
  if Length(answer) > 0 then
    r := answer[0]
  else
    r := NumV(0);
  { the result takes the type of the function }
  if r.Kind = vkNum then
  begin
    if tk.tok = ttUserFunctionSP then
      r.N := FRoundS(r.N)
    else if tk.tok = ttUserFunctionInteger then
      r.N := RoundHalfAway(r.N);
  end;
  Result := r;
end;

{ ---------------------------------------------------------------- expression evaluator }

function TBasic.EvaluateExpression(var expObj: TTokenList; const ufArgs: TValueArray): TValueArray;
var
  el: TValueArray;          // evaluation stack
  elN: Integer;
  outQ: TValueArray;
  outN: Integer;
  args: TValueArray;        // arguments of the function being evaluated
  fdepth, ctr, k, t: Integer;
  exprTypes: AnsiString;
  a, b, r: TValue;
  tk: TToken;
  rt: Char;
  dummy: Double;
  a2y, a2mo, a2d, a2h, a2mi, a2s, a2ms, a2x: Integer;
  hostErr, hostRes: AnsiString;

  procedure Push(const v: TValue);
  begin
    if elN >= Length(el) then
      SetLength(el, Length(el) * 2 + 8);
    el[elN] := v;
    Inc(elN);
  end;

  function Pop: TValue;
  begin
    if elN > 0 then
    begin
      Dec(elN);
      Result := el[elN];
      el[elN].S := '';
    end
    else
    begin
      Result := NumV(0);
      Result.Kind := vkMark;     // "undefined": any operation on it is a type mismatch
    end;
  end;

  procedure Output(const v: TValue);
  begin
    if outN >= Length(outQ) then
      SetLength(outQ, Length(outQ) * 2 + 8);
    outQ[outN] := v;
    Inc(outN);
  end;

  function Arg(i: Integer): TValue;
  begin
    if i < Length(args) then
      Result := args[i]
    else
    begin
      Result := NumV(0);
      Result.Kind := vkMark;
    end;
  end;

  function ArgNum(i: Integer): Boolean;     // argument i is a number
  begin
    Result := (i < Length(args)) and (args[i].Kind = vkNum) and (not IsNan(args[i].N));
  end;

  function ArgStr(i: Integer): Boolean;
  begin
    Result := (i < Length(args)) and (args[i].Kind = vkStr);
  end;

  procedure Compare(op: Integer);
  var
    c: Integer;
    res: Boolean;
  begin
    b := Pop;
    a := Pop;
    if (a.Kind = vkNum) and (b.Kind = vkNum) then
    begin
      if a.N < b.N then c := -1 else if a.N > b.N then c := 1 else c := 0;
      if IsNan(a.N) or IsNan(b.N) then c := 2;      // unordered
    end
    else if (a.Kind = vkStr) and (b.Kind = vkStr) then
      begin
        c := CompareStr(a.S, b.S);
        if c < 0 then c := -1 else if c > 0 then c := 1;
      end
    else
    begin
      ReportError('Type mismatch', 13);
      Push(NumV(0));
      Exit;
    end;
    case op of
      27: res := c <> 0;
      28: res := (c = 0) or (c = 1);
      29: res := (c = 0) or (c = -1);
      230: res := c = 1;
      231: res := c = 0;
      232: res := c = -1;
    else
      res := False;
    end;
    if (c = 2) then res := (op = 27);
    if res then Push(NumV(-1)) else Push(NumV(0));
  end;

  procedure Bitwise(op: Integer);
  var
    x, y: Integer;
  begin
    b := Pop;
    a := Pop;
    y := ToInt16(b);
    x := ToInt16(a);
    case op of
      238: Push(NumV(x and y));
      239: Push(NumV(x or y));
      240: Push(NumV(x xor y));
      241: Push(NumV(not (x xor y)));
      242: Push(NumV((not x) or y));
    end;
  end;

  procedure MathFn(t: Integer; const nm: AnsiString);
  var
    x, v: Double;
  begin
    if (Length(args) <> 1) or (not ArgNum(0)) then
    begin
      ReportError('Illegal arguments to ' + nm, -1);
      Push(NumV(0));
      Exit;
    end;
    x := args[0].N;
    case t of
      $FF89: v := CSin(x);
      $FF8C: v := CCos(x);
      $FF8D: v := CTan(x);
      $FF8E: v := CAtan(x);
    else
      v := 0;
    end;
    Push(NumV(Sf(x, v, rt)));
  end;

  function JsSignNum(x: Double): Double;
  begin
    if IsNan(x) then Result := x
    else if x > 0 then Result := 1
    else if x < 0 then Result := -1
    else Result := x;
  end;

  procedure ArgsNeedNumber(const nm: AnsiString);
  begin
    ReportError('Type mismatch', 13);
    Push(NumV(0));
  end;

begin
  exprTypes := TypeExpression(expObj);
  SetLength(el, 16);
  elN := 0;
  SetLength(outQ, 8);
  outN := 0;
  fdepth := 0;
  SetLength(args, 0);
  for ctr := 0 to High(expObj) do
  begin
    tk := expObj[ctr];
    t := tk.tok;
    { collect the arguments of a function }
    if IsTokenFunction(t) then
    begin
      Dec(fdepth);
      SetLength(args, 0);
      while (elN > 0) and (el[elN - 1].Kind <> vkMark) do
      begin
        SetLength(args, Length(args) + 1);
        args[High(args)] := Pop;
      end;
      if elN > 0 then
        Pop;
      { the arguments were popped in reverse }
      for k := 0 to (Length(args) div 2) - 1 do
      begin
        r := args[k];
        args[k] := args[High(args) - k];
        args[High(args) - k] := r;
      end;
    end;
    rt := tk.rt;
    case t of
      25:
        begin
          Inc(fdepth);
          r := NumV(0);
          r.Kind := vkMark;
          Push(r);
        end;
      26:   // unary minus
        begin
          a := Pop;
          if a.Kind = vkNum then
            Push(NumV(-a.N))
          else
          begin
            ReportError('Type mismatch', 13);
            Push(NumV(0));
          end;
        end;
      19: ;   // (
      8:      // argument separator
        if fdepth = 0 then
        begin
          if elN > 0 then
            Output(Pop);
          r := NumV(0);
          r.Kind := vkSep;
          r.S := tk.sarg;
          Output(r);
        end;
      ttNumericLiteral:
        begin
          LitInfo(expObj[ctr]);
          Push(NumV(expObj[ctr].lv));
        end;
      ttStringLiteral: Push(StrV(tk.sarg));
      ttVariableString, ttVariableSP, ttVariableImplied, ttVariableDP, ttVariableInteger:
        Push(GetVar(tk, ufArgs));
      30:     // user function argument
        begin
          k := Trunc(tk.narg);
          if (k >= 0) and (k < Length(ufArgs)) then
            Push(ufArgs[k])
          else
          begin
            r := NumV(0);
            r.Kind := vkMark;
            Push(r);
          end;
        end;
      ttUserFunctionString, ttUserFunctionInteger, ttUserFunctionSP, ttUserFunctionDP,
      ttUserFunctionImplied:
        Push(EvalUserFunction(tk, ufArgs));
      206:    // TAB
        if fdepth = 0 then
        begin
          if elN > 0 then
            Output(Pop);
          r := NumV(0);
          r.Kind := vkTab;
          if ArgNum(0) then r.N := args[0].N else r.N := 0;
          Output(r);
        end;
      210:    // SPC
        if (Length(args) = 1) and ArgNum(0) and (args[0].N >= 0) and (args[0].N <= MaxStr) then
          Push(StrV(StringOfChar(' ', Trunc(JsRound(args[0].N)))))
        else
        begin
          ReportError('Illegal function call', 5);
          Push(StrV(''));
        end;
      211:    // NOT
        Push(NumV(not ToInt16(Pop)));
      214:    // STRING$
        begin
          if Length(args) = 2 then
          begin
            if (not ArgNum(0)) or (args[0].N < 0) or (args[0].N > MaxStr) or
               (not (ArgNum(1) or ArgStr(1))) then
            begin
              ReportError('Illegal function call', 5);
              Push(StrV(''));
            end
            else
            begin
              if ArgNum(1) then
              begin
                if (args[1].N < 0) or (args[1].N > 255) then
                begin
                  ReportError('Illegal function call', 5);
                  Push(StrV(''));
                  Continue;
                end;
                Push(StrV(StringOfChar(Chr(Trunc(args[1].N)), Trunc(JsRound(args[0].N)))));
              end
              else if Length(args[1].S) = 0 then
                Push(StrV(''))
              else
                Push(StrV(StringOfChar(args[1].S[1], Trunc(JsRound(args[0].N)))));
            end;
          end
          else
          begin
            ReportError('STRING$ requires 2 arguments', -1);
            Push(StrV(''));
          end;
        end;
      216:    // INSTR
        begin
          dummy := 0;
          if (Length(args) > 1) and (Length(args) < 4) then
          begin
            if Length(args) = 2 then
            begin
              k := 1;
              if ArgStr(0) and ArgStr(1) then
              begin
                if (Length(args[0].S) = 0) or (1 > Length(args[0].S)) then
                  dummy := 0
                else if Length(args[1].S) = 0 then
                  dummy := 1
                else
                  dummy := Pos(args[1].S, args[0].S);
              end
              else
                ReportError('Type mismatch', 13);
            end
            else
            begin
              if (not ArgNum(0)) or (not ArgStr(1)) or (not ArgStr(2)) then
                ReportError('Type mismatch', 13)
              else
              begin
                if (args[0].N < 1) or (args[0].N > 255) then
                  ReportError('Invalid argument to INSTR', -1);
                k := Trunc(args[0].N);
                if k < 1 then k := 1;
                if (k > Length(args[1].S)) or (Length(args[1].S) = 0) then
                  dummy := 0
                else if Length(args[2].S) = 0 then
                  dummy := k
                else
                begin
                  dummy := PosEx(args[2].S, args[1].S, k);
                end;
              end;
            end;
          end
          else
            ReportError('INSTR requires 2 or 3 arguments', -1);
          Push(NumV(dummy));
        end;
      27, 28, 29, 230, 231, 232: Compare(t);
      233:
        begin
          b := Pop;
          a := Pop;
          Push(Arith(a, b, '+', tk.rt));
        end;
      234:
        begin
          b := Pop;
          a := Pop;
          Push(Arith(a, b, '-', tk.rt));
        end;
      235:
        begin
          b := Pop;
          a := Pop;
          Push(Arith(a, b, '*', tk.rt));
        end;
      236:
        begin
          b := Pop;
          a := Pop;
          if (b.Kind = vkNum) and (b.N = 0) then
          begin
            { GW-BASIC: message, then machine infinity with the sign of the numerator }
            SoftError(11);
            if (a.Kind = vkNum) and (a.N < 0) then Push(NumV(-SINGLE_MAX)) else Push(NumV(SINGLE_MAX));
          end
          else
            Push(Arith(a, b, '/', tk.rt));
        end;
      237:
        begin
          b := Pop;
          a := Pop;
          if (a.Kind = vkNum) and (a.N = 0) and (b.Kind = vkNum) and (b.N < 0) then
          begin
            SoftError(11);
            Push(NumV(SINGLE_MAX));
          end
          else
            Push(Arith(a, b, '^', tk.rt));
        end;
      238, 239, 240, 241, 242: Bitwise(t);
      243, 244:   // MOD  \
        begin
          b := Pop;
          a := Pop;
          k := ToInt16(b);
          dummy := ToInt16(a);
          if k = 0 then
          begin
            ReportError('', 11);
            Push(NumV(0));
          end
          else if t = 243 then
            Push(NumV(Trunc(dummy) mod k))
          else
            Push(NumV(Trunc(dummy) div k));
        end;
      212: Push(NumV(FErl));
      213: Push(NumV(FErr));
      $FE8D:    // DATE$ (MM-DD-YYYY)
        begin
          ClockParts(a2y, a2mo, a2d, a2h, a2mi, a2s, a2ms);
          Push(StrV(Format('%.2d-%.2d-%d', [a2mo, a2d, a2y])));
        end;
      $FE8E:    // TIME$ (HH:MM:SS)
        begin
          ClockParts(a2y, a2mo, a2d, a2h, a2mi, a2s, a2ms);
          Push(StrV(Format('%.2d:%.2d:%.2d', [a2h, a2mi, a2s])));
        end;
      $FE94: Push(NumV(FRoundS(TimerSeconds)));    // TIMER
      $FF81:    // LEFT$
        begin
          if Length(args) < 1 then
          begin
            ReportError('No parameters given to LEFT$', -1);
            Push(StrV(''));
          end
          else if (not ArgStr(0)) or ((Length(args) > 1) and (not ArgNum(1))) then
          begin
            ReportError('Type mismatch', 13);
            Push(StrV(''));
          end
          else if Length(args) < 2 then
            Push(StrV(args[0].S))
          else
            Push(StrV(JsSubstring(args[0].S, 0, args[1].N)));
        end;
      $FF82:    // RIGHT$
        begin
          if Length(args) < 1 then
          begin
            ReportError('No parameters given to RIGHT$', -1);
            Push(StrV(''));
          end
          else if (not ArgStr(0)) or ((Length(args) > 1) and (not ArgNum(1))) then
          begin
            ReportError('Type mismatch', 13);
            Push(StrV(''));
          end
          else if Length(args) < 2 then
            Push(StrV(args[0].S))
          else
            Push(StrV(JsSubstring(args[0].S, Length(args[0].S) - args[1].N, Length(args[0].S))));
        end;
      $FF83:    // MID$
        begin
          if Length(args) < 1 then
          begin
            ReportError('No parameters given to MID$', -1);
            Push(StrV(''));
          end
          else if (not ArgStr(0)) or ((Length(args) > 1) and (not ArgNum(1))) or
                  ((Length(args) > 2) and (not ArgNum(2))) then
          begin
            ReportError('Type mismatch', 13);
            Push(StrV(''));
          end
          else
          begin
            dummy := 1;
            if Length(args) > 1 then dummy := args[1].N;
            if Length(args) > 2 then
              Push(StrV(JsSubstring(args[0].S, dummy - 1, dummy + args[2].N - 1)))
            else
              Push(StrV(JsSubstring(args[0].S, dummy - 1, dummy + Length(args[0].S) - 1)));
          end;
        end;
      $FF84:    // SGN
        if ArgNum(0) then Push(NumV(JsSignNum(args[0].N))) else ArgsNeedNumber('SGN');
      $FF85:    // INT
        if ArgNum(0) then Push(NumV(Floor(args[0].N))) else ArgsNeedNumber('INT');
      $FF86:    // ABS
        if not ArgNum(0) then
        begin
          ReportError('Illegal Arguement to ABS', -1);
          Push(NumV(0));
        end
        else
          Push(NumV(Abs(args[0].N)));
      $FF87:    // SQR
        if (Length(args) <> 1) or (not ArgNum(0)) then
        begin
          ReportError('Type mismatch', 13);
          Push(NumV(0));
        end
        else if args[0].N < 0 then
        begin
          ReportError('Illegal function call', 5);
          Push(NumV(0));
        end
        else
          Push(NumV(Sf(args[0].N, CSqrt(args[0].N), rt)));
      $FF88:    // RND
        begin
          case Length(args) of
            0: RndCycle;
            1:
              if ArgNum(0) then
              begin
                if args[0].N < 0 then CmdRandomize(args[0].N)
                else if args[0].N > 0 then RndCycle;
              end;
          else
            ReportError('Syntax error in RND', -1);
          end;
          Push(NumV(FRndSeed / RND_PERIOD));
        end;
      $FF89: MathFn(t, 'SIN');
      $FF8A:    // LOG
        if (Length(args) <> 1) or (not ArgNum(0)) then
        begin
          ReportError('Illegal arguments to LOG', -1);
          Push(NumV(0));
        end
        else if args[0].N <= 0 then
        begin
          ReportError('Illegal function call', 5);
          Push(NumV(0));
        end
        else
          Push(NumV(Sf(args[0].N, CLog(args[0].N), rt)));
      $FF8B:    // EXP
        if (Length(args) <> 1) or (not ArgNum(0)) then
        begin
          ReportError('Illegal arguments to EXP', -1);
          Push(NumV(0));
        end
        else
        begin
          dummy := CExp(args[0].N);
          if IsInfinite(dummy) or ((dummy > SINGLE_MAX) and (rt <> 'd') and IsSingleExact(args[0].N)) then
          begin
            SoftError(6);
            dummy := SINGLE_MAX;
          end;
          Push(NumV(Sf(args[0].N, dummy, rt)));
        end;
      $FF8C: MathFn(t, 'COS');
      $FF8D: MathFn(t, 'TAN');
      $FF8E: MathFn(t, 'ATN');
      $FF8F: Push(NumV(14542));     // FRE
      $FF92:    // LEN
        if (Length(args) <> 1) or (not ArgStr(0)) then
        begin
          ReportError('Illegal Arguments to LEN', -1);
          Push(NumV(0));
        end
        else
          Push(NumV(Length(args[0].S)));
      $FF93:    // STR$
        if (Length(args) <> 1) or (not ArgNum(0)) then
        begin
          ReportError('Illegal argument to STR$', -1);
          Push(StrV(''));
        end
        else
        begin
          if args[0].N >= 0 then
            Push(StrV(' ' + FmtNum(args[0].N, tk.at = 'd')))
          else
            Push(StrV(FmtNum(args[0].N, tk.at = 'd')));
        end;
      $FF94:    // VAL
        if (Length(args) <> 1) or (not ArgStr(0)) then
        begin
          ReportError('Type mismatch', 13);
          Push(NumV(0));
        end
        else
          Push(NumV(ValOf(args[0].S)));
      $FF95:    // ASC
        if (not ArgStr(0)) or (Length(args[0].S) < 1) then
        begin
          ReportError('Illegal Function Call', -1);
          Push(NumV(0));
        end
        else
          Push(NumV(Ord(args[0].S[1])));
      $FF96:    // CHR$
        if (Length(args) <> 1) or (not ArgNum(0)) or (args[0].N < 0) or (args[0].N > 255) then
        begin
          ReportError('Illegal argument to CHR$', -1);
          Push(StrV(''));
        end
        else
          Push(StrV(Chr(Trunc(args[0].N))));
      $FF99:    // OCT$
        if (Length(args) <> 1) or (not ArgNum(0)) or (args[0].N < -32768) or (args[0].N > 65535) then
        begin
          ReportError('Illegal argument to OCT$', -1);
          Push(StrV(''));
        end
        else
        begin
          dummy := JsRound(args[0].N);
          if dummy < 0 then dummy := dummy + 65536;
          Push(StrV(OctStr(Trunc(dummy))));
        end;
      $FF98:    // SPACE$
        if (Length(args) <> 1) or (not ArgNum(0)) then
        begin
          ReportError('Type mismatch', 13);
          Push(StrV(''));
        end
        else if (args[0].N < 0) or (args[0].N > MaxStr + 0.5) then
        begin
          ReportError('Illegal function call', 5);
          Push(StrV(''));
        end
        else
          Push(StrV(StringOfChar(' ', Trunc(JsRound(args[0].N)))));
      $FF9C:    // CINT
        if (Length(args) <> 1) or (not ArgNum(0)) then
        begin
          ReportError('Type mismatch', 13);
          Push(NumV(0));
        end
        else
        begin
          dummy := RoundHalfAway(args[0].N);
          if (dummy < -32768) or (dummy > 32767) then
          begin
            ReportError('Overflow', 6);
            Push(NumV(0));
          end
          else
            Push(NumV(dummy));
        end;
      $FF9D:    // CSNG
        if (Length(args) <> 1) or (not ArgNum(0)) then
        begin
          ReportError('Type mismatch', 13);
          Push(NumV(0));
        end
        else
          Push(NumV(FRoundS(args[0].N)));
      $FF9E:    // CDBL
        if (Length(args) <> 1) or (not ArgNum(0)) then
        begin
          ReportError('Type mismatch', 13);
          Push(NumV(0));
        end
        else
          Push(NumV(args[0].N));
      $FF91:    // POS
        begin
          FTerm.GetXY(a2x, a2y);
          Push(NumV(a2x));
        end;
      219:      // CSRLIN
        begin
          FTerm.GetXY(a2x, a2y);
          Push(NumV(a2y));
        end;
      $FF9B:    // LPOS
        if FPrinter <> nil then Push(NumV(FPrinter.Col + 1)) else Push(NumV(1));
      222: Push(StrV(ReadKey(False)));              // INKEY$
      $FFA6: Push(StrV(InputDollar(args)));         // INPUT$(n [, #file])
      $FFA7:    // HOST$(command$): a question to the program the interpreter runs in (the BBS); the answer is text
        begin
          if (Length(args) <> 1) or (not ArgStr(0)) then
          begin
            ReportError('Type mismatch', 13);
            Push(StrV(''));
          end
          else
          begin
            hostErr := '';
            hostRes := FTerm.HostCall(args[0].S, hostErr);
            if hostErr <> '' then
            begin
              ReportError(hostErr, 5);
              Push(StrV(''));
            end
            else
              Push(StrV(hostRes));
          end;
        end;
      $FFA3, $FFA4, $FFA5: Push(NumV(FileFunction(t, args)));   // EOF LOC LOF
      $FD81, $FD82, $FD83, $FD84, $FD85, $FD86:
        Push(BinaryConvert(t, args));               // MKI$ MKS$ MKD$ CVI CVS CVD
      $FF9A:    // HEX$
        if (Length(args) <> 1) or (not ArgNum(0)) or (args[0].N < -32768) or (args[0].N > 65535) then
        begin
          ReportError('Illegal argument to HEX$', -1);
          Push(StrV(''));
        end
        else
        begin
          dummy := JsRound(args[0].N);
          if dummy < 0 then dummy := dummy + 65536;
          Push(StrV(UpperCase(IntToHex(Trunc(dummy), 1))));
        end;
      $FF9F:    // FIX
        if ArgNum(0) then Push(NumV(Trunc(args[0].N))) else ArgsNeedNumber('FIX');
    else
      ReportError('Syntax error', 2);
    end;
  end;
  if elN > 0 then
    Output(Pop);
  FLastTypes := exprTypes;     // type of every element of the result (see TypeExpression)
  SetLength(outQ, outN);
  Result := outQ;
end;
