# Extreme Weirdness Finder On A Seed 

# 特定种子上的极端奇异值点查找工具

## Features

## 特点

这个程序使用了噪声采样缓存，多级octave过滤，同时利用了A octaves的131072格周期循环等多种优化方法，极大地提高了筛选一个特定种子上的极端奇异性坐标的速度，在8线程下可以在数秒至20多秒内筛完一个种子世界边界（±3000万格）内的所有奇异性绝对值大于1.8的地方。

## Compile

## 编译

### With CMake
### 使用CMake
```bash
mkdir build
cd build
cmake ..
cmake --build .
```

### Manual Build (GCC)
### GCC编译
```bash
gcc weirdness_extreme_filter.c noise.c util.c -I. -O3 -march=native -fopenmp -fwrapv -lm -o weirdness_extreme_filter
```

### Manual Build (Clang)
### Clang编译
```bash
clang weirdness_extreme_filter.c noise.c util.c -I. -O3 -march=native -fopenmp=libomp -fwrapv -lm -o weirdness_extreme_filter
```


## References
## 参考

- [Cubiomes - xpple fork](https://github.com/xpple/cubiomes)
- [Original Cubiomes - Cubitect](https://github.com/Cubitect/cubiomes)
- [Minecraft Wiki - Weirdness](https://minecraft.wiki)
