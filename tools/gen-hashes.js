#!/usr/bin/env node
/* gen-hashes.js <infile> <outfile>
 *
 * Build-time preprocessor that expands pd_hash("name") / pd_hash('name') calls
 * into numeric literals, computed here in Node (reliable) with the SAME
 * algorithm as the C side (poly-31 / mod 1e9+7 over the full name). This hides
 * the hash from the app author and sidesteps a Porffor native-AOT codegen bug
 * where a hash FUNCTION returns the wrong value when compiled alongside the
 * dlopen/wrappers (the inline value is fine; the function form is not).
 *
 *   var INC = pd_hash("increment");   ->   var INC = 169045878;
 *
 * pd_hash must be called with a STRING LITERAL (action names are static). The
 * Makefile runs this on the bundled lib+app before `porf native`.
 */
"use strict";
const fs = require("fs");

const P = 1000000007;
function hashName(s) {
  let h = 0;
  for (let i = 0; i < s.length; i++) h = (h * 31 + s.charCodeAt(i)) % P;
  return h;
}

const [infile, outfile] = process.argv.slice(2);
if (!infile || !outfile) {
  console.error("usage: gen-hashes.js <infile> <outfile>");
  process.exit(2);
}

let src = fs.readFileSync(infile, "utf8");
let count = 0;
src = src.replace(/pd_hash\(\s*(['"])([^'"]+)\1\s*\)/g, (_m, _q, name) => {
  count++;
  return String(hashName(name));
});
fs.writeFileSync(outfile, src);
if (process.env.PD_VERBOSE) console.error(`gen-hashes: expanded ${count} pd_hash call(s)`);
