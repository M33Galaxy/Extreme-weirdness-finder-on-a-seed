# Weirdness Extreme Filter

A high-performance Minecraft seed finder for locating extreme weirdness terrain in Java Edition 1.18+.

Extracted from the [Cubiomes](https://github.com/xpple/cubiomes) library - a standalone C library that mimics Minecraft's biome and feature generation.

## Features

- Fast multi-threaded seed scanning using OpenMP
- Detects extreme weirdness (Y >= 0.91 or Y <= 1.11)
- Optimized search with progressive refinement stages
- Supports periodic boundary detection at world limits

## Building

### Requirements
- GCC or Clang with C99 support
- OpenMP support
- CMake 3.10+ (optional, can build manually)
- Math library (libm)

### With CMake
```bash
mkdir build
cd build
cmake ..
cmake --build .
```

### Manual Build (GCC)
```bash
gcc weirdness_extreme_filter.c noise.c util.c -I. -O3 -march=native -fopenmp -fwrapv -lm -o weirdness_extreme_filter
```

### Manual Build (Clang)
```bash
clang weirdness_extreme_filter.c noise.c util.c -I. -O3 -march=native -fopenmp=libomp -fwrapv -lm -o weirdness_extreme_filter
```

## Usage

Run the compiled executable:
```bash
./weirdness_extreme_filter
```

The program will output seeds with extreme weirdness coordinates to stdout.

## Output Format

Each line contains:
- Seed (64-bit integer)
- X coordinate
- Z coordinate
- Weirdness value

## Configuration

Search parameters can be modified in the source code:
- `STEP1_MIN`, `STEP1_MAX`: Initial search range
- `STEP1_STRIDE`: Initial grid spacing
- `STEP6_STRIDE`, `STEP7_STRIDE`: Refinement levels
- `STEP6_THRESH`, `STEP7_THRESH`: Weirdness thresholds

## Performance

Multi-threaded execution scales with available CPU cores via OpenMP.
Typical performance: ~100M seeds/second on modern CPUs with -O3 optimization.

## Dependencies

This project depends on:
- `noise.h/.c` - Perlin noise and terrain generation
- `rng.h` - Random number generation
- `xrms.h` - Permutation tables for RNG
- `util.h/.c` - Utility functions

## License

Refer to the original Cubiomes project license.

## References

- [Cubiomes - xpple fork](https://github.com/xpple/cubiomes)
- [Original Cubiomes - Cubitect](https://github.com/Cubitect/cubiomes)
- [Minecraft Wiki - Weirdness](https://minecraft.wiki)
