{ SPDX-License-Identifier: GPL-3.0-or-later }
program numtest;
{$mode objfpc}{$H+}
uses SysUtils, Classes, Math, BasicNum;

function HexBits(const h: string): Double;
var q: QWord; i: Integer;
begin
  q := 0;
  for i := 1 to 16 do q := (q shl 4) or QWord(StrToInt('$' + h[i]));
  Result := PDouble(@q)^;
end;
function BitsHex(v: Double): string;
var q: QWord;
begin
  q := PQWord(@v)^;
  Result := LowerCase(IntToHex(q, 16));
end;
function Hex(const s: AnsiString): string;
var i: Integer;
begin
  Result := '';
  for i := 1 to Length(s) do Result := Result + LowerCase(IntToHex(Ord(s[i]), 2));
end;

var
  f: TextFile; line: string; p1, p2: Integer; v: Double; dbl: Boolean; want, got: string;
  bad, total: Integer; parts: TStringList; ov: Boolean;
begin
  MaskFloatExceptions;
  bad := 0; total := 0;
  AssignFile(f, 'tests/num_cases.txt'); Reset(f);
  while not Eof(f) do
  begin
    ReadLn(f, line);
    p1 := Pos(' ', line); p2 := Pos(' ', Copy(line, p1 + 1, 999)) + p1;
    v := HexBits(Copy(line, 1, p1 - 1));
    dbl := line[p1 + 1] = '1';
    want := Copy(line, p2 + 1, 999);
    got := FmtNum(v, dbl);
    Inc(total);
    if got <> want then
    begin
      Inc(bad);
      if bad <= 15 then WriteLn('FMT ', v:0:17, ' dbl=', dbl, ' want "', want, '" got "', got, '"');
    end;
  end;
  CloseFile(f);
  parts := TStringList.Create;
  parts.Delimiter := ' '; parts.StrictDelimiter := True;
  AssignFile(f, 'tests/mbf_cases.txt'); Reset(f);
  while not Eof(f) do
  begin
    ReadLn(f, line);
    parts.DelimitedText := line;
    v := HexBits(parts[0]);
    Inc(total);
    got := Mks(FRoundS(v), ov); if ov then got := 'null' else got := Hex(got);
    if got <> parts[1] then begin Inc(bad); if bad <= 15 then WriteLn('MKS ', v, ' want ', parts[1], ' got ', got); end;
    Inc(total);
    got := Mkd(v, ov); if ov then got := 'null' else got := Hex(got);
    if got <> parts[2] then begin Inc(bad); if bad <= 15 then WriteLn('MKD ', v, ' want ', parts[2], ' got ', got); end;
    Inc(total);
    got := BitsHex(SingleOrDouble(v));
    if got <> parts[3] then begin Inc(bad); if bad <= 15 then WriteLn('SOD ', v:0:20, ' want ', parts[3], ' got ', got); end;
  end;
  CloseFile(f);
  AssignFile(f, 'tests/js_cases.txt'); Reset(f);
  while not Eof(f) do
  begin
    ReadLn(f, line);
    parts.DelimitedText := line;
    v := HexBits(parts[0]);
    want := Copy(line, Length(parts[0]) + Length(parts[1]) + Length(parts[2]) + 4, 999);
    Inc(total);
    if parts[1] = 'F' then got := JsToFixed(v, StrToInt(parts[2]))
    else if parts[1] = 'E' then got := JsToExponential(v, StrToInt(parts[2]))
    else got := JsStr(v);
    if got <> want then begin Inc(bad); if bad <= 25 then WriteLn(parts[1], ' ', v, ' frac=', parts[2], ' want ', want, ' got ', got); end;
  end;
  CloseFile(f);
  WriteLn(total, ' checks, ', bad, ' failed');
  if bad > 0 then Halt(1);
end.
