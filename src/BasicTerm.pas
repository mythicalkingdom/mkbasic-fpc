{ SPDX-License-Identifier: GPL-3.0-or-later }
unit BasicTerm;
{ The terminal the interpreter talks to.  Port of the "Terminal abstraction" of Basic.js.

  Everything is synchronous: GetInput and GetKey block until the user has typed something.  A host
  with many sessions runs one interpreter per thread (or per process) and gives each its own
  TBasicTerm (a socket, a telnet connection, ...).  Idle is called now and then while a program
  runs and while INKEY$ polls, so a host can service its sockets or look for Ctrl-C there.

  Only OutputString and GetInput have to be overridden; everything else has a default. }

{$mode objfpc}{$H+}

interface

uses SysUtils, HostReg;

type
  TBasicTerm = class
  protected
    FX, FY: Integer;       // cursor position tracked by Track (1 based)
    FWidth: Integer;
    FHosts: THostRegistry;
    function GetHosts: THostRegistry;
  public
    constructor Create; virtual;
    destructor Destroy; override;
    { write text to the screen; must be overridden }
    procedure OutputString(const s: AnsiString); virtual; abstract;
    { read one line the user typed (without the end of line); blocks }
    function GetInput: AnsiString; virtual; abstract;

    { default cursor tracking for terminals that do not know where the cursor is: call it from
      OutputString with the text just written }
    procedure Track(const s: AnsiString);
    procedure SetColor(fg, bg: Integer); virtual;
    procedure ClearScreen; virtual;
    procedure GotoXY(ax, ay: Integer); virtual;
    procedure GetXY(out ax, ay: Integer); virtual;
    procedure SetWidth(n: Integer); virtual;
    procedure EndSession; virtual;

    { keyboard: INKEY$ and INPUT$.  A terminal that cannot report single keys leaves HasKeys False
      and the interpreter falls back to whole lines from GetInput }
    function HasKeys: Boolean; virtual;
    function KeysAvailable: Boolean; virtual;
    function GetKey: AnsiString; virtual;
    { a typed line is waiting for GetInput (used by INKEY$ on line based terminals) }
    function InputAvailable: Boolean; virtual;

    { printer: LPRINT, LLIST, OPEN "LPT1:".  Without it they give Device Unavailable }
    function HasPrinter: Boolean; virtual;
    procedure PrinterWrite(const s: AnsiString); virtual;

    { called now and then while a program runs and while INKEY$ polls }
    procedure Idle; virtual;
    { return True when the user asked to stop the program (Ctrl-C / Break) }
    function PollBreak: Boolean; virtual;

    { the terminal shows the end of a typed line itself, so the interpreter must not print CR LF
      after INPUT (a tty readline does this) }
    function EchoesInputNewline: Boolean; virtual;

    { HOST$(command$): a question to the program the interpreter runs in; the answer is text.  err <> '' is a BASIC error with that text.
      The default asks the registry of host commands (HostReg: Hosts.Add('prefix', ...) adds commands of the embedding program or of a unit it
      uses); with none added the call is an error (Illegal function call).  An embedder with its own idea overrides it. }
    function HostCall(const cmd: AnsiString; out err: AnsiString): AnsiString; virtual;
    { the registry of host commands of this terminal (made when first used) }
    property Hosts: THostRegistry read GetHosts;
  end;

implementation

constructor TBasicTerm.Create;
begin
  inherited Create;
  FX := 1;
  FY := 1;
  FWidth := 80;
end;

procedure TBasicTerm.Track(const s: AnsiString);
var
  i: Integer;
begin
  for i := 1 to Length(s) do
    case s[i] of
      #8:
        begin
          Dec(FX);
          if FX < 1 then FX := 1;
        end;
      #10:
        begin
          Inc(FY);
          if FY > 24 then FY := 24;
        end;
      #13: FX := 1;
    else
      Inc(FX);
      if FX > FWidth then
      begin
        FX := 1;
        Inc(FY);
        if FY > 24 then FY := 24;
      end;
    end;
end;

procedure TBasicTerm.SetColor(fg, bg: Integer);
begin
end;

procedure TBasicTerm.ClearScreen;
begin
  OutputString(StringOfChar(#13, 0) + StringReplace(StringOfChar('~', 24), '~', #13#10, [rfReplaceAll]));
  FX := 1;
  FY := 1;
end;

procedure TBasicTerm.GotoXY(ax, ay: Integer);
begin
  FX := ax;
  FY := ay;
end;

procedure TBasicTerm.GetXY(out ax, ay: Integer);
begin
  ax := FX;
  ay := FY;
end;

procedure TBasicTerm.SetWidth(n: Integer);
begin
  FWidth := n;
end;

procedure TBasicTerm.EndSession;
begin
end;

function TBasicTerm.HasKeys: Boolean;
begin
  Result := False;
end;

function TBasicTerm.KeysAvailable: Boolean;
begin
  Result := False;
end;

function TBasicTerm.GetKey: AnsiString;
begin
  Result := '';
end;

function TBasicTerm.InputAvailable: Boolean;
begin
  Result := False;
end;

function TBasicTerm.HasPrinter: Boolean;
begin
  Result := False;
end;

procedure TBasicTerm.PrinterWrite(const s: AnsiString);
begin
end;

procedure TBasicTerm.Idle;
begin
end;

function TBasicTerm.PollBreak: Boolean;
begin
  Result := False;
end;

function TBasicTerm.EchoesInputNewline: Boolean;
begin
  Result := False;
end;

destructor TBasicTerm.Destroy;
begin
  FHosts.Free;
  inherited Destroy;
end;

function TBasicTerm.GetHosts: THostRegistry;
begin
  if FHosts = nil then FHosts := THostRegistry.Create;
  Result := FHosts;
end;

function TBasicTerm.HostCall(const cmd: AnsiString; out err: AnsiString): AnsiString;
begin
  if FHosts <> nil then
    Result := FHosts.Call(cmd, err)
  else
  begin
    Result := '';
    err := 'Illegal function call';
  end;
end;

end.
