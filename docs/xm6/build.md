# Windows 便携版的校验与构建

[返回中文首页](../../README.md) · [下载 XM6.2](https://github.com/cleanerkkk/sony-device-center/releases/tag/v0.1.6-xm6.2)

## 核对下载

把 Windows ZIP 和同一版本的 `SHA256SUMS.txt` 放在同一个目录。在该目录打开 PowerShell，运行下面的命令。

```powershell
Get-FileHash .\Sony-Device-Center-XM6.2-Windows-x64.zip | Format-List
```

对照输出中的 `Hash` 和校验文件中同名 ZIP 的 64 位十六进制值。字母大小写不影响结果。若不一致，请重新下载。ZIP 内的两个应用程序均未签名。

## 本地编译

本次发布使用 Windows 11 x64、Qt 6.10.3 的 MinGW 64 位套件、GCC 13.1.0、CMake 3.31.10、Ninja 和 Catch2 3.8.1。请使用与 Qt 匹配的编译器，在 Qt 的 MinGW 命令环境中运行。确保 `cmake`、`ninja`、`g++` 和 `qmake` 在 PATH 中。

从本仓库克隆源码，进入项目目录后逐步执行。

```powershell
git switch --detach v0.1.6-xm6.2
git submodule update --init --recursive
```

GitHub 自动生成的源码归档没有包含 ImGui 子模块的完整文件。构建时优先使用上述 Git 方式，确保 `Client/imgui` 对应提交 `b62bfd6b`。

配置 Qt 和 Release 构建。未安装 Catch2 时，CMake 会下载并验证固定版本。

```powershell
$env:CMAKE_PREFIX_PATH = qmake -query QT_INSTALL_PREFIX
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DSONY_REQUIRE_QT=ON -DBUILD_TESTING=ON
```

编译桌面程序、命令行工具及各组测试。

```powershell
cmake --build build --target sony-device-center sonyctl sonyd
cmake --build build --target sony-protocol-tests sony-transport-tests
cmake --build build --target sony-core-tests sony-ui-tests
ctest --test-dir build --output-on-failure
```

桌面程序位于 `build/apps/device-center/sony-device-center.exe`。发布构建使用 `-O1 -DNDEBUG` 和链接参数 `-s`。自行构建时编译器选项与文件时间戳可能影响文件校验值。界面中的版本由基础版本 0.1.6 和增强版后缀 XM6.2 组成。

## 只读诊断

先关闭桌面控制程序，避免两份程序争用同一条控制连接。在解压后的程序目录打开 PowerShell。

```powershell
.\sonyctl.exe --direct info
```

这会读取第一个可用的索尼设备。请在输出中确认型号。报告连接问题时，请注明耳机型号、固件、Windows 版本和复现步骤，删除日志或截图中的蓝牙地址和账号信息。

## 第三方组件

应用代码保留[原项目 MIT 许可](../../LICENSE)。便携包包含 `NOTICE.txt` 和 `licenses` 目录，列出 Qt、MinGW-w64、GCC 运行库、winpthreads 和 nlohmann/json 的许可与署名。

Qt 6.10.3 采用动态链接。Qt Base、Qt Declarative、Qt SVG 的库与插件按 LGPL v3 使用，其他组件以各自的许可为准。可以按许可自行构建和替换兼容的动态库，并为调试这些修改进行必要的逆向工程。

[下载本版本对应的 Qt 源码包](https://github.com/cleanerkkk/sony-device-center/releases/download/v0.1.6-xm6.2/Qt-6.10.3-Sources.zip)。其中包含上述三个模块的未修改源码及其发布校验值。原始归档也可在 [Qt 6.10.3 下载站](https://download.qt.io/archive/qt/6.10/6.10.3/submodules/) 获取。运行程序无需下载 Qt 源码包。
