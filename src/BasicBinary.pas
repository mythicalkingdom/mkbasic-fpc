{ SPDX-License-Identifier: GPL-3.0-or-later }
unit BasicBinary;
{ Reads and writes GW-BASIC's tokenized ("binary") program files.  Port of basicBinary.js.

  A GW-BASIC program saved without ,A is a binary string:
    FF                         header
    for every line:            link (2 bytes, ignored)  line number (2 bytes)  tokens...  00
    then                       00 00 (a zero link ends the program), often followed by 1A
  Bytes 81-F4 inside a line are keywords, FD/FE/FF + a byte are more keywords, and the numeric
  constants have their own codes.  Text in quotes, after REM / ' and inside DATA is stored as typed.

  Detokenize turns the file into ordinary program text (one numbered line per row) which the
  normal loader reads, so the tokenizer, LIST and SAVE stay as they are.  Tokenize does the
  opposite for SAVE.  A file with header FE is a protected (encrypted) program: Unprotect and
  Protect convert between it and the FF form. }

{$mode objfpc}{$H+}

interface

uses SysUtils, BasicNum, BasicKeywords;

type
  EBinaryProgram = class(Exception);

  TProgLine = record
    number: Integer;
    text: AnsiString;      // the line without its number
  end;
  TProgLines = array of TProgLine;

function IsBinaryProgram(const data: AnsiString): Boolean;
function IsProtectedProgram(const data: AnsiString): Boolean;
function Unprotect(const data: AnsiString): AnsiString;
function Protect(const data: AnsiString): AnsiString;
function Detokenize(const data: AnsiString): AnsiString;
{ base is the address GW-BASIC links the first line from (any value works when loading) }
function Tokenize(const lines: TProgLines; base: Integer = $0801): AnsiString;

implementation

const
  KEY11: array[0..10] of Byte = ($1E, $1D, $C4, $77, $26, $97, $E0, $74, $59, $88, $7C);
  KEY13: array[0..12] of Byte = ($A9, $84, $8D, $CD, $75, $83, $43, $63, $24, $83, $19, $F7, $9A);

  { tokens of this interpreter that GW-BASIC does not have (our own numbering) }
  OWN_INPUTS = $FFA6;
  OWN_HOST = $FFA7;
  OWN_QUIT = $FFFA;

