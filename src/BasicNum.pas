{ SPDX-License-Identifier: GPL-3.0-or-later }
unit BasicNum;
{ Number helpers shared by the interpreter: GW-BASIC style number formatting,
  single precision rounding, Microsoft Binary Format packing (MKI$/MKS$/MKD$, CVI/CVS/CVD).
  Port of the number code in Basic.js and basicFiles.js.

  Call MaskFloatExceptions once at program start: BASIC arithmetic relies on IEEE
  results (Infinity) instead of exceptions, like JavaScript. }

{$mode objfpc}{$H+}

interface

uses SysUtils, Math;

type
  TBytes8 = array[0..7] of Byte;

const
  SINGLE_MAX = 3.4028234663852886E+38;   // Math.fround(3.402823466e38)

procedure MaskFloatExceptions;

{ round to single precision and back (Math.fround) }
function FRoundS(v: Double): Double;
{ true when v is exactly a single precision value }
function IsSingleExact(v: Double): Boolean;
{ round half away from zero (BASIC's CINT) }
function RoundHalfAway(v: Double): Double;
{ constants with 7 or fewer significant digits are single, longer ones double }
function SingleOrDouble(v: Double): Double;
{ digits * 10^pow10 as a double (digits is an integer written in decimal) }
function DecToDouble(const digits: AnsiString; pow10: Integer): Double;
{ true when v has at most 'digits' significant decimal digits (Number(v.toPrecision(d)) === v) }
function FitsDigits(v: Double; digits: Integer): Boolean;
{ v rounded to 'digits' significant digits (Number(v.toPrecision(d))) }
function RoundDigits(v: Double; digits: Integer): Double;

{ number as PRINT/STR$/WRITE show it, without the leading space of a positive number }
function FmtNum(v: Double; dbl: Boolean): AnsiString;
{ JavaScript's String(Number) for a value that has at most 'digits' digits, with E for the exponent }
function JsNumText(v: Double; digits: Integer): AnsiString;

{ String(number) of JavaScript: the shortest text that reads back as the same double }
function JsStr(v: Double): AnsiString;
{ x.toFixed(frac) and x.toExponential(frac) of JavaScript for finite x >= 0 / x <> 0 }
function JsToFixed(x: Double; frac: Integer): AnsiString;
function JsToExponential(x: Double; frac: Integer): AnsiString;

{ binary strings (every char is a byte) }
function Mki(n: Double): AnsiString;
function Cvi(const s: AnsiString): Integer;
function Mks(v: Double; out overflow: Boolean): AnsiString;
function Cvs(const s: AnsiString): Double;
function Mkd(v: Double; out overflow: Boolean): AnsiString;
function Cvd(const s: AnsiString): Double;

implementation

procedure MaskFloatExceptions;
begin
  SetExceptionMask([exInvalidOp, exDenormalized, exZeroDivide, exOverflow, exUnderflow, exPrecision]);
end;

function FRoundS(v: Double): Double;
var
  s: Single;
begin
  s := v;
  Result := s;
end;

function IsSingleExact(v: Double): Boolean;
begin
  Result := (FRoundS(v) = v) or IsNan(v);
end;

function RoundHalfAway(v: Double): Double;
begin
  if v < 0 then
    Result := -Floor(-v + 0.5)
  else
    Result := Floor(v + 0.5);
end;

{ ---- exact decimal expansion of a double (JavaScript's toExponential rounds the exact value) ---- }

type
  TBig = array of LongWord;   // little endian, base 1e9

procedure BigMul(var b: TBig; m: LongWord);
var
  i: Integer;
  carry, t: QWord;
begin
  carry := 0;
  for i := 0 to High(b) do
  begin
    t := QWord(b[i]) * m + carry;
    b[i] := LongWord(t mod 1000000000);
    carry := t div 1000000000;
  end;
  while carry > 0 do
  begin
    SetLength(b, Length(b) + 1);
    b[High(b)] := LongWord(carry mod 1000000000);
    carry := carry div 1000000000;
  end;
end;

function BigToStr(const b: TBig): AnsiString;
var
  i: Integer;
  part: AnsiString;
begin
  Result := IntToStr(b[High(b)]);
  for i := High(b) - 1 downto 0 do
  begin
    part := IntToStr(b[i]);
    Result := Result + StringOfChar('0', 9 - Length(part)) + part;
  end;
end;

{ all significant digits of |v| (v <> 0, finite) and the decimal exponent of the first digit }
procedure ExactDigits(v: Double; out ds: AnsiString; out exp10: Integer);
var
  bits, m: QWord;
  e, k: Integer;
  b: TBig;
begin
  bits := PQWord(@v)^;
  e := Integer((bits shr 52) and $7FF);
  m := bits and $FFFFFFFFFFFFF;
  if e = 0 then
    e := 1
  else
    m := m or QWord($10000000000000);
  e := e - 1075;                       // |v| = m * 2^e
  SetLength(b, 3);
  b[0] := LongWord(m mod 1000000000);
  b[1] := LongWord((m div 1000000000) mod 1000000000);
  b[2] := LongWord(m div 1000000000000000000);
  while (Length(b) > 1) and (b[High(b)] = 0) do
    SetLength(b, Length(b) - 1);
  if e >= 0 then
  begin
    k := e;
    while k >= 29 do begin BigMul(b, 1 shl 29); Dec(k, 29); end;
    if k > 0 then BigMul(b, LongWord(1) shl k);
    ds := BigToStr(b);
    exp10 := Length(ds) - 1;
  end
  else
  begin
    { m * 2^e = m * 5^(-e) / 10^(-e) }
    k := -e;
    while k >= 13 do begin BigMul(b, 1220703125); Dec(k, 13); end;   // 5^13
    while k > 0 do begin BigMul(b, 5); Dec(k); end;
    ds := BigToStr(b);
    exp10 := Length(ds) - 1 + e;
  end;
end;

{ digits of |v| rounded half up to 'digits' significant digits (trailing zeros removed), and the
  decimal exponent (value = d.ddd * 10^exp10) }
procedure Decimals(v: Double; digits: Integer; out ds: AnsiString; out exp10: Integer);
var
  all: AnsiString;
  i: Integer;
  up: Boolean;
begin
  ExactDigits(v, all, exp10);
  if Length(all) > digits then
  begin
    up := all[digits + 1] >= '5';
    SetLength(all, digits);
    if up then
    begin
      i := digits;
      while (i >= 1) and (all[i] = '9') do
      begin
        all[i] := '0';
        Dec(i);
      end;
      if i >= 1 then
        all[i] := Chr(Ord(all[i]) + 1)
      else
      begin
        all := '1' + all;
        SetLength(all, digits);
        Inc(exp10);
      end;
    end;
  end;
  while (Length(all) > 1) and (all[Length(all)] = '0') do
    SetLength(all, Length(all) - 1);
  ds := all;
end;

{ digits (an integer written in decimal) * 10^pow10, rounded to a double.  Exact for the common
  cases (Clinger's fast path); otherwise computed in extended precision. }
function DecToDouble(const digits: AnsiString; pow10: Integer): Double;
var
  n: QWord;
  e: Extended;
  i, used: Integer;
  extra: Integer;
begin
  n := 0;
  used := 0;
  extra := 0;
  for i := 1 to Length(digits) do
  begin
    if used < 19 then
    begin
      n := n * 10 + QWord(Ord(digits[i]) - 48);
      if n > 0 then Inc(used);
    end
    else
      Inc(extra);
  end;
  pow10 := pow10 + extra;
  if n = 0 then
  begin
    Result := 0;
    Exit;
  end;
  if (n < QWord(9007199254740992)) and (pow10 >= -22) and (pow10 <= 22) then
  begin
    if pow10 >= 0 then
      Result := Double(n) * Double(IntPower(Extended(10), pow10))
    else
      Result := Double(n) / Double(IntPower(Extended(10), -pow10));
    Exit;
  end;
  e := n;
  if pow10 >= 0 then
  begin
    if pow10 > 400 then e := Infinity else e := e * Power(Extended(10), pow10);
  end
  else
  begin
    if pow10 < -400 then e := 0 else e := e / Power(Extended(10), -pow10);
  end;
  Result := e;
end;

function DigitsToDouble(const ds: AnsiString; exp10: Integer): Double;
begin
  Result := DecToDouble(ds, exp10 - Length(ds) + 1);
end;

function RoundDigits(v: Double; digits: Integer): Double;
var
  ds: AnsiString;
  e: Integer;
begin
  if (v = 0) or IsNan(v) or IsInfinite(v) then
  begin
    Result := v;
    Exit;
  end;
  Decimals(v, digits, ds, e);
  Result := DigitsToDouble(ds, e);
  if v < 0 then
    Result := -Result;
end;

function FitsDigits(v: Double; digits: Integer): Boolean;
begin
  Result := RoundDigits(v, digits) = v;
end;

function SingleOrDouble(v: Double): Double;
begin
  if FitsDigits(v, 7) then
    Result := FRoundS(v)
  else
    Result := v;
end;

function Zeros(n: Integer): AnsiString;
begin
  if n <= 0 then
    Result := ''
  else
    Result := StringOfChar('0', n);
end;

{ the magnitude as GW-BASIC prints it: at most 'digits' significant digits, no
  leading zero, E (single) or D (double) notation for very large and small values }
function FmtMagnitude(a: Double; digits: Integer; expChar: Char): AnsiString;
var
  ds: AnsiString;
  exp10, n, fixedLimit, pointPos: Integer;
  e: AnsiString;
begin
  Decimals(a, digits, ds, exp10);
  n := Length(ds);
  fixedLimit := digits - 1;
  if (exp10 > fixedLimit) or (exp10 < -2) then
  begin
    e := IntToStr(Abs(exp10));
    if Length(e) < 2 then
      e := '0' + e;
    Result := ds[1];
    if n > 1 then
      Result := Result + '.' + Copy(ds, 2, n - 1);
    Result := Result + expChar;
    if exp10 < 0 then
      Result := Result + '-'
    else
      Result := Result + '+';
    Result := Result + e;
    Exit;
  end;
  pointPos := exp10 + 1;
  if pointPos <= 0 then
  begin
    Result := '.' + Zeros(-pointPos) + ds;
    Exit;
  end;
  if n <= pointPos then
  begin
    Result := ds + Zeros(pointPos - n);
    Exit;
  end;
  Result := Copy(ds, 1, pointPos) + '.' + Copy(ds, pointPos + 1, n - pointPos);
end;

function FmtNum(v: Double; dbl: Boolean): AnsiString;
var
  a: Double;
  isSingle: Boolean;
begin
  if v = 0 then
  begin
    Result := '0';
    Exit;
  end;
  if IsNan(v) or IsInfinite(v) then
  begin
    if IsNan(v) or (v > 0) then
      v := SINGLE_MAX
    else
      v := -SINGLE_MAX;
  end;
  a := Abs(v);
  isSingle := (not dbl) and (FRoundS(a) = a);
  if v < 0 then
    Result := '-'
  else
    Result := '';
  if isSingle then
    Result := Result + FmtMagnitude(a, 7, 'E')
  else
    Result := Result + FmtMagnitude(a, 16, 'D');
end;

function JsFormatDigits(const ds: AnsiString; exp10: Integer; neg: Boolean): AnsiString;
var
  n: Integer;
  e: AnsiString;
begin
  n := Length(ds);
  if (exp10 >= 21) or (exp10 < -6) then
  begin
    Result := ds[1];
    if n > 1 then
      Result := Result + '.' + Copy(ds, 2, n - 1);
    e := IntToStr(Abs(exp10));
    Result := Result + 'E';
    if exp10 < 0 then
      Result := Result + '-'
    else
      Result := Result + '+';
    Result := Result + e;
  end
  else if exp10 < 0 then
    Result := '0.' + Zeros(-exp10 - 1) + ds
  else if n <= exp10 + 1 then
    Result := ds + Zeros(exp10 + 1 - n)
  else
    Result := Copy(ds, 1, exp10 + 1) + '.' + Copy(ds, exp10 + 2, n - exp10 - 1);
  if neg then
    Result := '-' + Result;
end;

function JsNumText(v: Double; digits: Integer): AnsiString;
var
  ds: AnsiString;
  exp10: Integer;
begin
  if v = 0 then
  begin
    Result := '0';
    Exit;
  end;
  Decimals(v, digits, ds, exp10);
  Result := JsFormatDigits(ds, exp10, v < 0);
end;

function JsStr(v: Double): AnsiString;
var
  i, e10: Integer;
  ds, all: AnsiString;
begin
  if IsNan(v) then
    Exit('NaN');
  if IsInfinite(v) then
  begin
    if v > 0 then Exit('Infinity') else Exit('-Infinity');
  end;
  if v = 0 then
    Exit('0');
  for i := 1 to 17 do
    if RoundDigits(v, i) = v then
    begin
      Decimals(v, i, ds, e10);
      { an exact tie between two candidates: JavaScript picks the even digit }
      ExactDigits(Abs(v), all, e10);
      while (Length(all) > 1) and (all[Length(all)] = '0') do
        SetLength(all, Length(all) - 1);
      if (Length(all) = i + 1) and (all[i + 1] = '5') and (((Ord(all[i]) - 48) and 1) = 0) then
      begin
        ds := Copy(all, 1, i);
        while (Length(ds) > 1) and (ds[Length(ds)] = '0') do
          SetLength(ds, Length(ds) - 1);
        if DigitsToDouble(ds, e10) <> Abs(v) then
          Decimals(v, i, ds, e10);
      end
      else
        Decimals(v, i, ds, e10);
      Result := LowerCase(JsFormatDigits(ds, e10, v < 0));
      Exit;
    end;
  Result := LowerCase(JsNumText(v, 17));
end;

function JsToFixed(x: Double; frac: Integer): AnsiString;
var
  all: AnsiString;
  e10, intLen, need, i: Integer;
  digs: AnsiString;
  up: Boolean;
begin
  if x = 0 then
  begin
    Result := '0';
    if frac > 0 then
      Result := Result + '.' + Zeros(frac);
    Exit;
  end;
  ExactDigits(Abs(x), all, e10);
  { the integer n = round(x * 10^frac): keep the digits up to position e10 + frac }
  need := e10 + 1 + frac;         // number of digits of n (may be <= 0)
  if need < 0 then
    digs := ''
  else if need >= Length(all) then
    digs := all + Zeros(need - Length(all))
  else
  begin
    digs := Copy(all, 1, need);
    up := all[need + 1] >= '5';
    if up then
    begin
      i := Length(digs);
      while (i >= 1) and (digs[i] = '9') do
      begin
        digs[i] := '0';
        Dec(i);
      end;
      if i >= 1 then
        digs[i] := Chr(Ord(digs[i]) + 1)
      else
        digs := '1' + digs;
    end;
  end;
  if (need = 0) and (Length(all) > 0) and (all[1] >= '5') then
    digs := '1'
  else if (need = 0) then
    digs := '';
  if digs = '' then
    digs := '0';
  { digs is n; insert the decimal point frac digits from the right }
  if Length(digs) <= frac then
    digs := Zeros(frac - Length(digs) + 1) + digs;
  intLen := Length(digs) - frac;
  Result := Copy(digs, 1, intLen);
  if frac > 0 then
    Result := Result + '.' + Copy(digs, intLen + 1, frac);
  if x < 0 then
    Result := '-' + Result;
end;

function JsToExponential(x: Double; frac: Integer): AnsiString;
var
  all, ds: AnsiString;
  e10, i: Integer;
  up: Boolean;
begin
  if x = 0 then
  begin
    Result := '0';
    if frac > 0 then Result := Result + '.' + Zeros(frac);
    Result := Result + 'e+0';
    Exit;
  end;
  ExactDigits(Abs(x), all, e10);
  if frac + 1 >= Length(all) then
    ds := all + Zeros(frac + 1 - Length(all))
  else
  begin
    ds := Copy(all, 1, frac + 1);
    up := all[frac + 2] >= '5';
    if up then
    begin
      i := Length(ds);
      while (i >= 1) and (ds[i] = '9') do
      begin
        ds[i] := '0';
        Dec(i);
      end;
      if i >= 1 then
        ds[i] := Chr(Ord(ds[i]) + 1)
      else
      begin
        ds := '1' + Copy(ds, 1, Length(ds) - 1);
        Inc(e10);
      end;
    end;
  end;
  Result := ds[1];
  if frac > 0 then
    Result := Result + '.' + Copy(ds, 2, frac);
  Result := Result + 'e';
  if e10 < 0 then Result := Result + '-' else Result := Result + '+';
  Result := Result + IntToStr(Abs(e10));
  if x < 0 then Result := '-' + Result;
end;

{ ---- Microsoft Binary Format ---- }

function Mki(n: Double): AnsiString;
var
  i: Integer;
begin
  i := Integer(Trunc(RoundHalfAway(n))) and $FFFF;
  Result := Chr(i and $FF) + Chr((i shr 8) and $FF);
end;

function Cvi(const s: AnsiString): Integer;
begin
  Result := Ord(s[1]) or (Ord(s[2]) shl 8);
  if (Result and $8000) <> 0 then
    Result := Result - $10000;
end;

function Mks(v: Double; out overflow: Boolean): AnsiString;
var
  sv: Single;
  bits: LongWord;
  sign, exp, frac, mexp: LongWord;
begin
  overflow := False;
  sv := v;
  if sv = 0 then
  begin
    Result := #0#0#0#0;
    Exit;
  end;
  bits := PLongWord(@sv)^;
  sign := bits shr 31;
  exp := (bits shr 23) and $FF;
  frac := bits and $7FFFFF;
  if Integer(exp) - 127 + 129 > 255 then
  begin
    overflow := True;
    Result := '';
    Exit;
  end;
  if Integer(exp) - 127 + 129 < 1 then
  begin
    Result := #0#0#0#0;
    Exit;
  end;
  mexp := exp - 127 + 129;
  Result := Chr(frac and $FF) + Chr((frac shr 8) and $FF) +
    Chr(((frac shr 16) and $7F) or (sign shl 7)) + Chr(mexp);
end;

function Cvs(const s: AnsiString): Double;
var
  exp, b2: Integer;
  frac: LongInt;
begin
  exp := Ord(s[4]);
  if exp = 0 then
  begin
    Result := 0;
    Exit;
  end;
  b2 := Ord(s[3]);
  frac := ((b2 and $7F) shl 16) or (Ord(s[2]) shl 8) or Ord(s[1]);
  Result := (1 + frac / 8388608) * Power(2, exp - 129);
  if (b2 and $80) <> 0 then
    Result := -Result;
end;

function Mkd(v: Double; out overflow: Boolean): AnsiString;
var
  bits: QWord;
  sign: Integer;
  exp, mexp: Integer;
  frac55: QWord;
  i: Integer;
begin
  overflow := False;
  if v = 0 then
  begin
    Result := #0#0#0#0#0#0#0#0;
    Exit;
  end;
  bits := PQWord(@v)^;
  sign := Integer(bits shr 63);
  exp := Integer((bits shr 52) and $7FF);
  mexp := exp - 1023 + 129;
  if mexp > 255 then
  begin
    overflow := True;
    Result := '';
    Exit;
  end;
  if mexp < 1 then
  begin
    Result := #0#0#0#0#0#0#0#0;
    Exit;
  end;
  frac55 := (bits and $FFFFFFFFFFFFF) shl 3;
  Result := '';
  for i := 0 to 5 do
    Result := Result + Chr((frac55 shr (8 * i)) and $FF);
  Result := Result + Chr(Integer((frac55 shr 48) and $7F) or (sign shl 7)) + Chr(mexp);
end;

function Cvd(const s: AnsiString): Double;
var
  exp, b6, i: Integer;
  frac55: QWord;
begin
  exp := Ord(s[8]);
  if exp = 0 then
  begin
    Result := 0;
    Exit;
  end;
  b6 := Ord(s[7]);
  frac55 := QWord(b6 and $7F) shl 48;
  for i := 0 to 5 do
    frac55 := frac55 or (QWord(Ord(s[i + 1])) shl (8 * i));
  Result := (1 + frac55 / 36028797018963968.0) * Power(2, exp - 129);
  if (b6 and $80) <> 0 then
    Result := -Result;
end;

end.
