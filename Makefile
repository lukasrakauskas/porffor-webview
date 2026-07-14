DYLIB   = build/webview.dylib
LIB     = lib/porffor-desktop.js
APP     = app.js
BIN     = build/porf-desktop
BUILD   = build/webviewc
TEST    = build/test_ipc
# Static-link artifacts for single-binary builds (webview core + C wrapper
# linked into the app instead of dlopen'd at runtime). Produced by `dylib`.
STATIC_OBJ = build/porffor-webview.o
WEBVIEW_A  = build/libwebview.a

# Bundle the library ahead of an app, expand pd_hash() macros to literals,
# then compile. Porffor AOT compiles one flat file (no module system), so
# lib + app share one scope: the app calls the pd_* functions defined in
# lib/porffor-desktop.js. gen-hashes.js precomputes pd_hash("name") calls so
# the app author never writes the hash algorithm (see docs/library.md).
define bundle
	mkdir -p $(dir $(2))
	cat $(LIB) $(1) > $(2).pre
	node tools/gen-hashes.js $(2).pre $(2)
	rm -f $(2).pre
	porf native $(2) $(3)
endef

# Like `bundle`, but links a SINGLE self-contained binary: porf c -> C source,
# static-link.js rewrites the FFI from dlopen()/dlsym() to link-time `extern`
# (so the C wrapper + webview core are linked in, not loaded at runtime),
# then cc links the static archives + system frameworks. macOS-only for now.
# ponytail: Linux/Win final-link needs the platform's webkit2gtk / WebView2
# flags instead of the Cocoa/WebKit frameworks below.
define bundle-static
	mkdir -p $(dir $(2))
	cat $(LIB) $(1) > $(2).pre
	node tools/gen-hashes.js $(2).pre $(2)
	rm -f $(2).pre
	porf c $(2) $(2).c
	node tools/static-link.js $(2).c
	cc $(2).c $(STATIC_OBJ) -Wl,-force_load,$(WEBVIEW_A) \
		-framework Cocoa -framework WebKit -framework Foundation \
		-lc++ -lm -fno-exceptions -ffunction-sections -fdata-sections -O3 \
		-o $(3)
	rm -f $(2) $(2).c
endef

default: dylib app

dylib:
	mkdir -p build
	cmake -S src/webviewc -B $(BUILD) -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0
	cmake --build $(BUILD) --config Release
	cp $(BUILD)/libporffor-webview.dylib $(DYLIB)
	cp $(BUILD)/CMakeFiles/porffor-webview.dir/porffor-webview.c.o $(STATIC_OBJ)
	cp $(BUILD)/_deps/webview-build/core/libwebview.a $(WEBVIEW_A)

app: dylib
	$(call bundle,$(APP),build/app.bundled.js,$(BIN))

counter: dylib
	mkdir -p examples/counter/build
	$(call bundle-static,examples/counter/app.js,examples/counter/build/app.bundled.js,examples/counter/build/porf-desktop)
	# Wrap the single binary in a .app bundle so Finder launches it via
	# LaunchServices (a bare CLI tool double-clicked in Finder opens Terminal;
	# an APPL bundle opens directly). The binary is self-contained (statically
	# linked, no dylib lookup), so it runs from any cwd -- including the bundle.
	rm -rf examples/counter/build/counter.app
	mkdir -p examples/counter/build/counter.app/Contents/MacOS
	cp examples/counter/build/porf-desktop examples/counter/build/counter.app/Contents/MacOS/porf-desktop
	cp examples/counter/Info.plist examples/counter/build/counter.app/Contents/Info.plist

lib-demo: dylib
	mkdir -p examples/lib-demo/build
	cp $(DYLIB) examples/lib-demo/build/webview.dylib
	$(call bundle,examples/lib-demo/app.js,examples/lib-demo/build/app.bundled.js,examples/lib-demo/build/lib-demo)

# examples/ipc tests the RAW C API directly (no library) -- a regression test
# for the C layer, kept separate from the library examples.
ipc: dylib
	mkdir -p examples/ipc/build
	cp $(DYLIB) examples/ipc/build/webview.dylib
	porf native examples/ipc/app.js examples/ipc/build/ipc-test

run: app
	./$(BIN)

run-counter: counter
	open examples/counter/build/counter.app

run-lib-demo: lib-demo
	cd examples/lib-demo && ./build/lib-demo

run-ipc: ipc
	cd examples/ipc && ./build/ipc-test

# Headless unit test for the IPC logic (hash, ring buffer, peek/consume,
# drop policy, wraparound). No webview/display/frameworks needed: the platform
# event-loop functions are dead-stripped. Linux: drop `-x objective-c` and use
# `-Wl,--gc-sections` instead of `-Wl,-dead_strip`.
test: $(TEST)
	./$(TEST)

$(TEST): src/webviewc/test/test_ipc.c src/webviewc/porffor-webview.c src/webviewc/porffor-webview.h src/webviewc/test/webview/webview.h
	mkdir -p build
	cc -x objective-c -Isrc/webviewc/test -Isrc/webviewc \
		-ffunction-sections -fdata-sections -Wl,-dead_strip \
		-Wall -Wextra -O2 src/webviewc/test/test_ipc.c -o $(TEST)

clean:
	rm -rf build
	rm -rf examples/counter/build
	rm -rf examples/lib-demo/build
	rm -rf examples/ipc/build

.PHONY: default dylib app counter lib-demo ipc run run-counter run-lib-demo run-ipc test clean
