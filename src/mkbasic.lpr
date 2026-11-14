program mkbasic;
{ Command line BASIC (GW-BASIC compatible).

    basic                     interactive; lines come from stdin
    basic file.bas            load and run a program
    basic -f dir file.bas     files for OPEN/LOAD/SAVE are in dir (default: the current directory)
    basic -l lines.txt [-i input.txt]
                              feed the lines of lines.txt to the interpreter as if typed, INPUT reads
                              input.txt (used by the tests) }

{$mode objfpc}{$H+}

uses
  SysUtils, Classes, BasicNum, BasicFiles, BasicTerm, BasicConsole, Basic;

var
  term: TConsoleTerm;
  b: TBasic;
  root, progFile, linesFile, inputFile, arg, line: string;
  i: Integer;
  lines, inputs: TStringList;
  tty: Boolean;
begin
  MaskFloatExceptions;
  root := GetCurrentDir;
  progFile := '';
  linesFile := '';
  inputFile := '';
  i := 1;
  while i <= ParamCount do
  begin
    arg := ParamStr(i);
    if (arg = '-f') and (i < ParamCount) then begin Inc(i); root := ParamStr(i); end
    else if (arg = '-l') and (i < ParamCount) then begin Inc(i); linesFile := ParamStr(i); end
    else if (arg = '-i') and (i < ParamCount) then begin Inc(i); inputFile := ParamStr(i); end
    else progFile := arg;
    Inc(i);
  end;
  term := TConsoleTerm.Create;
  tty := (linesFile = '') and (progFile = '') and (FileGetAttr('/dev/stdin') >= 0);
  term.Echo := False;
  b := TBasic.Create(term, TDirFiles.Create(root), True);
  try
    if inputFile <> '' then
    begin
      inputs := TStringList.Create;
      try
        inputs.LoadFromFile(inputFile);
        term.SetInputLines(inputs);
      finally
        inputs.Free;
      end;
    end;
    if linesFile <> '' then
    begin
      lines := TStringList.Create;
      try
        lines.LoadFromFile(linesFile);
        for i := 0 to lines.Count - 1 do
          b.OneInputLine(lines[i]);
      finally
        lines.Free;
      end;
    end
    else if progFile <> '' then
    begin
      b.OneInputLine('LOAD "' + progFile + '"');
      b.OneInputLine('RUN');
    end
    else
    begin
      WriteLn('Ok');
      while not Eof(Input) do
      begin
        ReadLn(Input, line);
        b.OneInputLine(line);
        if b.RunStatus = 'system' then
          Break;
        { a numbered line only edits the program: no prompt, like GW-BASIC }
        line := Trim(line);
        if not ((line <> '') and (line[1] in ['0'..'9'])) then
          Write('Ok' + #13#10);
      end;
    end;
    b.CloseAllFiles;
  finally
    b.Free;
    term.Free;
  end;
end.
