# 透明任务栏（TransparentTaskbar）

面向 Windows 11 x64 的极轻量原生任务栏外观工具（C++20 / Win32 / C++/WinRT），设计参考 [TranslucentTB](https://github.com/TranslucentTB/TranslucentTB)。

## 主要功能（v1.2.0）

- **左键单击托盘图标 → `2×2` 四方格模式面板**：
  - **普通**：恢复 Windows 原生任务栏样式
  - **纯色**：隐藏任务栏顶部细线并填充实心纯色——若系统 `个性化 → 颜色` 中开启了“在开始菜单和任务栏上显示强调色”，自动使用当前**系统主题强调色**；未开启时深色模式为深炭黑 `#181A1D`、浅色模式为纯白 `#F5F5F5`
  - **模糊**：系统 Acrylic 毛玻璃 + 浅深渐变遮罩
  - **透明**：隐藏任务栏底色与顶部描边，完全透明
  - 支持键盘 `↑ / ↓ / ← / → / Tab` 切换、回车确认、`Esc` 收起
- **右键单击托盘图标**：
  - **开机自启**开关：实时读写 `HKCU\Software\Microsoft\Windows\CurrentVersion\Run\TransparentTaskbar`（带 `/startup` 参数）
  - **退出**：退出并恢复任务栏原生外观
- **极低后台占用**：纯 Win32 消息循环、无后台轮询；实测常驻专用内存约 `2 MB`、工作集约 `2.8 MB`、单线程运行，几乎零 CPU 占用。

## 安装与卸载

- 前往本仓库 **Releases** 页面下载 `透明任务栏-Setup-1.2.0.exe`（仅支持 64 位 Windows 11）。
- 默认免管理员权限安装到 `%LOCALAPPDATA%\Programs\透明任务栏`（向导中可自行修改路径），可按需勾选开机自启与桌面快捷方式。
- 安装后会在 Windows 控制面板「程序和功能」、设置「已安装的应用」及第三方卸载软件中正常显示，支持一键干净卸载。

## 构建说明

### 1. 编译主程序（Windows）

安装 **Visual Studio 2022 Build Tools**（C++ 桌面开发组件）与 **Windows 11 SDK**（含 C++/WinRT），在 `x64 Native Tools` 命令提示符下运行：

```bat
cd src
build.cmd
```

产物位于 `src\build\透明任务栏.exe`（内置 `Brush.dll` 资源）。

> 备注：修改 `Brush.cpp` 后请同步更新 `common.h` 中的 `BrushClass` / `BrushId` 以及 `TransparentTaskbar.cpp` 中的 `Brush-*.dll` 文件名，避免与 `explorer.exe` 已加载的旧版本冲突。

### 2. 打包安装包（Inno Setup 6）

安装 [Inno Setup 6](https://jrsoftware.org/isinfo.php) 后，使用 `installer/TransparentTaskbar.iss` 编译即可生成单文件安装程序 `透明任务栏-Setup-1.2.0.exe`。

## 安全与数据说明

- 程序**不联网**，仅在 `HKCU\Software\QingLan` 保存上次选中的模式 `Mode`。
- 首次运行时从内置资源释放并校验 `%LOCALAPPDATA%\QingLan\Brush-1.1-x64.dll`，通过 Windows 官方 [XAML Diagnostics](https://learn.microsoft.com/windows/win32/api/xamlom/) 接口（`InitializeXamlDiagnosticsEx`）挂载到 `explorer.exe` 修改任务栏 `BackgroundFill` 与 `BackgroundStroke`。
- 由于未购买付费代码签名证书，部分安全软件（Windows Defender / 火绒等）可能会提示拦截，确认来源后添加信任即可。
