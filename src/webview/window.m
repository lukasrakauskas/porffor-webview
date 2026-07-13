#include <Cocoa/Cocoa.h>
#include <WebKit/WebKit.h>
#include <dlfcn.h>

typedef struct {
  NSWindow* window;
  WKWebView* webview;
  WKUserContentController* controller;
  bool running;
  char msgBuf[4096];
  int msgLen;
} WebviewInstance;

@interface NavDelegate : NSObject <WKNavigationDelegate>
@property (nonatomic, assign) WebviewInstance* inst;
@end

@implementation NavDelegate
- (void)webView:(WKWebView*)wv decidePolicyForNavigationAction:(WKNavigationAction*)action
  decisionHandler:(void (^)(WKNavigationActionPolicy))handler {
  NSURL* url = action.request.URL;
  if ([url.scheme isEqualToString:@"porffor"]) {
NSString* action = url.host;
if (action) {
  WebviewInstance* inst = self.inst;
  if (inst) {
    const char* utf8 = [action UTF8String];
    size_t len = strlen(utf8);
    if (len < sizeof(inst->msgBuf)) {
      memcpy(inst->msgBuf, utf8, len);
      inst->msgLen = (int)len;
      inst->msgBuf[len] = 0;
    }
  }
}
// Also decode query params into msgBuf
NSString* query = url.query;
if (query && !action) {
  WebviewInstance* inst = self.inst;
  if (inst) {
    const char* utf8 = [query UTF8String];
    size_t len = strlen(utf8);
    if (len < sizeof(inst->msgBuf)) {
      memcpy(inst->msgBuf, utf8, len);
      inst->msgLen = (int)len;
      inst->msgBuf[len] = 0;
    }
  }
}
    handler(WKNavigationActionPolicyCancel);
    return;
  }
  handler(WKNavigationActionPolicyAllow);
}
@end

@interface MsgHandler : NSObject <WKScriptMessageHandler>
@property (nonatomic, assign) WebviewInstance* inst;
@end

@implementation MsgHandler
- (void)userContentController:(WKUserContentController*)uc
  didReceiveScriptMessage:(WKScriptMessage*)msg {
  WebviewInstance* inst = self.inst;
  if (!inst) return;
  NSString* body = msg.body;
  if ([body isKindOfClass:[NSString class]]) {
    const char* utf8 = [body UTF8String];
    size_t len = strlen(utf8);
    if (len < sizeof(inst->msgBuf)) {
      memcpy(inst->msgBuf, utf8, len);
      inst->msgLen = (int)len;
      inst->msgBuf[len] = 0;
    }
  }
}
@end

long webview_create(const char* title, const char* html, int width, int height) {
  @autoreleasepool {
    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];

    WebviewInstance* inst = calloc(1, sizeof(WebviewInstance));
    inst->running = true;

    NavDelegate* navDel = [[NavDelegate alloc] init];
    navDel.inst = inst;

    MsgHandler* msgH = [[MsgHandler alloc] init];
    msgH.inst = inst;

    inst->controller = [[WKUserContentController alloc] init];
    [inst->controller addScriptMessageHandler:msgH name:@"porffor"];

    NSString* jssrc = @"window.porffor = { send: function(data) { "
      "window.webkit.messageHandlers.porffor.postMessage(data); }, "
      "navigate: function(url) { window.location = 'porffor://' + encodeURIComponent(url); } };";

    WKUserScript* script = [[WKUserScript alloc] initWithSource:jssrc
      injectionTime:WKUserScriptInjectionTimeAtDocumentEnd
      forMainFrameOnly:YES];
    [inst->controller addUserScript:script];

    WKWebViewConfiguration* config = [[WKWebViewConfiguration alloc] init];
    [config setUserContentController:inst->controller];

  NSRect contentRect = NSMakeRect(0, 0, width, height);
  inst->window = [[NSWindow alloc] initWithContentRect:contentRect
    styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
           NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable
    backing:NSBackingStoreBuffered defer:NO];
  [inst->window setTitle:[NSString stringWithUTF8String:title]];
  [inst->window center];
  [inst->window makeKeyAndOrderFront:nil];

  inst->webview = [[WKWebView alloc] initWithFrame:[inst->window contentView].bounds
    configuration:config];
  [inst->webview setAutoresizingMask:NSViewWidthSizable | NSViewHeightSizable];
    [inst->webview setNavigationDelegate:navDel];
    [inst->webview loadHTMLString:[NSString stringWithUTF8String:html]
      baseURL:[NSURL URLWithString:@"about:blank"]];
    [[inst->window contentView] addSubview:inst->webview];

    [NSApp activateIgnoringOtherApps:YES];

    return (long)inst;
  }
}

