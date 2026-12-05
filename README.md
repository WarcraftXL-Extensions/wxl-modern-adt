<div align="center">

<img src="assets/banner.svg" alt="wxl-modern-adt" width="100%">

[![License](https://img.shields.io/badge/license-GPLv3-d49a45?style=flat-square&labelColor=0a0a0a)](LICENSE)
![Client](https://img.shields.io/badge/client-3.3.5a%20·%2012340-c9ccd1?style=flat-square&labelColor=0a0a0a)
[![SDK](https://img.shields.io/badge/SDK-1.2-d49a45?style=flat-square&labelColor=0a0a0a)](https://github.com/WarcraftXL/wxl-sdk)

</div>

# wxl-modern-adt

A WarcraftXL client extension that reads the terrain files of newer clients natively (split tiles, maps by FileDataID, low detail, liquids), and draws their retail water, fog and map lights with its own shader programs.

```sh
cmake -S . -B build -A Win32 -DCMAKE_PREFIX_PATH=<sdk prefix>
cmake --build build --config Release
ctest --test-dir build -C Release
```

From Linux, with llvm-mingw and wine:

```sh
./build.sh --sdk <sdk prefix> --test
```

Documentation: `extensions/wxl-modern-adt/` in the WarcraftXL documentation.
