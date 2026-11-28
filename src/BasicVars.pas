{ SPDX-License-Identifier: GPL-3.0-or-later }
unit BasicVars;
{ Variable storage: one table per type (string, integer, single, double).  A table entry holds a
  scalar value, an array and a DEF FN function under the same name, like the JavaScript objects
  {value, data, dims, userfunction} did. }

{$mode objfpc}{$H+}

interface

uses SysUtils, Classes, BasicTypes;

const
  { arrays are stored densely; bigger ones are refused with Out of memory }
  MaxDenseElements = 20000000;

type
  TVarEntry = class
  public
    HasValue: Boolean;
    Value: TValue;
    HasDims: Boolean;
    Dims: array of Double;      // highest subscript of each dimension
    Size: Int64;                // number of elements
    Nums: array of Double;      // numeric array data (row major)
    Strs: array of AnsiString;  // string array data
    HasUF: Boolean;
    UF: TTokenList;             // body of a DEF FN, parameters replaced by userFunctionArg tokens
    ArgTypes: AnsiString;       // type characters of the DEF FN parameters
    procedure AllocateData(isString: Boolean);
    procedure EraseArray;
    procedure CopyFrom(src: TVarEntry);
  end;

  TVarTable = class
  private
    FList: TStringList;
  public
    constructor Create;
    destructor Destroy; override;
    procedure Clear;
    function Find(const name: AnsiString): TVarEntry;
    function GetOrCreate(const name: AnsiString): TVarEntry;
    function Count: Integer;
    function Entry(i: Integer): TVarEntry;
  end;

implementation

procedure TVarEntry.AllocateData(isString: Boolean);
begin
  SetLength(Nums, 0);
  SetLength(Strs, 0);
  if isString then
    SetLength(Strs, Size)
  else
    SetLength(Nums, Size);       // dynamic arrays start zeroed
end;

procedure TVarEntry.EraseArray;
begin
  HasDims := False;
  Size := 0;
  SetLength(Dims, 0);
  SetLength(Nums, 0);
  SetLength(Strs, 0);
end;

procedure TVarEntry.CopyFrom(src: TVarEntry);
begin
  HasValue := src.HasValue;
  Value := src.Value;
  HasDims := src.HasDims;
  Dims := Copy(src.Dims, 0, Length(src.Dims));
  Size := src.Size;
  Nums := Copy(src.Nums, 0, Length(src.Nums));
  Strs := Copy(src.Strs, 0, Length(src.Strs));
  HasUF := src.HasUF;
  UF := src.UF;
  ArgTypes := src.ArgTypes;
end;

constructor TVarTable.Create;
begin
  inherited Create;
  FList := TStringList.Create;
  FList.Sorted := True;
  FList.CaseSensitive := True;
  FList.Duplicates := dupError;
  FList.OwnsObjects := True;
end;

destructor TVarTable.Destroy;
begin
  FList.Free;
  inherited Destroy;
end;

procedure TVarTable.Clear;
begin
  FList.Clear;
end;

function TVarTable.Find(const name: AnsiString): TVarEntry;
var
  i: Integer;
begin
  i := FList.IndexOf(name);
  if i < 0 then
    Result := nil
  else
    Result := TVarEntry(FList.Objects[i]);
end;

function TVarTable.GetOrCreate(const name: AnsiString): TVarEntry;
begin
  Result := Find(name);
  if Result = nil then
  begin
    Result := TVarEntry.Create;
    FList.AddObject(name, Result);
  end;
end;

function TVarTable.Count: Integer;
begin
  Result := FList.Count;
end;

function TVarTable.Entry(i: Integer): TVarEntry;
begin
  Result := TVarEntry(FList.Objects[i]);
end;

end.
