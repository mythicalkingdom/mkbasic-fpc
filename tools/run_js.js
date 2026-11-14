// Runs a lines file through the JavaScript interpreter (the reference) like mkbasic -l does.
//   node tools/run_js.js lines.txt [input.txt] [dir]
const fs = require("fs");
const path = require("path");
const {Basic} = require("../../mkbasic/Basic");
const files = require("../../mkbasic/basicFiles");
const linesFile = process.argv[2], inputFile = process.argv[3], dir = process.argv[4] || process.cwd();
let inputs = (inputFile && fs.existsSync(inputFile)) ? fs.readFileSync(inputFile, "latin1").split(/\r?\n/) : [];
if (inputs.length && inputs[inputs.length - 1] === "") inputs.pop();
let out = "";
let x = 1, y = 1;
const term = {
  outputString: async function(s) { out += s; for (const ch of s) { if (ch === "\r") x = 1; else if (ch === "\n") y++; else if (ch === "\b") x = Math.max(1, x - 1); else { x++; if (x > 80) { x = 1; y++; } } } },
  outputChar: async function(c) { return term.outputString(c); },
  getXY: function() { return {x: x, y: y}; },
  getInput: async function() { return inputs.length ? inputs.shift() : ""; },
  setColor: function() {}, clearScreen: async function() { await term.outputString("\r\n".repeat(24)); x = 1; y = 1; }, gotoXY: function(a, b) { x = a; y = b; }, endSession: function() {}
};
(async function() {
  const b = new Basic(term, {files: files.createNodeFiles(dir)});
  const lines = fs.readFileSync(linesFile, "latin1").split(/\r?\n/);
  if (lines.length && lines[lines.length - 1] === "") lines.pop();
  for (const l of lines) await b.oneInputLine(l);
  await b.closeAllFiles();
  process.stdout.write(Buffer.from(out, "latin1"));
})();
