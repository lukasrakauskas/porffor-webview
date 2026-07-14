// Interactive counter using the porffor-desktop library.
// Compare this to the old version: no hash loop, no magic 31 / 1e9+7, no
// charCodeAt -- just pd_hash('action') and a plain if/else. The hashing is
// fully hidden behind pd_hash.

var HTML = "<!DOCTYPE html><html><head><meta charset='utf-8'><style>*{margin:0;padding:0;box-sizing:border-box}body{font-family:-apple-system,system-ui,sans-serif;background:#0f0f23;color:#ccc;display:flex;justify-content:center;align-items:center;min-height:100vh}.card{background:#1a1a3e;border-radius:16px;padding:48px;text-align:center}h1{color:#e94560;font-size:64px;margin-bottom:8px}p{color:#8899b0;margin-bottom:24px}.btn{background:#2a2a5e;color:#fff;border:none;padding:12px 24px;border-radius:8px;font-size:16px;cursor:pointer}.btn:hover{background:#3a3a7e}.primary{background:#e94560}.primary:hover{background:#d63850}</style></head><body><div class=card><h1 id=c>0</h1><p>Counter</p><button class=btn onclick=\"window.__porffor('decrement')\">-</button> <button class='btn primary' onclick=\"window.__porffor('increment')\">+</button></div></body></html>";

var INC = pd_hash("increment");
var DEC = pd_hash("decrement");

var wv = pd_create(1);
pd_set_size(wv, 400, 400);
pd_set_html(wv, HTML);

var alive = pd_poll(wv);
while (alive) {
  while (pd_has_msg(wv)) {
    var code = pd_read_msg(wv);
    if (code === INC) {
      pd_eval(wv, "window._c=(window._c||0)+1;document.getElementById('c').textContent=window._c");
    } else if (code === DEC) {
      pd_eval(wv, "window._c=(window._c||0)-1;document.getElementById('c').textContent=window._c");
    }
  }
  alive = pd_poll(wv);
}

pd_destroy(wv);
