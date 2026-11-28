{ SPDX-License-Identifier: GPL-3.0-or-later }
unit BasicConsole;
{ A terminal on the process's stdin / stdout, for the command line interpreter and for tests. }

{$mode objfpc}{$H+}

interface

uses SysUtils, Classes, BasicTerm;

type
  { reads lines from stdin (or from a list when one is given) and writes to stdout }
  TConsoleTerm = class(TBasicTerm)
  private
    FInput: TStringList;      // when not nil, lines come from here instead of stdin
    FInputPos: Integer;
    FEcho: Boolean;
  public
    constructor Create; override;
    destructor Destroy; override;
    { feed the lines INPUT will read, one per call, instead of using stdin }
    procedure SetInputLines(lines: TStrings);
    procedure OutputString(const s: AnsiString); override;
    function GetInput: AnsiString; override;
    function InputAvailable: Boolean; override;
    function EchoesInputNewline: Boolean; override;
    property Echo: Boolean read FEcho write FEcho;
  end;

{ a terminal that collects everything written to it, for tests }
type
  TCaptureTerm = class(TBasicTerm)
  public
    Output: AnsiString;
    Inputs: TStringList;
    InputPos: Integer;
    constructor Create; override;
    destructor Destroy; override;
    procedure OutputString(const s: AnsiString); override;
    function GetInput: AnsiString; override;
    function InputAvailable: Boolean; override;
  end;

implementation

constructor TConsoleTerm.Create;
begin
  inherited Create;
  FInput := nil;
end;

destructor TConsoleTerm.Destroy;
begin
  FInput.Free;
  inherited Destroy;
end;

procedure TConsoleTerm.SetInputLines(lines: TStrings);
begin
  FInput.Free;
  FInput := TStringList.Create;
  FInput.Assign(lines);
  FInputPos := 0;
end;

procedure TConsoleTerm.OutputString(const s: AnsiString);
begin
  Track(s);
  Write(s);
  Flush(Output);
end;

function TConsoleTerm.GetInput: AnsiString;
begin
  Result := '';
  if FInput <> nil then
  begin
    if FInputPos < FInput.Count then
    begin
      Result := FInput[FInputPos];
      Inc(FInputPos);
    end;
    Exit;
  end;
  if not Eof(Input) then
    ReadLn(Input, Result);
  if (Length(Result) > 0) and (Result[Length(Result)] = #13) then
    SetLength(Result, Length(Result) - 1);
end;

function TConsoleTerm.InputAvailable: Boolean;
begin
  if FInput <> nil then
    Result := FInputPos < FInput.Count
  else
    Result := False;
end;

function TConsoleTerm.EchoesInputNewline: Boolean;
begin
  { a tty echoes the newline the user types; a pipe or a file does not }
  Result := FEcho;
end;

constructor TCaptureTerm.Create;
begin
  inherited Create;
  Inputs := TStringList.Create;
end;

destructor TCaptureTerm.Destroy;
begin
  Inputs.Free;
  inherited Destroy;
end;

procedure TCaptureTerm.OutputString(const s: AnsiString);
begin
  Track(s);
  Output := Output + s;
end;

function TCaptureTerm.GetInput: AnsiString;
begin
  if InputPos < Inputs.Count then
  begin
    Result := Inputs[InputPos];
    Inc(InputPos);
  end
  else
    Result := '';
end;

function TCaptureTerm.InputAvailable: Boolean;
begin
  Result := InputPos < Inputs.Count;
end;

end.
