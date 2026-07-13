DYLIB   = build/webview.dylib
APP     = app.js
BIN     = build/porf-desktop
BUILD   = build/webviewc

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

run: app
	./$(BIN)

run-counter: counter
	cd examples/counter && ./build/porf-desktop

clean:
	rm -rf build
	rm -f examples/counter/build/webview.dylib
	rm -f examples/counter/build/porf-desktop

.PHONY: default dylib app counter run run-counter clean
