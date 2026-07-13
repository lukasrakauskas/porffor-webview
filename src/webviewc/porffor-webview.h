#ifndef PORFFOR_WEBVIEW_H
#define PORFFOR_WEBVIEW_H

#ifdef __cplusplus
extern "C" {
#endif

int   porffor_webview_create(int debug);
void  porffor_webview_destroy(int wv);
void  porffor_webview_set_html(int wv, const char* html);
void  porffor_webview_eval(int wv, const char* js);
void  porffor_webview_set_title(int wv, const char* title);
void  porffor_webview_set_size(int wv, int width, int height);
void  porffor_webview_navigate(int wv, const char* url);
int   porffor_webview_poll(int wv);
void  porffor_webview_run(int wv);
void  porffor_webview_terminate(int wv);
int   porffor_webview_has_msg(int wv);
int   porffor_webview_msg_code(int wv);
int   porffor_webview_read_msg(int wv);
const char* porffor_webview_msg_arg(int wv);

#ifdef __cplusplus
}
#endif

#endif
