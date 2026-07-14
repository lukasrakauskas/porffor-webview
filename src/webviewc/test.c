#include "porffor-webview.h"
#include <stdio.h>
#include <unistd.h>

#ifdef _WIN32
#include <windows.h>
int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrevInst, LPSTR lpCmdLine, int nCmdShow) {
  (void)hInst; (void)hPrevInst; (void)lpCmdLine; (void)nCmdShow;
#else
int main(void) {
#endif
  int wv = porffor_webview_create(1);
  if (!wv) { fprintf(stderr, "Failed to create webview\n"); return 1; }

  porffor_webview_set_title(wv, "Porffor Desktop Test");
  porffor_webview_set_size(wv, 640, 480);

  porffor_webview_set_html(wv,
    "<html><body><h1>Hello from Porffor Desktop!</h1>"
    "<p>Testing webview/webview via CMake FetchContent</p>"
    "<script>"
    "setTimeout(function() {"
    "  document.body.innerHTML += '<p>IPC works!</p>';"
    "  window.__porffor('test', 'hello from JS');"
    "}, 1000);"
    "</script></body></html>");

  printf("Running webview for 3 seconds...\n");
  for (int i = 0; i < 300; i++) {
    porffor_webview_poll(wv);
    if (porffor_webview_has_msg(wv)) {
      printf("MSG: code=%d arg=%s\n",
        porffor_webview_msg_code(wv),
        porffor_webview_msg_arg(wv));
      porffor_webview_read_msg(wv);
    }
    usleep(10000);
  }

  porffor_webview_destroy(wv);
  printf("Done.\n");
  return 0;
}
