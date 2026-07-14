#ifndef PORFFOR_WEBVIEW_H
#define PORFFOR_WEBVIEW_H

#ifdef __cplusplus
extern "C" {
#endif

/* Window lifecycle */
int   porffor_webview_create(int debug);        /* returns 1-based handle, 0 on error */
void  porffor_webview_destroy(int wv);
int   porffor_webview_poll(int wv);             /* 0 if terminated */
void  porffor_webview_run(int wv);              /* blocking event loop */
void  porffor_webview_terminate(int wv);

/* Window properties */
void  porffor_webview_set_html(int wv, const char* html);
void  porffor_webview_eval(int wv, const char* js);
void  porffor_webview_set_title(int wv, const char* title);
void  porffor_webview_set_size(int wv, int width, int height);
void  porffor_webview_navigate(int wv, const char* url);

/* IPC: JS calls window.__porffor('action', ...args). Consumer polls on the
   same thread that pumps events:
     while (has_msg) { code = msg_code; arg = msg_arg; ...; read_msg; } */
int         porffor_webview_has_msg(int wv);      /* queue non-empty? */
int         porffor_webview_msg_code(int wv);     /* peek action hash (no consume) */
const char* porffor_webview_msg_arg(int wv);      /* peek raw JSON (no consume) */
int         porffor_webview_read_msg(int wv);     /* consume, return action hash */
int         porffor_webview_msg_dropped(int wv);  /* dropped count since last call */

#ifdef __cplusplus
}
#endif

#endif
