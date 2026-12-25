# 北溟鱼 轻量版 / Beimingyu Lite R1.0

北溟鱼的独立轻量界面版本。作者为绘河-Huihe。
代码和非中文的翻译由AI生成。

使用 C++17 与 Windows 原生 Win32 控件，静态链接编译器运行库，发行 EXE 仅依赖 Windows 系统组件，无需安装 .NET。
兼容目标为 Windows 10 1809 及以上版本和 Windows 11，当前构建为 x64。
已在当前电脑验证启动。各 Windows 版本尚未逐一实机验证，包括 Windows 10 1809。设备控制需要 Windows 能正常使用的蓝牙适配器和已连接的 EDGE 2。

## 使用

打开 dist/Beimingyu-Liteui-R1.0.exe。在 Windows 蓝牙设置中连接 MOONDROP EDGE 2，退出手机端水月雨应用，点击「读取设置」。

界面提供五种环境声模式、出厂 EQ 预设、自定义五段 PEQ 及前级增益。写入前会检查当前设备曲线与已读取的曲线是否一致，写入后进行回读比较。
每次操作建立并释放经典蓝牙 RFCOMM 连接，操作执行期间禁用控件，避免同时发出多条设置指令。
USB-C 插入后耳机会优先进入有线模式，蓝牙功能随之断开，切回蓝牙后才能使用本工具控制。

支持简体中文、英语、日语和韩语。语言选择即时生效，保存到 EXE 同目录的 UserSettings.ini。该配置文件与完整版的 UserSettings.json 分别管理。

本版以系统控件和数字输入提供设备控制。完整曲线绘图、深浅主题、自定义背景、字体和启动媒体等外观功能请使用完整版。
数字输入的小数点使用英文句点。关闭窗口会丢弃未写入的编辑。切换设备模式或预设会重新读取耳机数据。

## 构建

需要 MinGW-w64 的 g++ 和 windres，并将其加入 PATH。

```powershell
.\build.ps1
```

输出为 dist/Beimingyu-Liteui-R1.0.exe。可运行以下命令执行协议编码自检，退出码 0 表示通过。

```powershell
Start-Process .\dist\Beimingyu-Liteui-R1.0.exe -ArgumentList "--self-test" -Wait -PassThru
```

## 验证范围

已检查原生窗口、四种语言和配置保存，运行协议编码自检，并核对 EXE 的导入表仅包含 Windows 系统库。
蓝牙协议参考完整版已验证的 EDGE 2 固件 1.2.5 数据。原生 C++ 实现仍需进一步真机验收，特别是各模式的实际听感和 EQ 的实际应用。
对耳机进行调试可能改变设备配置，使用前请记录原始设置，保修及售后按适用法律和厂商条款处理。

## 许可

遵循随附 LICENSE 中的 PolyForm Noncommercial License 1.0.0。
代码和非中文翻译由 AI 生成。
「MOONDROP／水月雨」「羽翼2／EDGE 2」「Windows」等第三方名称及素材的权利归各自合法权利人所有。
第三方组件及协议参考见 THIRD_PARTY_NOTICES.md。
