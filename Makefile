.PHONY: all test format clean debug run install

all: build link

build:
	@mkdir -p build && cd build && cmake .. -DCMAKE_BUILD_TYPE=Release \
		2>&1 | grep -E "^--|RDKit|FLTK|Build files" && \
		make -j$$(nproc) xyzedit && \
		(make -j$$(nproc) xyzedit-gui || echo "  Warning: xyzedit-gui build failed (missing FLTK deps?)")

link: build
	@ln -sf build/xyzedit xyzedit 2>/dev/null || true
	@test -f build/xyzedit-gui && ln -sf build/xyzedit-gui xyzedit-gui || true
	@echo "Build complete: ./xyzedit"
	@test -f build/xyzedit-gui && echo "  GUI: ./xyzedit-gui" || true

test: build
	@cd build && ctest --output-on-failure

format:
	@find src tests -name '*.cpp' -o -name '*.h' | xargs clang-format -i

debug:
	@mkdir -p build-debug && cd build-debug && \
		cmake .. -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_FLAGS="-fsanitize=address -g" && \
		make -j$$(nproc)

clean:
	@rm -rf build build-debug xyzedit xyzedit-gui
