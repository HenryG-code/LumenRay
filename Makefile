# Command interface. Stubs fail until implemented, and run inside WSL2 or Ubuntu.
# LumenRay has no external services, so the lab and backup commands of the other projects do not apply.
.PHONY: help build test render bench lint

help:
	@echo "  build    Configure and build with CMake presets (CUDA backend only if a toolkit is found)"
	@echo "  test     Unit tests, reference image comparisons and sanitizer builds"
	@echo "  render   Render the demo scenes into out/"
	@echo "  bench    Measure samples per second per scene and save results to docs/benchmarks/"
	@echo "  lint     Run clang-format --dry-run and clang-tidy"

build:
	@echo "build is not implemented yet" >&2; exit 1

test:
	@echo "test is not implemented yet" >&2; exit 1

render:
	@echo "render is not implemented yet" >&2; exit 1

bench:
	@echo "bench is not implemented yet" >&2; exit 1

lint:
	@echo "lint is not implemented yet" >&2; exit 1
