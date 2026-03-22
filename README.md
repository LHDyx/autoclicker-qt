# Auto Clicker Qt

## 项目位置

`E:/desktop/qt/autoclicker-qt`

## 功能

- Qt 桌面 UI
- 全局热键: `Ctrl+Alt+Z` 开始/停止
- 间隔支持: `-1`、`0`、`1~10000`
- `0ms` 模式运行 30 秒后自动停止
- 实时显示 CPS
- 关闭窗口可选最小化到托盘
- 最小化/托盘时透明 CPS 悬浮窗（可自定义位置和大小，且不拦截鼠标）
- 高级设置支持开机自启动（当前用户）
- 支持开机启动时最小化到托盘

开机自启动实现说明：

- 同时写入当前用户注册表 Run
- 同时写入当前用户 Startup 启动文件夹脚本（`LHDyxAutoClickerQt.cmd`）

## 构建

本项目同时支持 Qt5 和 Qt6。

默认会从 `D:/qt` 自动搜索可用套件，并按当前编译器筛选：

- MSVC 编译器 -> 仅选择 `msvc` 套件
- MinGW 编译器 -> 仅选择 `mingw` 套件

### MSVC 示例

```powershell
Set-Location E:\desktop\qt\autoclicker-qt
cmake -S . -B build -DQT_ROOT="D:/qt"
cmake --build build --config Release
```

### MinGW 示例

```powershell
Set-Location E:\desktop\qt\autoclicker-qt
cmake -S . -B build -G "MinGW Makefiles" -DQT_ROOT="D:/qt"
cmake --build build
```

## 推荐搭配

- Qt5 编译：建议使用 `D:/qt/Tools/mingw810_64`（MinGW 8.1）
- Qt6 编译：建议使用 `D:/qt/Tools/mingw1310_64`（MinGW 13.1）

已内置预设：

```powershell
Set-Location E:\desktop\qt\autoclicker-qt
cmake --preset qt5-mingw81-64
cmake --build --preset build-qt5-mingw81-64

cmake --preset qt5-mingw81-32
cmake --build --preset build-qt5-mingw81-32

cmake --preset qt6-mingw13
cmake --build --preset build-qt6-mingw13
```

生成的可执行文件通常在：

- `build-qt5-mingw81-64/autoclicker_qt.exe`
- `build-qt5-mingw81-32/autoclicker_qt.exe`
- `build-qt6-mingw13/autoclicker_qt.exe`

## 发布

建议发布目录：

- `release/qt5_64`
- `release/qt5_32`
- `release/qt6_64`

每个目录至少应包含：

- `autoclicker_qt.exe`
- `Qt*Core.dll` `Qt*Gui.dll` `Qt*Widgets.dll` `Qt*Network.dll`
- `platforms/qwindows.dll`
- 对应 MinGW 运行库（`libgcc_s_*` `libstdc++-6.dll` `libwinpthread-1.dll`）
- `qt.conf`

## Inno Setup 安装包（建议在 Server 打包）

已内置脚本：

- `installer/AutoClickerQt.iss`

推荐流程（在 Windows Server 上执行）：

1. 安装 Inno Setup 6（确保存在 `ISCC.exe`）。
2. 将项目完整拷贝到 Server。
3. 确认待打包目录已准备好（如 `release/qt5_64`）。
4. 直接调用 `ISCC.exe` 编译 `.iss`。

安装包输出目录：

- `release/installer`

示例（qt5_64）：

```powershell
ISCC.exe /DSourceDir="E:\desktop\qt\autoclicker-qt\release\qt5_64" /DVariant=qt5_64 /DArch=x64 /DAppVersion=1.0.0 E:\desktop\qt\autoclicker-qt\installer\AutoClickerQt.iss
```

可选变体参数：

- `qt5_32` 对应 `Arch=x86`
- `qt5_64` 对应 `Arch=x64`
- `qt6_64` 对应 `Arch=x64`

## 备注

如果自动搜索失败，也可以手动指定：

- `-DCMAKE_PREFIX_PATH="D:/Qt/6.10.2/mingw_64/lib/cmake"`
- `-DCMAKE_PREFIX_PATH="D:/Qt/5.15.2/mingw81_64/lib/cmake"`
