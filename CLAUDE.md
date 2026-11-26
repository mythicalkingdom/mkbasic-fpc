# CLAUDE.md

## Project overview

`mkbasic-fpc` is a Free Pascal (FPC 3.2.2) port of the JavaScript BASIC interpreter in `../mkbasic` (`Basic.js`), a GW-BASIC compatible interpreter meant to run many concurrent sessions arriving over sockets (telnet, wss, ssh), not a PC.

**GW-BASIC is the reference implementation, and the JavaScript interpreter is the working oracle.** Read `../mkbasic/CLAUDE.md` for the behaviour of every feature (limits, locked mode, file adapters, tokenized `.BAS` files, number formatting, error format, ...). This port keeps those semantics. Where a JavaScript quirk is clearly a bug, the port may follow GW-BASIC instead (see "Deliberate differences").

Same target environment as the JavaScript version: no hardware access (`PEEK`, `POKE`, `INP`, `OUT`, graphics, sound, ... are not implemented), file access only through a per-session **file adapter**, resource **limits** and a **locked** (run-only) mode for prewritten programs, keyboard input through the terminal object.

> **Provenance:** this port was written from reading the JavaScript source and verified by differential testing against it (below). The notes describe the code as it is.

## Build and test

```
make            # builds build/mkbasic (the command line interpreter) and the unit tests
make test       # unit tests + differential tests
```
or by hand: `fpc -Mobjfpc -Fusrc -FUbuild -obuild/mkbasic src/mkbasic.lpr`.

- `tests/numtest.pas` - number formatting, `toFixed`, `toExponential`, `String(number)`, MBF packing, checked against ~40,000 values produced by the JavaScript interpreter (`tools/gen_num_cases.js` writes `tests/*_cases.txt`).
- `tests/bintest.pas` - the tokenized-program reader/writer against the real GW-BASIC files `testing/TEST1-5.BAS` (git-ignored, copied from `../mkbasic/testing`) byte for byte, and against golden output from the JavaScript version.
- **`tools/difftest.sh` - the main regression test.** Every `tests/cases/NAME.txt` (lines typed into the interpreter) with optional `NAME.in` (answers to `INPUT`) and `NAME.files/` (files placed in the session directory) is run through the JavaScript interpreter (`tools/run_js.js`) and through `build/mkbasic -l`; the output and the files left behind must be identical. `tools/extract_cases.js` turns the `run([...])` calls of the JavaScript suite (`../mkbasic/basic.test.js`) into cases `t001...`. Run one case with `tools/difftest.sh NAME`; `DIFFLINES=40` shows more of a difference.
- Add a case with every change; if a feature differs on purpose, say so under "Deliberate differences".

## Files (`src/`)

