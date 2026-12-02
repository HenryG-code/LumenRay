# Command interface: short names for the CMake commands. Run inside WSL2 or Ubuntu.
# LumenRay has no external services, so the lab and backup commands of the other projects do not apply.
.PHONY: help build release test asan render bench lint format format-check tidy clean

# Our own sources only. The prototypes are throwaway code and are not held to these rules.
SOURCES := $(shell find src tests -name '*.cpp' -o -name '*.hpp')

help:
	@echo "  build         Debug build in build/debug"
	@echo "  release       Optimised build in build/release"
	@echo "  test          Debug build, then run every test"
	@echo "  asan          Build and test with address and undefined-behaviour sanitizers"
	@echo "  lint          format-check, then clang-tidy"
	@echo "  format        Rewrite sources to the .clang-format style"
	@echo "  clean         Delete build/"
	@echo "  render, bench Not implemented yet (slices 2 and 7)"

build:
	cmake --preset debug
	cmake --build --preset debug

release:
	cmake --preset release
	cmake --build --preset release

test: build
	ctest --preset debug

asan:
	cmake --preset asan
	cmake --build --preset asan
	ctest --preset asan

lint: format-check tidy

format:
	clang-format -i $(SOURCES)

format-check:
	clang-format --dry-run --Werror $(SOURCES)

# Needs build/debug/compile_commands.json, so configure first.
tidy:
	@test -f build/debug/compile_commands.json || cmake --preset debug
	clang-tidy -p build/debug --quiet $(filter %.cpp,$(SOURCES))

clean:
	rm -rf build

render:
	@echo "render is not implemented yet (slice 2)" >&2; exit 1

bench:
	@echo "bench is not implemented yet (slice 7)" >&2; exit 1
