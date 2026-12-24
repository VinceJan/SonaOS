## Summary

<!-- Briefly explain what this PR changes and why. Link any related issues. -->

## Type of Change

- [ ] Bug fix
- [ ] New feature / UX enhancement
- [ ] Audio DSP / Decoder / Daemon change
- [ ] Memory / Performance optimization
- [ ] Documentation / Assets

## Verification Checklist

- [ ] `make host` compiles cleanly with zero warnings under `-Wall`
- [ ] `make target` (`mipsel-linux-musl`) compiles cleanly (if toolchain available)
- [ ] Verified 64 MB RAM discipline (virtualized lists, no large resident `.bss`, clean `destroy` teardown)
- [ ] Ran `SHELF_ROOT=<root> ./build_host/shelf_host /tmp/bench bench 5` with **0 leaks** and **0/0/0/0 idle flushes**
- [ ] Visually inspected affected 480×800 RGB565 screenshots (touch targets `>= 48×48`, safe zones clear, no RGB565 seams/banding)
- [ ] Updated bilingual docs under `docs/` if IPC, config files, design tokens, or build steps changed

## Benchmark Output (if applicable)

```text
<!-- Paste BENCH_CYCLE / BENCH_SUMMARY lines here -->
```

## Screenshots (for UI changes)

| Before | After |
| --- | --- |
| <!-- 480x800 PNG --> | <!-- 480x800 PNG --> |
