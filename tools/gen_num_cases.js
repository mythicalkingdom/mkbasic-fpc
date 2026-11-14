// Writes number formatting cases from the JS interpreter (the reference) for tests/numtest.pas:
//   <16 hex digits of the double> <0|1 dbl> <fmtNum text>
const fs = require("fs");
const src = fs.readFileSync(__dirname + "/../../mkbasic/Basic.js", "utf8").split("\n");
const grab = src.slice(281, 346).join("\n");   // SINGLE_MAX .. fmtNum
const f = new Function(grab + "; return {fmtNum, singleOrDouble, SINGLE_MAX};")();
const mks = require("../../mkbasic/basicFiles");
function bits(v) { const b = Buffer.alloc(8); b.writeDoubleBE(v); return b.toString("hex"); }
const out = [];
let seed = 12345;
function rnd() { seed = (seed * 1103515245 + 12345) & 0x7fffffff; return seed / 0x7fffffff; }
const vals = [0.1, 1/3, 123456.789, 1e22, 0.125, 2.5e-9, 9999999.5, 1e7, 1e16, 0.01, 0.001, 3.14159265358979, 100, 1e-5, 32767, 65536, 1234567.8, 0.5, 1e15, 123456789012345678];
for (let i = 0; i < 3000; i++) {
  const m = rnd() * 10, e = Math.floor(rnd() * 44) - 20;
  vals.push(m * Math.pow(10, e));
  vals.push(Math.round(rnd() * 1e7) / Math.pow(10, Math.floor(rnd() * 9)));
  vals.push(Math.fround(m * Math.pow(10, e % 30)));
}
vals.forEach(function(v0) {
  [v0, -v0].forEach(function(v) {
    [false, true].forEach(function(d) {
      out.push(bits(v) + " " + (d ? 1 : 0) + " " + f.fmtNum(v, d));
    });
  });
});
// mks / mkd / singleOrDouble
const mk = [];
vals.slice(0, 600).forEach(function(v) {
  const s = mks.mks(Math.fround(v)), d = mks.mkd(v);
  mk.push(bits(v) + " " + (s === null ? "null" : Buffer.from(s, "latin1").toString("hex")) + " " +
    (d === null ? "null" : Buffer.from(d, "latin1").toString("hex")) + " " + bits(f.singleOrDouble(v)));
});
const js = [];
vals.slice(0, 700).forEach(function(v) {
  const a = Math.abs(v);
  if (a < 1e21) js.push(bits(a) + " F " + (Math.abs(Math.round(v * 1000)) % 7) + " " + a.toFixed(Math.abs(Math.round(v * 1000)) % 7));
  js.push(bits(v) + " E " + (Math.abs(Math.round(v * 1000)) % 8) + " " + v.toExponential(Math.abs(Math.round(v * 1000)) % 8));
  js.push(bits(v) + " S 0 " + String(v));
});
fs.writeFileSync(__dirname + "/../tests/js_cases.txt", js.join("\n") + "\n");
fs.writeFileSync(__dirname + "/../tests/num_cases.txt", out.join("\n") + "\n");
fs.writeFileSync(__dirname + "/../tests/mbf_cases.txt", mk.join("\n") + "\n");
console.log(out.length, "format cases,", mk.length, "mbf cases");
