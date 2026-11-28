program simpletest;
{ Embedding example, the FPC counterpart of basicSimpleTest.js: one session = one terminal + one
  file adapter, handed to a TBasic; the host loops "prompt, read a line, OneInputLine".

    simpletest [dir]     files live in dir (default: in-memory files that vanish on exit) }

{$mode objfpc}{$H+}

uses
  SysUtils, BasicNum, BasicFiles, BasicConsole, Basic;

var
  term: TConsoleTerm;
  files: TBasicFiles;
  b: TBasic;
  instr: AnsiString;
begin
  MaskFloatExceptions;
  term := TConsoleTerm.Create;
  term.Echo := False;
  if ParamCount >= 1 then
    files := TDirFiles.Create(ParamStr(1))
  else
    files := TMemoryFiles.Create;
  b := TBasic.Create(term, files, True);   // TBasic takes ownership of the file adapter
  try
    term.SetColor(15, 1);
    term.ClearScreen;
    while b.RunStatus <> 'system' do
    begin
      term.OutputString('> ');
      if Eof(Input) then Break;
      instr := term.GetInput;
      term.OutputString(#13#10);
      b.OneInputLine(instr);
    end;
    b.CloseAllFiles;
  finally
    b.Free;
    term.Free;
  end;
end.
