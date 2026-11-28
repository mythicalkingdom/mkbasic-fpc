{ SPDX-License-Identifier: GPL-3.0-or-later }
unit BasicMath;
{ The C library's math functions.  JavaScript's Math functions and the C library agree to the last
  bit much more often than Free Pascal's x87 based ones, and BASIC prints 16 digits for doubles. }

{$mode objfpc}{$H+}

interface

function CPow(x, y: Double): Double;
function CSin(x: Double): Double;
function CCos(x: Double): Double;
function CTan(x: Double): Double;
function CAtan(x: Double): Double;
function CExp(x: Double): Double;
function CLog(x: Double): Double;
function CSqrt(x: Double): Double;

implementation

{$IFDEF UNIX}
{$linklib m}
function pow(x, y: Double): Double; cdecl; external 'm' name 'pow';
function sin(x: Double): Double; cdecl; external 'm' name 'sin';
function cos(x: Double): Double; cdecl; external 'm' name 'cos';
function tan(x: Double): Double; cdecl; external 'm' name 'tan';
function atan(x: Double): Double; cdecl; external 'm' name 'atan';
function exp(x: Double): Double; cdecl; external 'm' name 'exp';
function log(x: Double): Double; cdecl; external 'm' name 'log';
function sqrt(x: Double): Double; cdecl; external 'm' name 'sqrt';

function CPow(x, y: Double): Double; begin Result := pow(x, y); end;
function CSin(x: Double): Double; begin Result := sin(x); end;
function CCos(x: Double): Double; begin Result := cos(x); end;
function CTan(x: Double): Double; begin Result := tan(x); end;
function CAtan(x: Double): Double; begin Result := atan(x); end;
function CExp(x: Double): Double; begin Result := exp(x); end;
function CLog(x: Double): Double; begin Result := log(x); end;
function CSqrt(x: Double): Double; begin Result := sqrt(x); end;
{$ELSE}
uses Math;
function CPow(x, y: Double): Double; begin Result := Power(x, y); end;
function CSin(x: Double): Double; begin Result := Sin(x); end;
function CCos(x: Double): Double; begin Result := Cos(x); end;
function CTan(x: Double): Double; begin Result := Tan(x); end;
function CAtan(x: Double): Double; begin Result := ArcTan(x); end;
function CExp(x: Double): Double; begin Result := Exp(x); end;
function CLog(x: Double): Double; begin Result := Ln(x); end;
function CSqrt(x: Double): Double; begin Result := Sqrt(x); end;
{$ENDIF}

end.