function IsBinaryProgram(const data: AnsiString): Boolean;
begin
  Result := (Length(data) > 0) and (data[1] = #$FF);
end;

function IsProtectedProgram(const data: AnsiString): Boolean;
begin
  Result := (Length(data) > 0) and (data[1] = #$FE);
end;

function BodyEnd(const data: AnsiString): Integer;
begin
  { index (0 based) just after the encrypted part: a trailing 1A is stored as is }
  if (Length(data) > 1) and (data[Length(data)] = #$1A) then
    Result := Length(data) - 1
  else
    Result := Length(data);
end;

function Unprotect(const data: AnsiString): AnsiString;
var
  e, i, n, v: Integer;
begin
  e := BodyEnd(data);
  Result := #$FF;
  for i := 1 to e - 1 do
  begin
    n := i - 1;
    v := ((Ord(data[i + 1]) - (11 - n mod 11)) and 255) xor KEY11[n mod 11] xor KEY13[n mod 13];
    Result := Result + Chr((v + (13 - n mod 13)) and 255);
  end;
  Result := Result + Copy(data, e + 1, Length(data));
end;

function Protect(const data: AnsiString): AnsiString;
var
  e, i, n, v: Integer;
begin
  e := BodyEnd(data);
  Result := #$FE;
  for i := 1 to e - 1 do
  begin
    n := i - 1;
    v := ((Ord(data[i + 1]) - (13 - n mod 13)) and 255) xor KEY11[n mod 11] xor KEY13[n mod 13];
    Result := Result + Chr((v + (11 - n mod 11)) and 255);
  end;
  Result := Result + Copy(data, e + 1, Length(data));
end;

procedure Fail(const msg: AnsiString);
begin
  raise EBinaryProgram.Create(msg);
end;

function IsAlpha(c: Char): Boolean;
begin
  Result := c in ['A'..'Z', 'a'..'z'];
end;

function IsDigit(c: Char): Boolean;
begin
  Result := c in ['0'..'9'];
end;

{ text of a single precision constant: a suffix only where the text would read back as another type }
function SingleText(v: Double): AnsiString;
var
  i: Integer;
  allDigits: Boolean;
begin
  Result := JsNumText(RoundDigits(v, 7), 7);
  allDigits := Length(Result) > 0;
  for i := 1 to Length(Result) do
    if not ((IsDigit(Result[i])) or ((i = 1) and (Result[i] = '-') and (Length(Result) > 1))) then
      allDigits := False;
  if allDigits and (Abs(v) <= 32767) then
    Result := Result + '!';
end;

function DoubleText(v: Double): AnsiString;
begin
  Result := JsNumText(RoundDigits(v, 16), 16);
  if FitsDigits(v, 7) then
    Result := Result + '#';
end;

function ToOct(v: Integer): AnsiString;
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

function Detokenize(const data: AnsiString): AnsiString;
var
  len, pos: Integer;
  lines: AnsiString;
  nlines: Integer;

  function U16(at: Integer): Integer;
  begin
    if at + 2 > len then
      Fail('truncated program file');
    Result := Ord(data[at + 1]) or (Ord(data[at + 2]) shl 8);
  end;

  function NameOf(code: Integer): AnsiString;
  var
    k: Integer;
  begin
    Result := '';
    if (code = OWN_INPUTS) or (code = OWN_HOST) or (code = OWN_QUIT) then
      Exit;
    if code = $CE then
      Exit('TAB(');
    if code = $D2 then
      Exit('SPC(');
    k := KeywordByToken(code);
    if k >= 0 then
      Result := Keywords[k].cmd;
  end;

var
  link, lineNumber, b, next, code, iv: Integer;
  outS, numText, name: AnsiString;
  lastKeyword, inString, quoted: Boolean;

  procedure Put(const text: AnsiString);
  begin
    if lastKeyword and (Length(text) > 0) and (IsAlpha(text[1]) or IsDigit(text[1]) or (text[1] = '.') or (text[1] = '&')) then
      outS := outS + ' ';
    outS := outS + text;
    lastKeyword := False;
  end;

  procedure PutKeyword(const nm: AnsiString; noTrailingSpace: Boolean);
  var
    lc: Char;
  begin
    if (Length(nm) > 0) and IsAlpha(nm[1]) and (Length(outS) > 0) then
    begin
      lc := outS[Length(outS)];
      if IsAlpha(lc) or IsDigit(lc) or (lc in ['$', '%', '!', '#', '.']) then
        outS := outS + ' ';
    end;
    outS := outS + nm;
    lastKeyword := (not noTrailingSpace) and (Length(nm) > 0) and IsAlpha(nm[Length(nm)]);
  end;

  { copy bytes as they are until the end of the line (REM, ') or, with stopAtColon, until an
    unquoted colon (DATA) }
  procedure RawText(stopAtColon: Boolean);
  var
    c: Integer;
    q: Boolean;
  begin
    q := False;
    while pos < len do
    begin
      c := Ord(data[pos + 1]);
      if c = 0 then
        Exit;
      if c = $22 then
        q := not q;
      if stopAtColon and (not q) and (c = $3A) then
        Exit;
      outS := outS + data[pos + 1];
      Inc(pos);
    end;
    Fail('truncated program file');
  end;

  procedure Need(n: Integer);
  begin
    if pos + n > len then
      Fail('truncated program file');
  end;

begin
  len := Length(data);
  pos := 1;      // after the FF header
  lines := '';
  nlines := 0;
  while True do
  begin
    link := U16(pos);
    Inc(pos, 2);
    if link = 0 then
      Break;
    lineNumber := U16(pos);
    Inc(pos, 2);
    outS := '';
    lastKeyword := False;
    inString := False;
    while True do
    begin
      if pos >= len then
        Fail('truncated program file');
      b := Ord(data[pos + 1]);
      Inc(pos);
      if b = 0 then
        Break;
      if inString then
      begin
        outS := outS + Chr(b);
        if b = $22 then
          inString := False;
        Continue;
      end;
      if b = $22 then
      begin
        Put('"');
        inString := True;
        Continue;
      end;
      if b = $3A then
      begin
        if pos < len then
          next := Ord(data[pos + 1])
        else
          next := 0;
        if next = $A1 then
          Continue;                  // ":ELSE" is stored with a colon that is not part of the text
        if (next = $8F) and (pos + 1 < len) and (Ord(data[pos + 2]) = $D9) then
        begin
          Inc(pos, 2);               // ":REM'" is how ' is stored
          Put('''');
          RawText(False);
          Continue;
        end;
        Put(':');
        Continue;
      end;
      { numeric constants }
      numText := '';
      if b = $0B then
      begin
        Need(2);
        numText := '&O' + ToOct(U16(pos));
        Inc(pos, 2);
      end
      else if b = $0C then
      begin
        Need(2);
        numText := '&H' + UpperCase(IntToHex(U16(pos), 1));
        Inc(pos, 2);
      end
      else if (b = $0D) or (b = $0E) then
      begin
        Need(2);
        numText := IntToStr(U16(pos));
        Inc(pos, 2);
      end
      else if b = $0F then
      begin
        Need(1);
        numText := IntToStr(Ord(data[pos + 1]));
        Inc(pos);
      end
      else if (b >= $11) and (b <= $1A) then
        numText := IntToStr(b - $11)
      else if (b = $10) or (b = $1B) then
        Fail('unknown code ' + LowerCase(IntToHex(b, 1)))
      else if b = $1C then
      begin
        Need(2);
        iv := U16(pos);
        if (iv and $8000) <> 0 then
          iv := iv - $10000;
        numText := IntToStr(iv);
        Inc(pos, 2);
      end
      else if b = $1D then
      begin
        Need(4);
        numText := SingleText(Cvs(Copy(data, pos + 1, 4)));
        Inc(pos, 4);
      end
      else if b = $1F then
      begin
        Need(8);
        numText := DoubleText(Cvd(Copy(data, pos + 1, 8)));
        Inc(pos, 8);
      end;
      if numText <> '' then
      begin
        Put(numText);
        Continue;
      end;
      if b >= $81 then
      begin
        code := b;
        if (b = $FD) or (b = $FE) or (b = $FF) then
        begin
          Need(1);
          code := (b shl 8) or Ord(data[pos + 1]);
          Inc(pos);
        end;
        name := NameOf(code);
        if name = '' then
          Fail('unknown token ' + LowerCase(IntToHex(code, 1)));
        if code = $8F then
        begin
          PutKeyword('REM', False);
          RawText(False);
        end
        else if code = $D9 then
        begin
          PutKeyword('''', False);
          RawText(False);
        end
        else if code = $84 then
        begin
          PutKeyword('DATA', False);
          RawText(True);
        end
        else if code = $D1 then
          PutKeyword('FN', True)       // listed as FNA(X), without a space
        else
          PutKeyword(name, False);
        Continue;
      end;
      Put(Chr(b));       // an ordinary character (a name, an operator, a space)
    end;
    lines := lines + IntToStr(lineNumber) + ' ' + outS + #13#10;
    Inc(nlines);
  end;
  Result := lines;
end;

{ ---- writing: program text -> tokenized file ---- }

{ the code of a keyword GW-BASIC has, or -1 }
function CodeOf(const kw: AnsiString): Integer;
var
  k: Integer;
begin
  Result := -1;
  if (Length(kw) = 0) or not (kw[1] in ['A'..'Z']) then
    Exit;
  k := KeywordByName(kw);
  if k < 0 then
    Exit;
  if (Keywords[k].token = OWN_INPUTS) or (Keywords[k].token = OWN_HOST) or (Keywords[k].token = OWN_QUIT) then
    Exit;
  Result := Keywords[k].token;
end;

function OperatorCode(c: Char): Integer;
begin
  case c of
    '>': Result := $E6;
    '=': Result := $E7;
    '<': Result := $E8;
    '+': Result := $E9;
    '-': Result := $EA;
    '*': Result := $EB;
    '/': Result := $EC;
    '^': Result := $ED;
    '\': Result := $F4;
  else
    Result := -1;
  end;
end;

function IsLineNumberKeyword(const kw: AnsiString): Boolean;
begin
  Result := (kw = 'GOTO') or (kw = 'GOSUB') or (kw = 'THEN') or (kw = 'ELSE') or
    (kw = 'RESTORE') or (kw = 'RUN') or (kw = 'RESUME');
end;

function HexVal(c: Char): Integer;
begin
  case c of
    '0'..'9': Result := Ord(c) - 48;
    'a'..'f': Result := Ord(c) - 87;
    'A'..'F': Result := Ord(c) - 55;
  else
    Result := -1;
  end;
end;

{ turn the text of one program line (without its number) into token bytes }
function Crunch(const text: AnsiString): AnsiString;
var
  n, i, j, run, code, q, expDigits, k: Integer;
  lineRef, erlRef: Boolean;
  c: Char;
  hex: Boolean;
  v: Double;
  kw, word, mant, expStr, suffix, whole, ds: AnsiString;
  isInteger, isDouble, hasDot, hasD: Boolean;
  bytes: AnsiString;
  ovf: Boolean;
  after: Char;
  quoted: Boolean;
  fnCode: Integer;
  outS: AnsiString;

  procedure EmitCode(cd: Integer);
  begin
    if cd > 255 then
      outS := outS + Chr(cd shr 8) + Chr(cd and 255)
    else
      outS := outS + Chr(cd);
  end;

  procedure EmitRaw(fromI, toI: Integer);   // 0 based, toI exclusive
  var
    kk: Integer;
  begin
    for kk := fromI to toI - 1 do
      outS := outS + text[kk + 1];
  end;

  procedure U16(val: Integer);
  begin
    outS := outS + Chr(val and 255) + Chr((val shr 8) and 255);
  end;

begin
  outS := '';
  n := Length(text);
  i := 0;
  lineRef := False;
  erlRef := False;
  while i < n do
  begin
    c := text[i + 1];
    if c = '"' then
    begin
      q := Pos('"', Copy(text, i + 2, n));
      if q = 0 then
        j := n
      else
        j := i + 1 + q;
      EmitRaw(i, j);
      i := j;
      lineRef := False;
      erlRef := False;
      Continue;
    end;
    if c = ' ' then
    begin
      outS := outS + ' ';
      Inc(i);
      Continue;
    end;
    if c = ':' then
    begin
      outS := outS + ':';
      Inc(i);
      lineRef := False;
      erlRef := False;
      Continue;
    end;
    if c = '''' then
    begin
      outS := outS + #$3A#$8F#$D9;      // ' is stored as :REM'
      EmitRaw(i + 1, n);
      Break;
    end;
    { &H and &O constants }
    if c = '&' then
    begin
      j := i + 1;
      hex := False;
      if (j < n) and (UpCase(text[j + 1]) = 'H') and (j + 1 < n) and (HexVal(text[j + 2]) >= 0) then
      begin
        hex := True;
        Inc(j);
        v := 0;
        k := j;
        while (k < n) and (HexVal(text[k + 1]) >= 0) do
        begin
          v := v * 16 + HexVal(text[k + 1]);
          Inc(k);
        end;
        if v > $FFFF then
          Fail('Overflow');
        outS := outS + #$0C;
        U16(Trunc(v));
        i := k;
        lineRef := False;
        erlRef := False;
        Continue;
      end;
      if (j < n) and (UpCase(text[j + 1]) = 'O') then
        Inc(j);
      if (j < n) and (text[j + 1] in ['0'..'7']) then
      begin
        v := 0;
        k := j;
        while (k < n) and (text[k + 1] in ['0'..'7']) do
        begin
          v := v * 8 + (Ord(text[k + 1]) - 48);
          Inc(k);
        end;
        if v > $FFFF then
          Fail('Overflow');
        outS := outS + #$0B;
        U16(Trunc(v));
        i := k;
        lineRef := False;
        erlRef := False;
        Continue;
      end;
    end;
    { decimal numbers: digits [.digits] | .digits, optional E/D exponent, optional # or ! }
    if IsDigit(c) or ((c = '.') and (i + 1 < n) and IsDigit(text[i + 2])) then
    begin
      j := i;
      mant := '';
      hasDot := False;
      while (j < n) and IsDigit(text[j + 1]) do
      begin
        mant := mant + text[j + 1];
        Inc(j);
      end;
      if (j < n) and (text[j + 1] = '.') then
      begin
        hasDot := True;
        mant := mant + '.';
        Inc(j);
        while (j < n) and IsDigit(text[j + 1]) do
        begin
          mant := mant + text[j + 1];
          Inc(j);
        end;
      end;
      expStr := '';
      hasD := False;
      if (j < n) and (UpCase(text[j + 1]) in ['E', 'D']) then
      begin
        k := j + 1;
        if (k < n) and (text[k + 1] in ['+', '-']) then
          Inc(k);
        expDigits := 0;
        while (k + expDigits < n) and IsDigit(text[k + expDigits + 1]) do
          Inc(expDigits);
        if expDigits > 0 then
        begin
          hasD := UpCase(text[j + 1]) = 'D';
          expStr := Copy(text, j + 2, k + expDigits - j - 1);
          j := k + expDigits;
        end;
      end;
      suffix := '';
      if (j < n) and (text[j + 1] in ['#', '!']) then
      begin
        suffix := text[j + 1];
        Inc(j);
      end;
      { the value }
      whole := mant;
      ds := '';
      k := Pos('.', whole);
      if k > 0 then
      begin
        ds := Copy(whole, 1, k - 1) + Copy(whole, k + 1, Length(whole));
        code := -(Length(whole) - k);
      end
      else
      begin
        ds := whole;
        code := 0;
      end;
      if expStr <> '' then
        code := code + StrToInt(StringReplace(expStr, '+', '', []));
      v := DecToDouble(ds, code);
      isInteger := (not hasDot) and (expStr = '') and (suffix = '');
      if isInteger and (lineRef or erlRef) and (v <= 65529) then
      begin
        outS := outS + #$0E;
        U16(Trunc(v));
      end
      else if isInteger and (v <= 9) then
        outS := outS + Chr($11 + Trunc(v))
      else if isInteger and (v <= 255) then
        outS := outS + #$0F + Chr(Trunc(v))
      else if isInteger and (v <= 32767) then
      begin
        outS := outS + #$1C;
        U16(Trunc(v));
      end
      else
      begin
        isDouble := (suffix = '#') or hasD or ((suffix <> '!') and (not FitsDigits(v, 7)));
        if isDouble then
          bytes := Mkd(v, ovf)
        else
          bytes := Mks(v, ovf);
        if ovf then
          Fail('Overflow');
        if isDouble then
          outS := outS + #$1F + bytes
        else
          outS := outS + #$1D + bytes;
      end;
      i := j;
      { in ON x GOTO 10,20,30 the numbers after the commas are line numbers too }
      k := i;
      while (k < n) and (text[k + 1] = ' ') do
        Inc(k);
      if k < n then
        after := text[k + 1]
      else
        after := #0;
      lineRef := lineRef and (after = ',');
      erlRef := False;
      Continue;
    end;
    if IsAlpha(c) then
    begin
      { GW-BASIC recognizes a keyword only as a whole word: the run of letters, digits and dots has
        to be the keyword (LEFT$ and the like include their $).  FORI=1TO3 is stored as letters. }
      run := i + 1;
      while (run < n) and (IsAlpha(text[run + 1]) or IsDigit(text[run + 1]) or (text[run + 1] = '.')) do
        Inc(run);
      word := UpperCase(Copy(text, i + 1, run - i));
      kw := '';
      if (run < n) and (text[run + 1] = '$') and (CodeOf(word + '$') >= 0) then
      begin
        kw := word + '$';
        Inc(run);
      end
      else if CodeOf(word) >= 0 then
        kw := word;
      if (kw = '') and (Length(word) >= 3) and (Copy(word, 1, 2) = 'FN') then
      begin
        { a user function name: the token FN, then the name (FNA(X) is FN A ( X )) }
        fnCode := CodeOf('FN');
        EmitCode(fnCode);
        EmitRaw(i + 2, run);
        i := run;
        lineRef := False;
        erlRef := False;
        Continue;
      end;
      if kw = '' then
      begin
        EmitRaw(i, run);           // a name
        i := run;
        lineRef := False;
        erlRef := False;
        Continue;
      end;
      code := CodeOf(kw);
      i := run;
      if kw = 'REM' then
      begin
        EmitCode(code);
        EmitRaw(i, n);             // the rest of the line is text
        Break;
      end;
      if kw = 'DATA' then
      begin
        EmitCode(code);
        quoted := False;
        while i < n do
        begin
          if text[i + 1] = '"' then
            quoted := not quoted
          else if (text[i + 1] = ':') and (not quoted) then
            Break;
          outS := outS + text[i + 1];
          Inc(i);
        end;
        Continue;
      end;
      if kw = 'ELSE' then
        outS := outS + ':';        // ELSE is stored with a colon in front of it
      EmitCode(code);
      if ((kw = 'TAB') or (kw = 'SPC')) and (i < n) and (text[i + 1] = '(') then
        Inc(i);                    // TAB( and SPC( are single tokens that include the parenthesis
      lineRef := IsLineNumberKeyword(kw);
      erlRef := kw = 'ERL';
      Continue;
    end;
    code := OperatorCode(c);
    if code >= 0 then
    begin
      outS := outS + Chr(code);
      Inc(i);
      lineRef := False;
      { ERL = 100 and ERL <> 100: the comparison keeps the line number meaning }
      erlRef := erlRef and (c in ['<', '>', '=']);
      Continue;
    end;
    outS := outS + c;              // ( ) , ; # $ % ! ...
    Inc(i);
    if c <> ',' then
      lineRef := False;
    erlRef := False;
  end;
  Result := outS;
end;

function Tokenize(const lines: TProgLines; base: Integer): AnsiString;
var
  i, address: Integer;
  body: AnsiString;
begin
  address := base;
  Result := #$FF;
  for i := 0 to High(lines) do
  begin
    body := Crunch(lines[i].text);
    address := address + 4 + Length(body) + 1;
    Result := Result + Chr(address and 255) + Chr((address shr 8) and 255) +
      Chr(lines[i].number and 255) + Chr((lines[i].number shr 8) and 255) + body + #0;
  end;
  Result := Result + #0#0#$1A;
end;

end.
