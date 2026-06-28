# Extreme Weirdness Finder On A Seed 

# 特定种子上的极端奇异值点查找工具

## Features / 特点

This program uses multiple optimization methods such as noise sampling buffer, multi-steps octave filtering, and A octaves' 131072 blocks loop, which greatly improves the speed of filtering extreme weirdness coordinates on a specific seed. Under 8 threads, all the places with weirdness absolute values greater than 1.8 on a seed within the world border (± 30 million blocks) can be found within a few seconds to ~20 seconds.

这个程序使用了噪声采样缓存，多级octave过滤，同时利用了A octaves的131072格周期循环等多种优化方法，极大地提高了筛选一个特定种子上的极端奇异性坐标的速度，在8线程下可以在数秒至20多秒内筛完一个种子世界边界（±3000万格）内的所有奇异性绝对值大于1.8的地方。

## Compile / 编译

### With CMake / 使用CMake
```bash
mkdir build
cd build
cmake ..
cmake --build .
```

### Manual Build (GCC) / GCC编译
```bash
gcc weirdness_extreme_filter.c noise.c util.c -I. -O3 -march=native -fopenmp -fwrapv -lm -o weirdness_extreme_filter
```

### Manual Build (Clang) / Clang编译
```bash
clang weirdness_extreme_filter.c noise.c util.c -I. -O3 -march=native -fopenmp=libomp -fwrapv -lm -o weirdness_extreme_filter
```
## Run / 运行

Windows (PowerShell)：
```powershell
cd C:\Cubiomes\weirdness_extreme_filter_project
.\weirdness_extreme_filter.exe --seed 98765432101954093 --threads 8
```

Linux / macOS：
```bash
cd /path/to/weirdness_extreme_filter_project
./weirdness_extreme_filter --seed 98765432101954093 --threads 8
```

参数说明（中文）：
- `--seed <seed>`：必需，十进制 64 位种子值（例如 98765432101954093）。
- `--threads N`：可选，使用的线程数。若系统/编译不支持 OpenMP，则程序将使用单线程运行。

Parameters (English):
- `--seed <seed>`: required, 64-bit seed in decimal (e.g. 98765432101954093).
- `--threads N`: optional, number of threads to use. If OpenMP is not available the program will run single-threaded.

Output / 输出：
The program prints progress to stdout and writes final coordinates to `weirdness_extreme_result.txt`.
程序会在屏幕打印进度，并将最终结果写入 `weirdness_extreme_result.txt`。


## References
## 参考

- [Cubiomes - xpple fork](https://github.com/xpple/cubiomes)
- [Original Cubiomes - Cubitect](https://github.com/Cubitect/cubiomes)
- [Minecraft Wiki - Weirdness](https://minecraft.wiki)
