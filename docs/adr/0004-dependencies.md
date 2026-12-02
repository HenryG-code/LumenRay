# 0004: Dependencies through CMake FetchContent, pinned by commit

- **Status:** Accepted
- **Date:** 2026-12-01

## Problem

Slice 1 needs a test framework, and later slices may need small libraries. Every dependency must build
the same way on a laptop, in WSL and in CI, and must be pinned, because building a dependency runs its
code (see the publication security plan).

## Options

1. **vcpkg** (the build plan's first recommendation): a package manager with a manifest file. Handles
   many libraries well, but is one more tool to install, bootstrap and cache in CI.
2. **CMake `FetchContent`:** CMake downloads a pinned source revision during configure and builds it
   with the project. Nothing extra to install; suits a project with one or two dependencies.
3. **System packages** (`apt install libgtest-dev`): simplest, but the version depends on the machine,
   so CI and laptops can disagree.
4. **Copy the library into the repository.** Fully offline, but updates become manual and the history
   carries someone else's code.

## Decision

**`FetchContent`, pinned to a full commit SHA.** The only dependency today is GoogleTest v1.17.0
(commit `52eb8108…`), used by tests only and not linked into the renderer. The prototypes' own PNG
writer is kept instead of adding `stb_image_write`; slice 2 revisits this if it becomes a burden.

## Consequences

- Easier: a fresh clone needs only a compiler, CMake and Ninja.
- Easier: the exact dependency source is named in `CMakeLists.txt` and reviewed like any other change.
- Harder: the first configure needs network access to GitHub. CI and laptops have it.
- Harder: dependencies are rebuilt per build folder. With one small library this costs seconds.
- Would change if: the project grew past a few dependencies, which would favour vcpkg.
