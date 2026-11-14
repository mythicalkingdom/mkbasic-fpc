// Golden output of the JS binary reader/writer for the real GW-BASIC files in testing/
const fs = require("fs");
const bin = require("../../mkbasic/basicBinary");
const src = fs.readFileSync(__dirname + "/../../mkbasic/Basic.js", "utf8");
const m = /const basicKeywords = \[([\s\S]*?)\n\];/.exec(src);
const keywords = new Function("return [" + m[1] + "];")();
for (let n = 1; n <= 5; n++) {
  let data = fs.readFileSync(__dirname + "/../testing/TEST" + n + ".BAS").toString("latin1");
  if (bin.isProtectedProgram(data)) data = bin.unprotect(data);
  const text = bin.detokenize(data, keywords);
  fs.writeFileSync(__dirname + "/../tests/golden/TEST" + n + ".txt", text, "latin1");
  const lines = text.split("\r\n").filter(Boolean).map(function(l) { const mm = /^(\d+) ?([\s\S]*)$/.exec(l); return {number: Number(mm[1]), text: mm[2]}; });
  const back = bin.tokenize(lines, keywords, {base: 0x126e});
  fs.writeFileSync(__dirname + "/../tests/golden/TEST" + n + ".tok", back, "latin1");
  console.log("TEST" + n, text.split("\r\n").length - 1, "lines", back === data ? "round trip identical" : "round trip DIFFERS");
}
