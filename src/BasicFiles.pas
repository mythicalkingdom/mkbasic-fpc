{ SPDX-License-Identifier: GPL-3.0-or-later }
unit BasicFiles;
{ File system adapters for the interpreter.  Port of basicFiles.js.

  The interpreter never touches the real file system directly: it talks to a TBasicFiles
  object, so a server hosting many sessions can give every session its own storage.
  File contents are binary strings (every character is a byte 0-255).

  Errors are raised as EBasicFS with a Node style Code: ENOENT, EEXIST, EACCES, EINVAL,
  ENOTDIR, EPERM (denied).  The interpreter maps them to GW-BASIC's error numbers. }

{$mode objfpc}{$H+}

interface

uses SysUtils, Classes, Contnrs;

type
  EBasicFS = class(Exception)
  public
    Code: string;
    constructor CreateCode(const aCode, aMessage: string);
  end;

  TNameList = array of AnsiString;

  TFileStat = record
    Size: Int64;
    MTime: TDateTime;
  end;

  TBasicFiles = class
  public
    function ReadFile(const name: AnsiString): AnsiString; virtual; abstract;
    procedure WriteFile(const name, data: AnsiString); virtual; abstract;
    function Exists(const name: AnsiString): Boolean; virtual; abstract;
    procedure Remove(const name: AnsiString); virtual; abstract;
    procedure Rename(const fromName, toName: AnsiString); virtual; abstract;
    function List: TNameList; virtual; abstract;
    { file size and modification time; raises ENOENT }
    function Stat(const name: AnsiString): TFileStat; virtual; abstract;
    procedure SetTime(const name: AnsiString; when: TDateTime); virtual; abstract;
  end;

  { files in one directory, never leaving it (no .., no drive letters, no symlinks out) }
  TDirFiles = class(TBasicFiles)
  private
    FRoot: AnsiString;
    function Resolve(const name: AnsiString): AnsiString;
    function InsideRoot(const p: AnsiString): Boolean;
  public
    constructor Create(const rootDir: AnsiString);
    function ReadFile(const name: AnsiString): AnsiString; override;
    procedure WriteFile(const name, data: AnsiString); override;
    function Exists(const name: AnsiString): Boolean; override;
    procedure Remove(const name: AnsiString); override;
    procedure Rename(const fromName, toName: AnsiString); override;
    function List: TNameList; override;
    function Stat(const name: AnsiString): TFileStat; override;
    procedure SetTime(const name: AnsiString; when: TDateTime); override;
  end;

  { everything in memory, handy for tests and for sessions that must not touch the disk }
  TMemoryFiles = class(TBasicFiles)
  private
    FNames: TStringList;     // upper case key -> object holds the entry
    function Find(const name: AnsiString; mustExist: Boolean): Integer;
  public
    FixedTime: TDateTime;    // when non zero, the time given to files that are written
    constructor Create;
    destructor Destroy; override;
    function ReadFile(const name: AnsiString): AnsiString; override;
    procedure WriteFile(const name, data: AnsiString); override;
    function Exists(const name: AnsiString): Boolean; override;
    procedure Remove(const name: AnsiString); override;
    procedure Rename(const fromName, toName: AnsiString); override;
    function List: TNameList; override;
    function Stat(const name: AnsiString): TFileStat; override;
    procedure SetTime(const name: AnsiString; when: TDateTime); override;
  end;

  { every operation fails with Permission denied (GW-BASIC error 70) }
  TDenyFiles = class(TBasicFiles)
  public
    function ReadFile(const name: AnsiString): AnsiString; override;
    procedure WriteFile(const name, data: AnsiString); override;
    function Exists(const name: AnsiString): Boolean; override;
    procedure Remove(const name: AnsiString); override;
    procedure Rename(const fromName, toName: AnsiString); override;
    function List: TNameList; override;
    function Stat(const name: AnsiString): TFileStat; override;
    procedure SetTime(const name: AnsiString; when: TDateTime); override;
  end;

implementation

type
  TMemEntry = class
    Name: AnsiString;
    Data: AnsiString;
    Time: TDateTime;
  end;

constructor EBasicFS.CreateCode(const aCode, aMessage: string);
begin
  inherited Create(aMessage);
  Code := aCode;
end;

{$IFDEF UNIX}
function c_realpath(path, resolved: PChar): PChar; cdecl; external 'c' name 'realpath';
{$ENDIF}

function RealPathOf(const p: AnsiString): AnsiString;
{$IFDEF UNIX}
var
  buf: array[0..4095] of Char;
begin
  if c_realpath(PChar(p), @buf[0]) = nil then
    Result := ''
  else
    Result := StrPas(@buf[0]);
end;
{$ELSE}
begin
  Result := ExpandFileName(p);
end;
{$ENDIF}

{ ---- TDirFiles ---- }

constructor TDirFiles.Create(const rootDir: AnsiString);
begin
  inherited Create;
  FRoot := ExcludeTrailingPathDelimiter(ExpandFileName(rootDir));
end;

function TDirFiles.InsideRoot(const p: AnsiString): Boolean;
var
  realRoot: AnsiString;
begin
  realRoot := RealPathOf(FRoot);
  if realRoot = '' then
    realRoot := FRoot;
  Result := (p = realRoot) or (Pos(realRoot + PathDelim, p) = 1);
end;

{ find an entry of dir whose name matches part ignoring case, '' if none }
function MatchEntry(const dir, part: AnsiString): AnsiString;
var
  sr: TSearchRec;
  lower: AnsiString;
begin
  Result := '';
  lower := LowerCase(part);
  if FindFirst(IncludeTrailingPathDelimiter(dir) + '*', faAnyFile, sr) = 0 then
  begin
    repeat
      if LowerCase(sr.Name) = lower then
      begin
        Result := sr.Name;
        Break;
      end;
    until FindNext(sr) <> 0;
    FindClose(sr);
  end;
end;

function TDirFiles.Resolve(const name: AnsiString): AnsiString;
var
  parts: TStringList;
  norm, part, cur, nxt, entry, real: AnsiString;
  i: Integer;
  found: Boolean;
begin
  if (name = '') or (Pos(#0, name) > 0) then
    raise EBasicFS.CreateCode('EINVAL', 'Bad file name');
  norm := StringReplace(name, '\', '/', [rfReplaceAll]);
  parts := TStringList.Create;
  try
    parts.Delimiter := '/';
    parts.StrictDelimiter := True;
    parts.DelimitedText := norm;
    for i := parts.Count - 1 downto 0 do
      if parts[i] = '' then
        parts.Delete(i);
    if parts.Count = 0 then
      raise EBasicFS.CreateCode('EINVAL', 'Bad file name');
    cur := FRoot;
    for i := 0 to parts.Count - 1 do
    begin
      part := parts[i];
      if (part = '..') or (part = '.') or ((Length(part) = 2) and (part[2] = ':') and
         (UpCase(part[1]) in ['A'..'Z'])) then
        raise EBasicFS.CreateCode('EACCES', 'Path not allowed');
      nxt := cur + PathDelim + part;
      found := FileExists(nxt) or DirectoryExists(nxt);
      if not found then
      begin
        entry := MatchEntry(cur, part);
        if entry <> '' then
        begin
          nxt := cur + PathDelim + entry;
          found := True;
        end;
      end;
      if (not found) and (i < parts.Count - 1) then
        raise EBasicFS.CreateCode('ENOTDIR', 'Path not found');
      cur := nxt;
    end;
  finally
    parts.Free;
  end;
  { refuse to follow symbolic links out of the root }
  real := RealPathOf(cur);
  if real <> '' then
  begin
    if not InsideRoot(real) then
      raise EBasicFS.CreateCode('EACCES', 'Path not allowed');
  end
  else
  begin
    real := RealPathOf(ExtractFileDir(cur));
    if real = '' then
      raise EBasicFS.CreateCode('ENOTDIR', 'Path not found');
    if not InsideRoot(real) then
      raise EBasicFS.CreateCode('EACCES', 'Path not allowed');
  end;
  Result := cur;
end;

function TDirFiles.ReadFile(const name: AnsiString): AnsiString;
var
  p: AnsiString;
  fs: TFileStream;
begin
  p := Resolve(name);
  if not FileExists(p) then
    raise EBasicFS.CreateCode('ENOENT', 'File not found');
  try
    fs := TFileStream.Create(p, fmOpenRead or fmShareDenyNone);
  except
    on E: EFOpenError do
      raise EBasicFS.CreateCode('EACCES', 'Permission denied');
  end;
  try
    SetLength(Result, fs.Size);
    if fs.Size > 0 then
      fs.ReadBuffer(Result[1], fs.Size);
  finally
    fs.Free;
  end;
end;

procedure TDirFiles.WriteFile(const name, data: AnsiString);
var
  p: AnsiString;
  fs: TFileStream;
begin
  p := Resolve(name);
  if DirectoryExists(p) then
    raise EBasicFS.CreateCode('EACCES', 'Permission denied');
  try
    fs := TFileStream.Create(p, fmCreate);
  except
    on E: EFCreateError do
      raise EBasicFS.CreateCode('ENOTDIR', 'Path not found');
  end;
  try
    if Length(data) > 0 then
      fs.WriteBuffer(data[1], Length(data));
  finally
    fs.Free;
  end;
end;

function TDirFiles.Exists(const name: AnsiString): Boolean;
begin
  try
    Result := FileExists(Resolve(name));
  except
    on E: EBasicFS do
      Result := False;
  end;
end;

procedure TDirFiles.Remove(const name: AnsiString);
var
  p: AnsiString;
begin
  p := Resolve(name);
  if not FileExists(p) then
    raise EBasicFS.CreateCode('ENOENT', 'File not found');
  if not DeleteFile(p) then
    raise EBasicFS.CreateCode('EACCES', 'Permission denied');
end;

procedure TDirFiles.Rename(const fromName, toName: AnsiString);
var
  pf, pt: AnsiString;
begin
  pf := Resolve(fromName);
  pt := Resolve(toName);
  if not FileExists(pf) then
    raise EBasicFS.CreateCode('ENOENT', 'File not found');
  if FileExists(pt) then
    raise EBasicFS.CreateCode('EEXIST', 'File already exists');
  if not RenameFile(pf, pt) then
    raise EBasicFS.CreateCode('EACCES', 'Permission denied');
end;

function TDirFiles.List: TNameList;
var
  sr: TSearchRec;
  n: Integer;
begin
  SetLength(Result, 0);
  n := 0;
  if FindFirst(FRoot + PathDelim + '*', faAnyFile, sr) = 0 then
  begin
    repeat
      if (sr.Attr and faDirectory) = 0 then
      begin
        SetLength(Result, n + 1);
        Result[n] := sr.Name;
        Inc(n);
      end;
    until FindNext(sr) <> 0;
    FindClose(sr);
  end;
end;

function TDirFiles.Stat(const name: AnsiString): TFileStat;
var
  p: AnsiString;
  sr: TSearchRec;
begin
  p := Resolve(name);
  if FindFirst(p, faAnyFile, sr) <> 0 then
    raise EBasicFS.CreateCode('ENOENT', 'File not found');
  Result.Size := sr.Size;
  Result.MTime := FileDateToDateTime(sr.Time);
  FindClose(sr);
end;

procedure TDirFiles.SetTime(const name: AnsiString; when: TDateTime);
var
  p: AnsiString;
begin
  p := Resolve(name);
  if not FileExists(p) then
    raise EBasicFS.CreateCode('ENOENT', 'File not found');
  FileSetDate(p, DateTimeToFileDate(when));
end;

{ ---- TMemoryFiles ---- }

constructor TMemoryFiles.Create;
begin
  inherited Create;
  FNames := TStringList.Create;
  FNames.CaseSensitive := True;
  FixedTime := 0;
end;

destructor TMemoryFiles.Destroy;
var
  i: Integer;
begin
  for i := 0 to FNames.Count - 1 do
    FNames.Objects[i].Free;
  FNames.Free;
  inherited Destroy;
end;

function TMemoryFiles.Find(const name: AnsiString; mustExist: Boolean): Integer;
begin
  if name = '' then
    raise EBasicFS.CreateCode('EINVAL', 'Bad file name');
  Result := FNames.IndexOf(UpperCase(name));
  if mustExist and (Result < 0) then
    raise EBasicFS.CreateCode('ENOENT', 'File not found');
end;

function TMemoryFiles.ReadFile(const name: AnsiString): AnsiString;
begin
  Result := TMemEntry(FNames.Objects[Find(name, True)]).Data;
end;

procedure TMemoryFiles.WriteFile(const name, data: AnsiString);
var
  i: Integer;
  e: TMemEntry;
begin
  i := Find(name, False);
  if i < 0 then
  begin
    e := TMemEntry.Create;
    e.Name := name;
    FNames.AddObject(UpperCase(name), e);
  end
  else
    e := TMemEntry(FNames.Objects[i]);
  e.Data := data;
  if FixedTime <> 0 then
    e.Time := FixedTime
  else
    e.Time := Now;
end;

function TMemoryFiles.Exists(const name: AnsiString): Boolean;
begin
  Result := Find(name, False) >= 0;
end;

procedure TMemoryFiles.Remove(const name: AnsiString);
var
  i: Integer;
begin
  i := Find(name, True);
  FNames.Objects[i].Free;
  FNames.Delete(i);
end;

procedure TMemoryFiles.Rename(const fromName, toName: AnsiString);
var
  i: Integer;
  e: TMemEntry;
begin
  i := Find(fromName, True);
  if Find(toName, False) >= 0 then
    raise EBasicFS.CreateCode('EEXIST', 'File already exists');
  e := TMemEntry(FNames.Objects[i]);
  e.Name := toName;
  FNames.Strings[i] := UpperCase(toName);
end;

function TMemoryFiles.List: TNameList;
var
  i: Integer;
begin
  SetLength(Result, FNames.Count);
  for i := 0 to FNames.Count - 1 do
    Result[i] := TMemEntry(FNames.Objects[i]).Name;
end;

function TMemoryFiles.Stat(const name: AnsiString): TFileStat;
var
  e: TMemEntry;
begin
  e := TMemEntry(FNames.Objects[Find(name, True)]);
  Result.Size := Length(e.Data);
  Result.MTime := e.Time;
end;

procedure TMemoryFiles.SetTime(const name: AnsiString; when: TDateTime);
begin
  TMemEntry(FNames.Objects[Find(name, True)]).Time := when;
end;

{ ---- TDenyFiles ---- }

function TDenyFiles.ReadFile(const name: AnsiString): AnsiString;
begin
  raise EBasicFS.CreateCode('EPERM', 'Permission denied');
end;

procedure TDenyFiles.WriteFile(const name, data: AnsiString);
begin
  raise EBasicFS.CreateCode('EPERM', 'Permission denied');
end;

function TDenyFiles.Exists(const name: AnsiString): Boolean;
begin
  raise EBasicFS.CreateCode('EPERM', 'Permission denied');
end;

procedure TDenyFiles.Remove(const name: AnsiString);
begin
  raise EBasicFS.CreateCode('EPERM', 'Permission denied');
end;

procedure TDenyFiles.Rename(const fromName, toName: AnsiString);
begin
  raise EBasicFS.CreateCode('EPERM', 'Permission denied');
end;

function TDenyFiles.List: TNameList;
begin
  raise EBasicFS.CreateCode('EPERM', 'Permission denied');
end;

function TDenyFiles.Stat(const name: AnsiString): TFileStat;
begin
  raise EBasicFS.CreateCode('EPERM', 'Permission denied');
end;

procedure TDenyFiles.SetTime(const name: AnsiString; when: TDateTime);
begin
  raise EBasicFS.CreateCode('EPERM', 'Permission denied');
end;

end.
