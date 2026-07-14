DYLIB   = build/webview.dylib
APP     = app.js
BIN     = build/porf-desktop
BUILD   = build/webviewc
TEST    = build/test_ipc

default: dylib app

dylib:
	mkdir -p build
	cmake -S src/webviewc -B $(BUILD) -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0
	cmake --build $(BUILD) --config Release
	cp $(BUILD)/libporffor-webview.dylib $(DYLIB)

app: dylib
	porf native $(APP) $(BIN)

counter: dylib
	mkdir -p examples/counter/build
	cp $(DYLIB) examples/counter/build/webview.dylib
	porf native examples/counter/app.js examples/counter/build/porf-desktop

ipc: dylib
	mkdir -p examples/ipc/build
	cp $(DYLIB) examples/ipc/build/webview.dylib
	porf native examples/ipc/app.js examples/ipc/build/ipc-test

run: app
	./$(BIN)

run-counter: counter
	cd examples/counter && ./build/porf-desktop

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
	rm -f examples/counter/build/webview.dylib
	rm -f examples/counter/build/porf-desktop
	rm -rf examples/ipc/build

.PHONY: default dylib app counter ipc run run-counter run-ipc test clean
