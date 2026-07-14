// Minimal porffor-desktop app using the library: a window with HTML content.
// Run: make run   (bundles lib/porffor-desktop.js + this file)

var HTML = "<!DOCTYPE html><html><head><meta charset='utf-8'><style>*{margin:0;padding:0;box-sizing:border-box}body{font-family:-apple-system,system-ui,sans-serif;background:#0f0f23;color:#ccc;display:flex;justify-content:center;align-items:center;min-height:100vh}.card{background:#1a1a3e;border-radius:16px;padding:40px;text-align:center;max-width:500px}h1{color:#e94560;font-size:28px;margin-bottom:12px}p{color:#8899b0}</style></head><body><div class=card><h1>It works!</h1><p>Porffor-compiled native binary with system WebView.</p></div></body></html>";

var wv = pd_create(0);
pd_set_title(wv, "Porffor Desktop");
pd_set_size(wv, 720, 520);
pd_set_html(wv, HTML);
pd_run(wv);
pd_destroy(wv);
