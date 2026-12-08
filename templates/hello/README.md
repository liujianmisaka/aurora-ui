# Aurora UI 应用模板

```powershell
cmake -S templates/hello -B build/hello -G Ninja `
  -DCMAKE_TOOLCHAIN_FILE=<repo>/cmake/msvc-toolchain.cmake `
  -DCMAKE_BUILD_TYPE=Release `
  -DCMAKE_PREFIX_PATH=<Aurora 安装目录>
cmake --build build/hello
.\build\hello\hello.exe
```

要求：Windows 10/11 x64、MSVC 19.4x、CMake 3.28+、Ninja；消费端同样使用 C++23 modules 与 `import std`。
