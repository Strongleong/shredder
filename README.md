# Shredder

This is my toy file shredder for UNIX operation systems

WARNING! Can damage SSD drives

## Table of Contents

- [How to build](#how-to-build)
- [Related projects](#related-projects)

## How to build

Shredder uses [build.c](https://github.com/Strongleong/build.c).

```console
cc -o build build.c
./build --help
```

Run `./build` to compile `out/shredder`. Shredder uses [Optly](https://github.com/Strongleong/Optly) for argument parsing and [logcie](https://github.com/Strongleong/logcie) for logging.

## Related projects

- [Optly](https://github.com/Strongleong/Optly) — Command-line argument parsing in C.
- [logcie](https://github.com/Strongleong/logcie) — Single-header logging with custom sinks.
- [Strum](https://github.com/Strongleong/Strum) — Run command-line tests from `.tspec` files.
