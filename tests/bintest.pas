{ SPDX-License-Identifier: GPL-3.0-or-later }
program bintest;
{$mode objfpc}{$H+}
uses SysUtils, Classes, BasicNum, BasicKeywords, BasicBinary;

function Slurp(const fn: string): AnsiString;
var fs: TFileStream;
begin
  fs := TFileStream.Create(fn, fmOpenRead);
  try SetLength(Result, fs.Size); if fs.Size > 0 then fs.ReadBuffer(Result[1], fs.Size); finally fs.Free; end;
end;

var
  n, bad, i, p: Integer; data, text, back, want, ln: AnsiString; lines: TProgLines; sl: TStringList; nr: Integer;
begin
  MaskFloatExceptions;
  bad := 0;
  for n := 1 to 5 do
  begin
    data := Slurp(Format('testing/TEST%d.BAS', [n]));
    if IsProtectedProgram(data) then data := Unprotect(data);
    text := Detokenize(data);
    want := Slurp(Format('tests/golden/TEST%d.txt', [n]));
    if text <> want then begin Inc(bad); WriteLn('TEST', n, ': detokenize differs'); WriteLn(text); WriteLn(want); end;
    sl := TStringList.Create; sl.Text := text;
    SetLength(lines, 0);
    for i := 0 to sl.Count - 1 do
    begin
      ln := sl[i]; if ln = '' then Continue;
      p := Pos(' ', ln);
      SetLength(lines, Length(lines) + 1);
      lines[High(lines)].number := StrToInt(Copy(ln, 1, p - 1));
      lines[High(lines)].text := Copy(ln, p + 1, Length(ln));
    end;
    sl.Free;
    back := Tokenize(lines, $126E);
    want := Slurp(Format('tests/golden/TEST%d.tok', [n]));
    if back <> want then begin Inc(bad); WriteLn('TEST', n, ': tokenize differs from JS'); end;
    if (n <= 4) and (back <> data) then begin Inc(bad); WriteLn('TEST', n, ': round trip differs from the real file'); end;
    if n = 5 then begin
      if Protect(Slurp('testing/TEST4.BAS')) <> Slurp('testing/TEST5.BAS') then begin Inc(bad); WriteLn('protect differs'); end;
    end;
    WriteLn('TEST', n, ' ok');
  end;
  WriteLn(bad, ' failed');
  if bad > 0 then Halt(1);
end.
