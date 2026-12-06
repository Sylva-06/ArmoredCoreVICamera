# Armored Core VI Camera

《装甲核心 VI：境界天火》自由相机工具。Windows x64，适配游戏 **1.9.0.0**，仅离线使用。

![界面](docs/images/interface.png)

## 使用

从 [Releases](https://github.com/Sylva-06/ArmoredCoreVICamera/releases) 下载运行包，完整解压后运行 `AC6CameraClient.exe`。

1. 使用关闭 EAC 的离线启动方式进入可操作场景。
2. 打开工具，点击“注入相机”。
3. 回到游戏，按 **Insert** 开启相机。

更换 DLL 版本前需退出游戏；同一版本可以断开后重新连接。存档由游戏启动配置决定，使用前请备份。

## 功能与按键

支持自由移动、鼠标转向、FOV、倾斜、镜头锁定与复位、隐藏界面、暂停、减速，以及90°画面旋转。

| 按键 | 功能 |
| --- | --- |
| Insert / Home | 相机开关 / 锁定 |
| F5 / F6 | 回到游戏镜头 / 切换画面方向 |
| Delete | 隐藏或恢复界面 |
| 小键盘 0 / F9 | 暂停或继续 / 减速或恢复 |
| 小键盘 .（按住） | 加速移动 |

常态移动速度 **45**，加速 **5 倍**，减速默认 **0.25 倍**。按键与速度可在界面修改并保存；完整按键图见“操作说明”。机体 WASD 仍遵循游戏原有方向规则。

![默认按键](docs/images/keybindings.png)

当前功能已在游戏 **1.9.0.0** 完成实机测试。问题反馈请附 `data/client.log` 和 `ac6-core.log`。

## 构建

需要 Windows、Zig **0.13.0** 和 .NET Framework 4.x 编译器：

```powershell
.\source\build.ps1 -ZigPath C:\tools\zig\zig.exe
```

产物位于 `build/`。仅构建界面可运行 `source/build-client.ps1`。

## 许可

本项目代码采用 [MIT](LICENSE)。组件、参考与游戏字标的来源见 [第三方声明](THIRD-PARTY-NOTICES.md)。游戏字标不包含在 MIT 授权内。本项目为非官方工具。