void webview_run(long ptr) {
  WebviewInstance* inst = (WebviewInstance*)ptr;
  @autoreleasepool {
    [NSApp finishLaunching];
    while (inst->running) {
      NSEvent* event = [NSApp nextEventMatchingMask:NSEventMaskAny
        untilDate:[NSDate distantFuture]
        inMode:NSDefaultRunLoopMode dequeue:YES];
      [NSApp sendEvent:event];
      [NSApp updateWindows];
    }
  }
}

int webview_poll(long ptr) {
  WebviewInstance* inst = (WebviewInstance*)ptr;
  @autoreleasepool {
    [NSApp finishLaunching];
    NSEvent* event = [NSApp nextEventMatchingMask:NSEventMaskAny
      untilDate:[NSDate dateWithTimeIntervalSinceNow:0.01]
      inMode:NSDefaultRunLoopMode dequeue:YES];
    if (event) {
      [NSApp sendEvent:event];
      [NSApp updateWindows];
    }
    return inst->running ? 1 : 0;
  }
}

void webview_destroy(long ptr) {
  WebviewInstance* inst = (WebviewInstance*)ptr;
  @autoreleasepool {
    [inst->window close];
    inst->running = false;
    free(inst);
  }
}

void webview_terminate(long ptr) {
  WebviewInstance* inst = (WebviewInstance*)ptr;
  inst->running = false;
}

void webview_navigate(long ptr, const char* url) {
  WebviewInstance* inst = (WebviewInstance*)ptr;
  @autoreleasepool {
    NSString* nsurl = [NSString stringWithUTF8String:url];
    [inst->webview loadRequest:[NSURLRequest requestWithURL:[NSURL URLWithString:nsurl]]];
  }
}

void webview_set_html(long ptr, const char* html) {
  WebviewInstance* inst = (WebviewInstance*)ptr;
  @autoreleasepool {
    [inst->webview loadHTMLString:[NSString stringWithUTF8String:html]
      baseURL:[NSURL URLWithString:@"about:blank"]];
  }
}

void webview_eval(long ptr, const char* js) {
  WebviewInstance* inst = (WebviewInstance*)ptr;
  @autoreleasepool {
    [inst->webview evaluateJavaScript:[NSString stringWithUTF8String:js]
      completionHandler:nil];
  }
}

void webview_set_title(long ptr, const char* title) {
  WebviewInstance* inst = (WebviewInstance*)ptr;
  @autoreleasepool {
    [inst->window setTitle:[NSString stringWithUTF8String:title]];
  }
}

int webview_has_msg(long ptr) {
  WebviewInstance* inst = (WebviewInstance*)ptr;
  return inst && inst->msgLen > 0 ? 1 : 0;
}

int webview_msg_code(long ptr) {
  WebviewInstance* inst = (WebviewInstance*)ptr;
  if (!inst || inst->msgLen <= 0) return 0;
  // Simple string hash: sum of bytes
  int hash = 0;
  for (int i = 0; i < inst->msgLen && i < 32; i++) {
    hash = hash * 31 + inst->msgBuf[i];
  }
  inst->msgLen = 0;
  return hash;
}
