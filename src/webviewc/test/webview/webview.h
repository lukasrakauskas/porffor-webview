/* Minimal stub of webview/webview's C API for the headless unit test
   (src/webviewc/test/test_ipc.c). The real header is fetched by CMake at
   build time; this stub lets the test compile and link WITHOUT a display,
   webview/webview, WebKit, or Cocoa/gtk -- the test never drives a real
   webview, it calls the IPC logic (hash_first_string, on_ipc, the consumer
   API) directly. The platform-dependent event-loop functions (poll/run/...)
   are dead-stripped at link time, so no platform frameworks are needed.
   Signatures match webview/webview v0.12.0. */
#ifndef WEBVIEW_WEBVIEW_H
#define WEBVIEW_WEBVIEW_H

#ifdef __cplusplus
extern "C" {
#endif

typedef void* webview_t;

#define WEBVIEW_HINT_NONE 0

webview_t webview_create(int debug, void* reserved);
void webview_destroy(webview_t w);
void webview_set_html(webview_t w, const char* html);
void webview_eval(webview_t w, const char* js);
void webview_set_title(webview_t w, const char* title);
void webview_set_size(webview_t w, int width, int height, int hints);
void webview_navigate(webview_t w, const char* url);
void webview_bind(webview_t w, const char* name,
                  void (*fn)(const char* id, const char* req, void* arg),
                  void* arg);
void webview_return(webview_t w, const char* id, int status, const char* result);

#ifdef __cplusplus
}
#endif

#endif
