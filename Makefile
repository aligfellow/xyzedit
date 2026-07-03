# Thin convenience wrapper around the pixi build (see README / pixi.toml).
# Binaries land in build/: `xyzedit` is the FLTK GUI (primary); `xyzedit-x11`
# is the Linux-only X11 build.
.PHONY: all build test format clean debug

all: build

build:
	pixi run build

test: build
	pixi run test

debug:
	pixi run bash -c 'cmake -G Ninja -B build-debug -DCMAKE_BUILD_TYPE=Debug \
		-DCMAKE_CXX_FLAGS="-fsanitize=address -g" && cmake --build build-debug'

format:
	@find src tests -name '*.cpp' -o -name '*.h' | xargs clang-format -i

clean:
	@rm -rf build build-debug
