{ SPDX-License-Identifier: GPL-3.0-or-later }
program hosttest;
{ HOST$ through the registry of host commands (HostReg) }
{$mode objfpc}{$H+}
uses SysUtils, Classes, BasicNum, BasicFiles, BasicTerm, BasicConsole, Basic, HostReg;

type
  TMine = class
    function Handle(const Verb: string; Args: TStrings; Res: THostResult; out Err: string): Boolean;
  end;

function TMine.Handle(const Verb: string; Args: TStrings; Res: THostResult; out Err: string): Boolean;
begin
  Result := True;
  if Verb = 'demo.list' then
  begin
    Res.Table(['name', 'n']);
    Res.Row(['alpha', '1']);
    Res.Row(['beta', '2']);
  end
  else begin Err := 'no such demo command'; Result := False; end;
end;

var
  Fails: Integer = 0;

function RunProg(Term: TCaptureTerm; const Prog: string): AnsiString;
var
  B: TBasic;
  Lines: TStringList;
begin
  B := TBasic.Create(Term, TDirFiles.Create(GetCurrentDir), True);
  Lines := TStringList.Create;
  try
    B.Locked := True;
    MaskFloatExceptions;
    if B.LoadProgramText(Prog, False) then
      Result := B.RunLocked(-1)
    else
      Result := 'load';
  finally
    B.Free;
    Lines.Free;
  end;
end;

procedure Check(const Name: string; Ok: Boolean; const Info: string = '');
begin
  if Ok then WriteLn('ok   ', Name) else begin WriteLn('FAIL ', Name, '  ', Info); Inc(Fails); end;
end;

var
  T: TCaptureTerm;
  M: TMine;
  St: AnsiString;
begin
  M := TMine.Create;
  T := TCaptureTerm.Create;
  RunProg(T, '10 PRINT HOST$("x")' + #10);
  Check('without a registry HOST$ is an error (Illegal function call)', Pos('Illegal function call', T.Output) > 0, T.Output);
  T.Free;
  T := TCaptureTerm.Create;
  T.Hosts.Add('demo', 'a demo', 'list', @M.Handle);
  St := RunProg(T, '10 N=VAL(HOST$("demo.list"))' + #10 + '20 FOR I=1 TO N' + #10 + '30 PRINT HOST$("field "+MID$(STR$(I),2)+" name");"/";HOST$("field "+MID$(STR$(I),2)+" n")' + #10 + '40 NEXT I' + #10 + '50 PRINT HOST$("=demo.list")' + #10);
  Check('a provider added to the terminal answers (table, field, =)', (St = 'end') and (Pos('alpha/1', T.Output) > 0) and (Pos('beta/2', T.Output) > 0) and (Pos('alpha' + #9 + '1', T.Output) > 0), St + '|' + T.Output);
  T.Free;
  T := TCaptureTerm.Create;
  T.Hosts.Add('demo', 'a demo', 'list', @M.Handle);
  RunProg(T, '10 PRINT HOST$("demo.nope")' + #10);
  Check('an error of the provider is a BASIC error with its text', Pos('no such demo command', T.Output) > 0, T.Output);
  T.Free;
  T := TCaptureTerm.Create;
  RunProg(T, '10 PRINT HOST$(5)' + #10);
  Check('a number instead of a string is a type mismatch', Pos('Type mismatch', T.Output) > 0, T.Output);
  T.Free;
  M.Free;
  WriteLn('failures: ', Fails);
  if Fails > 0 then Halt(1);
end.
