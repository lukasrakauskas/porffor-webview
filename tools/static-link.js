#!/usr/bin/env node
/* static-link.js <infile.c> [outfile.c]
 *
 * Rewrites Porffor-generated C so FFI symbols are resolved by the linker
 * instead of dlopen()/dlsym() at runtime -- enabling a single self-contained
 * binary with the C wrapper + webview core statically linked in.
 *
 * `Porffor.dlopen(path, { name: {...} })` compiles to:
 *     void* _dl = dlopen("<path>", RTLD_LAZY);
 *     *(void**)(&name) = dlsym(_dl, "name");
 * and declares each ffi name as a WRITABLE function-pointer variable:
 *     i32 (*name)(i32 l0);
 * That model breaks under static linking: the real `name` (a function in
 * read-only __TEXT) wins the symbol, so the dlsym assignment writes to __TEXT
 * and SIGBUSes. We instead turn each pointer decl into an `extern` function
 * decl and drop the dlopen/dlsym block. `(*name)(args)` still calls the
 * function whether `name` is a pointer or a function designator, so every
 * call site in the generated C is untouched.
 *
 * Run after `porf c`; pipe the result to `cc` with the static archives.
 */
"use strict";
const fs = require("fs");

const transform = (c) =>
  c
    // drop the dlopen handle line (any path)
    .replace(/^\s*void\* _dl = dlopen\([^;]*;\s*$/gm, "")
    // drop every dlsym assignment line
    .replace(/^\s*\*\(void\*\*\)\(&[A-Za-z_0-9]+\)\s*=\s*dlsym\([^;]*;\s*$/gm, "")
    // function-pointer decl -> extern function decl:
    //   RET (*porffor_webview_xxx)(params);  ->  extern RET porffor_webview_xxx(params);
    .replace(/^([A-Za-z0-9_ ]+?) \(\*(porffor_webview_\w+)\)\(([^)]*)\);/gm, "extern $1 $2($3);");

const [infile, outfile] = process.argv.slice(2);

if (infile === "--self-test") {
  const assert = require("node:assert");
  const src = [
    '#include <dlfcn.h>',
    'i32 (*porffor_webview_create)(i32 l0);',
    'void (*porffor_webview_destroy)(i32 l0);',
    'i32 (*porffor_webview_set_html)(i32 l0, void* l1);',
    '  void* _dl = dlopen("./build/webview.dylib", RTLD_LAZY);',
    '  *(void**)(&porffor_webview_create) = dlsym(_dl, "porffor_webview_create");',
    '  *(void**)(&porffor_webview_destroy) = dlsym(_dl, "porffor_webview_destroy");',
    '  jjreturn = (f64)((*porffor_webview_create)((i32)(_get0)));',
  ].join("\n");
  const out = transform(src);
  assert.ok(!out.includes("dlopen"), "dlopen line must be dropped");
  assert.ok(!out.includes("dlsym"), "dlsym lines must be dropped");
  assert.ok(/extern i32 porffor_webview_create\(i32 l0\);/.test(out), "create -> extern");
  assert.ok(/extern void porffor_webview_destroy\(i32 l0\);/.test(out), "destroy -> extern");
  assert.ok(/extern i32 porffor_webview_set_html\(i32 l0, void\* l1\);/.test(out), "set_html -> extern");
  // call site untouched: (*name)(args) is valid for a function designator too
  assert.ok(out.includes("(*porffor_webview_create)((i32)(_get0))"), "call site untouched");
  console.log("static-link self-test OK");
  process.exit(0);
}

if (!infile) {
  console.error("usage: static-link.js <infile.c> [outfile.c]   (or --self-test)");
  process.exit(2);
}

const c = transform(fs.readFileSync(infile, "utf8"));
fs.writeFileSync(outfile ?? infile, c);
if (process.env.PD_VERBOSE) {
  const n = (c.match(/^extern .*porffor_webview_/gm) || []).length;
  console.error(`static-link: extern-ified ${n} ffi symbol(s), dropped dlopen/dlsym`);
}