- `BasicNum.pas` - `FmtNum` (GW number printing), exact decimal expansion of doubles (`ExactDigits`; JavaScript's `toExponential`/`toFixed` round the exact binary value, `FloatToDecimal` does not), `JsStr`/`JsToFixed`/`JsToExponential`, `DecToDouble`, single precision rounding (`FRoundS`), MBF packing (`Mki`/`Mks`/`Mkd`/`Cvi`/`Cvs`/`Cvd`). **Call `MaskFloatExceptions` once at program start**: BASIC relies on IEEE results (Infinity) instead of exceptions.
- `BasicMath.pas` - libm `pow`/`sin`/`cos`/`tan`/`atan`/`exp`/`log`/`sqrt`, which agree with JavaScript's Math functions much more often than FPC's x87 versions.
- `BasicKeywords.pas` - **generated** by `tools/gen_keywords.js` from the keyword table of `Basic.js` (GW-BASIC token numbers).
- `BasicTypes.pas` - `TToken` (a record, so nothing has to be freed; dynamic arrays inside are shared between copies, use `CloneList` before changing a token in place), `TValue` (`Kind`: number, string, separator, TAB, marker), token classification, operator precedence, the error table.
- `BasicVars.pas` - variable tables (`TVarEntry`: scalar, dense array, DEF FN body under one name).
- `BasicFiles.pas` - file adapters: `TDirFiles` (a directory, never leaving it: no `..`, drive letters or symlinks out, case-insensitive), `TMemoryFiles`, `TDenyFiles`; errors are `EBasicFS` with a Node style `Code`. File contents are binary strings.
- `BasicBinary.pas` - GW-BASIC tokenized and protected program files (`Detokenize`, `Tokenize`, `Unprotect`, `Protect`).
- `BasicTerm.pas` - `TBasicTerm`, the terminal interface: override `OutputString` and `GetInput` (blocking); everything else has defaults (keys, printer, `Idle`, `PollBreak`).
- `BasicConsole.pas` - `TConsoleTerm` (stdin/stdout) and `TCaptureTerm` (collects output, for tests).
- `Basic.pas` - `TBasic`, the interpreter. The class body is generated: the method implementations live in include files and `tools/gen_decl.py` collects their one-line signatures into `basic_decl.inc`. **After adding or changing a method signature run `python3 tools/gen_decl.py`.** Keep every method signature on one line.
  - `basic_core.inc` errors, limits, clock, output, random numbers
  - `basic_num.inc` static expression types (`TypeExpression`), `Arith`, `ValOf`, `ListNumber`
  - `basic_lex.inc` tokenizer, `ParseLine`, `ParseExpression` (shunting yard to RPN)
  - `basic_eval.inc` expression evaluator, variables, arrays, user functions
  - `basic_run.inc` program store, run loop, control flow, DATA/READ, LIST, RENUM, direct mode, `OneInputLine`
  - `basic_stmt.inc` `ProcessStatement` and the statements, `PRINT`, `PRINT USING`, `INPUT`
  - `basic_file.inc` files, printer, keyboard, program files (`LoadProgramText`, `SAVE`, `CHAIN`, ...)
- `mkbasic.lpr` - command line program: interactive, `mkbasic file.bas`, `-f dir`, `-l lines.txt [-i input.txt]` (used by the tests).

## Architecture notes (differences from the JavaScript structure)

- **Everything is synchronous.** `async`/`await` is gone: `GetInput` and `GetKey` block. The embedder runs one `TBasic` per thread (or process) and gives it its own terminal and file adapter. `TBasicTerm.Idle` is called every 100 lines (and while `INKEY$` polls) so a host can service sockets there, `TBasicTerm.PollBreak` lets it report Ctrl-C, and `RequestBreak` may be called from another thread.
- JavaScript exceptions became Pascal exceptions: a Pascal exception inside `Running` / `OneInputLine` shows the user `Internal error` (error 51) and calls `OnInternalError`.
- Program lines are `TProgramLine` records (`stmts[0]` holds the line number token, `stmts[1..]` the statements, exactly like the JavaScript arrays); the program is a sorted dynamic array. `FStatementIdx` is 1 based as in JavaScript.
- The data model, numbers, errors, RENUM, control flow, direct mode, files, limits and locked mode work as described in `../mkbasic/CLAUDE.md`; the method names are the JavaScript names in Pascal case (`runCurrentLine` is `RunCurrentLine`, ...).
- Block-structured Pascal gotchas that bit during the port: Pascal is case-insensitive, so a local called `high`, `numV` or `name` hides `High()`, `NumV()`... Keep parameter names away from the standard functions. Never slice a file with `s.index(...)` of text that also occurs in a declaration.

## Deliberate differences from the JavaScript version

- **`HOST$(command$)`** (the default `HostCall` asks `Hosts`, the registry of host commands of `../mkhostreg-fpc`: `Term.Hosts.Add('prefix', 'description', 'commands', @Handler)`; the unit is found with `-Fu../mkhostreg-fpc/src`, see the Makefile) (own token `$FFA7`, like `INPUT$` and `QUIT`; `BasicKeywords.pas` has it by hand, the generator does not know it): a question to the program the interpreter is embedded in, answered by `TBasicTerm.HostCall(cmd, err)`; a non-empty `err` is a BASIC error "Illegal function call" with that text. The default terminal has no host, so `HOST$` is an error there. Added for mk's scripts (`../mk-fpc/MHOST-PLAN.md`); there is no JavaScript counterpart, so no differential case: it is tested from mk (`tests/hosttest.py`).

- Only the GW-BASIC tokenizer (`"words"` mode) is ported; the `prefix` (OSI style) tokenizer mode is not.
- Arrays are stored densely and are limited to 20 million elements (`Out of memory`); the JavaScript version stores sparse arrays.
- A comparison of a string with a number is `Type mismatch` (GW-BASIC); JavaScript compared mixed types with its own rules.
- A call of a `DEF FN` function that was never defined is `Undefined user function` (error 18); the JavaScript version gave an undefined value.
- `STRING$(n, c)` with a character code above 255 is `Illegal function call`.
- `DIM A` without parentheses and a `DIM` with an unexpected token report `Syntax error in DIM statement`.
- `OCT$` rounds its argument like `HEX$` does.

## Not ported yet / candidates

- A telnet / socket front end that gives each connection its own thread, terminal and file adapter.
- `worker_threads` style isolation is not needed: run each session in a thread or process.
- The `tokenizer` option (`prefix` mode), `localStorage`-style hosting extras.
