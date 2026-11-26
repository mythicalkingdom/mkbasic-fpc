# mkbasic-fpc

A GW-BASIC compatible interpreter written in Free Pascal, built to be **embedded**: a host program (a BBS, a game server, a tool) gives each session a terminal and a file adapter, and the interpreter touches nothing else.  It is the Free Pascal port of the
JavaScript interpreter `mkbasic` / `mythical-basic`, checked against it by differential tests, and it follows GW-BASIC where the two differ.

* **Many sessions at once.**  One `TBasic` per session (a thread or a process each), each with its own terminal (`TBasicTerm`) and its own files (`TDirFiles`: one directory, never leaving it; `TMemoryFiles`; `TDenyFiles`).
* **For programs you do not control.**  Limits (statements, run time, output, string and array sizes, file sizes, program lines) and a **locked** mode in which a prepared program can only be run: no `LIST`, `LOAD`, `SAVE` or `CHAIN`, so the user can neither read nor change it.
* **GW-BASIC files.**  ASCII and tokenized `.BAS` programs (also protected ones) can be loaded; `SAVE` writes either.  Numbers are printed as GW-BASIC prints them (single and double precision, MBF `MKI$`/`CVS` and friends).
* **No hardware.**  No graphics, sound, `PEEK`/`POKE`/`INP`/`OUT`: it runs on a server, not on a PC.
* **`HOST$(command$)`**: a way for the embedding program, or any unit it uses, to give programs new abilities (see below).

## Build and test

Free Pascal 3.2.x.

```
make            # build/mkbasic (the command line interpreter) and the unit tests
make test       # unit tests and the differential tests against the JavaScript interpreter (needs node)
```

The unit `HostReg` of [mkhostreg-fpc](https://github.com/mythicalkingdom/mkhostreg-fpc) must be next to this directory (`../mkhostreg-fpc`).

## The command line interpreter

```
mkbasic                       interactive
mkbasic prog.bas              load and run a program
mkbasic -f dir prog.bas       the files of the program (OPEN, LOAD, SAVE) are in dir (default: the current directory)
mkbasic -l lines.txt [-i input.txt]   feed lines as if typed (used by the tests); INPUT reads input.txt
```

## Embedding

```pascal
uses BasicFiles, BasicTerm, Basic;

Term := TMyTerm.Create;                                  // override OutputString and GetInput; the rest has defaults
B := TBasic.Create(Term, TDirFiles.Create('/data/users/42'), True);
B.Locked := True;                                        // run only (a prepared program)
// B.Limits: MaxStatements, MaxRuntimeMs, MaxOutputChars, ...
if B.LoadProgramText(Text, False) then
  Status := B.RunLocked(-1);                             // 'end', 'stop', 'error', ...
B.RequestBreak;                                          // Ctrl-C from another thread
```

The terminal reports keys (`INKEY$`, `INPUT$`), the cursor (`POS`, `CSRLIN`, `LOCATE`) and colour; a terminal that cannot do these leaves the defaults and the interpreter works with whole lines.

## Giving programs new abilities: `HOST$`

`HOST$(command$)` asks the program the interpreter is embedded in.  The answer is text.  With `HostReg` any number of providers can add commands under their own prefix:

```pascal
Term.Hosts.Add('weather', 'the weather', 'now', @MyProvider.Handle);
```

```
10 N = VAL(HOST$("weather.now"))              : REM the number of records
20 PRINT HOST$("field 1 city"); HOST$("field 1 temp")
```

A command keeps its answer in the registry and returns the number of lines; `line`, `field`, `meta` and `=command` read it (both BASIC and Pascal strings are 255 characters long).  Without a provider `HOST$` is an error (Illegal function call).
`mk-fpc` (a BBS) uses this to let a sysop's scripts ask the BBS who is on line, what a message area holds and so on.  Details in the README of mkhostreg-fpc.

## Where things are

`CLAUDE.md` describes the source file by file, the differences from the JavaScript version and how the tests work.  `src/BasicKeywords.pas` is generated from the keyword table of the JavaScript interpreter (`HOST$` was added by hand).

## License

GPL-3.0-or-later, see [`LICENSE`](LICENSE).  Part of the Mythical Kingdom software; the BASIC it follows is Microsoft GW-BASIC.
