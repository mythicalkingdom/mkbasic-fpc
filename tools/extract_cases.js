// Turns the run([...]) calls of the JavaScript regression suite into differential test cases
// (only calls without options: default session, no pre-loaded files).
const fs = require("fs");
const src = fs.readFileSync(__dirname + "/../../mkbasic/basic.test.js", "utf8");
const outDir = __dirname + "/../tests/cases/";
let n = 0, skipped = 0;
const re = /\brun\(\s*\[/g;
let m;
while ((m = re.exec(src))) {
  let i = m.index + m[0].length - 1;   // at "["
  let depth = 0, j = i, inStr = null;
  for (; j < src.length; j++) {
    const c = src[j];
    if (inStr) { if (c === "\\") j++; else if (c === inStr) inStr = null; continue; }
    if (c === "\"" || c === "'" || c === "`") { inStr = c; continue; }
    if (c === "[") depth++;
    if (c === "]") { depth--; if (depth === 0) break; }
  }
  const arrText = src.substring(i, j + 1);
  let k = j + 1;
  while (/\s/.test(src[k])) k++;
  if (src[k] !== ")") { skipped++; continue; }   // has options
  let lines;
  try { lines = new Function("return " + arrText)(); } catch (e) { skipped++; continue; }
  if (!Array.isArray(lines) || lines.some(function(l) { return typeof l != "string"; })) { skipped++; continue; }
  n++;
  const name = "t" + String(n).padStart(3, "0");
  fs.writeFileSync(outDir + name + ".txt", lines.join("\n") + "\n", "latin1");
}
console.log(n, "cases written,", skipped, "skipped");
