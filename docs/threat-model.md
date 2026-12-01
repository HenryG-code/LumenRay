# Threat model

Initial draft. LumenRay is an offline tool, so the main entry point is untrusted input files.

| Threat | Planned mitigation |
|---|---|
| Malformed scene or OBJ file crashing the program or corrupting memory | Strict parser with limits, fuzzing, sanitizer builds |
| Huge inputs exhausting memory | Limits on triangle count, resolution and samples, checked before allocating |
| Path traversal through file references in scenes | Resolve includes only inside the scene's directory |
| Untrusted dependencies | Few dependencies, pinned through the package manager |
