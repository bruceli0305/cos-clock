# 协同学院时钟

Windows x64 Nexus 插件，在 Nexus 列表显示为 `CoS Clock`。将 `CoSClock.dll` 放进当前游戏的 Nexus `addons` 目录，或通过 Nexus 的本地插件入口载入。点击快速访问栏的时钟图标可显示或隐藏面板，也可以在 Nexus 绑定 `COS_CLOCK_TOGGLE`。

初次加载显示一只本地时钟。在 Nexus 的插件选项中可添加、移除时钟，并为每只选择时间来源和模板，最多同时显示三只。每只是独立的无顶栏小窗。按住窗面可移动，拖动右下角可缩放，也可以在设置里单独隐藏。电子钟可切换 24／12 小时制，两款石英使用 12 小时制。12 小时制显示 AM／PM。

在「Language / 语言」中可选择跟随系统、English 或简体中文，时钟面板与设置同时切换。语言选择在重载后保留。

本地和服务器的简洁电子、琥珀分屏和冰蓝点阵显示时、分、秒。两种时间来源都在表盘下显示年月日和星期，分别按 Windows 时区和 UTC 换日。泰瑞亚数字表盘显示时、分。

时间来源、模板、时制、夏令时选项和显示状态保存在插件数据目录的 `CoSClock/clock.ini`，各小窗的位置和大小由 Nexus 保存。旧版电子钟配置沿用原先的 24 小时制。

- 本地钟可单独勾选「启用夏令时」。勾选时按 Windows 当前时区的规则在夏令时和标准时间之间切换，取消后全年使用标准时间。 [Windows 动态夏令时换算](https://learn.microsoft.com/en-us/windows/win32/api/timezoneapi/nf-timezoneapi-systemtimetotzspecificlocaltimeex)
- 服务器钟用 ArenaNet 官方 API `/v2/build` 的 HTTPS 响应头 `Date` 同步 UTC，在两次同步之间按 Windows 单调计时器走时。采样过期时显示「未同步」。 [API 端点](https://wiki.guildwars2.com/wiki/API:2/build) · [游戏内时钟选项](https://wiki.guildwars2.com/wiki/Options)
- 泰瑞亚标准周期使用同步后的官方 UTC，每个 UTC 偶数整点对应泰瑞亚午夜。当前地图的实际时间可在游戏内用 `/time` 核对，特殊地图和实例可能使用偏移或固定时间。 [昼夜周期](https://wiki.guildwars2.com/wiki/Day_and_night) · [泰瑞亚午夜计算](https://wiki.guildwars2.com/wiki/Template:Countdown)
- 游戏内如有 Raidcore Real-Time API，插件会读取当前地图的黎明、白昼、黄昏或夜晚，并与标准周期分开显示。RTAPI 的地图阶段字段没有时分值。 [Raidcore RTAPI 定义](https://github.com/gwdevcommunity/GW2-RealTime-API-Releases/blob/dbc89dde86fb8846fec4ce45667e79d7df0afb06/RTAPI.hpp)

所有模板的数字、表盘、刻度和指针都由 ImGui 以矢量几何绘制。

- 简洁电子使用等宽线描数字与横排布局。
- 琥珀分屏让每位七段数字各占一块面板，以横线分割上下半屏。 [Casio 数码表参考](https://www.casio.com/us/watches/casio/product.F-91W-1/)
- 冰蓝点阵把时、分、秒分行显示，由圆形点阵组成数字。 [LaMetric LED 钟参考](https://lametric.com/en-US/time/tech-specs)
- 象牙石英使用三根指针、纸白表盘和四个方向的数字刻度。 [Braun 石英钟参考](https://braun-clocks.com/collections/wall-clocks/products/bc17-classic-large-analogue-wall-clock-white) · [Junghans Max Bill 石英钟参考](https://bauhaus-shop.de/en/products/junghans-max-bill-wanduhr-zahlenblatt-klein)
- 深海轨道用三条同心弧显示时、分、秒，中心显示数字时间。

在 `Addon.cpp` 的模板列表可以注册绘制函数、显示名称和稳定 ID，绘制函数位于 `Faces.cpp`。未知模板 ID 回退到简洁电子。

## 更新和构建

Nexus 从本仓库的 GitHub Releases 检查更新。此前使用临时插件标识或没有更新配置的体验版需要先手动替换一次 DLL，原时钟设置继续从相同的数据目录读取。 [CoS Clock Releases](https://github.com/bruceli0305/cos-clock/releases) · [Nexus 更新规范](https://raidcore.gg/gw2/guides/tools/nexus/addon-development/addon-definition)

在仓库根目录运行 `./build.ps1 -Package`，可构建 Windows x64 DLL、运行本地宿主测试并生成 `build/releases/<标签>/` 下的原始 DLL、ZIP 和 `SHA256SUMS.txt`。标签从 DLL 的 Nexus 定义读取。GitHub Release 使用对应标签，并将 `CoSClock.dll` 作为唯一的 DLL 附件。

构建需要 Visual Studio 的 C++ 工具链和 Windows SDK。项目使用固定的 Nexus API 6 和 Dear ImGui 1.80，包含 ImGui 许可证，Nexus 许可证随发布包提供。

运行 `./build.ps1 -Preview` 可以在游戏外打开桌面预览。预览加载同一个 DLL，初次显示三种时间。预览设置和小窗布局保存在 `build/preview-state/`。运行 `./build/CoSClockTests.exe --server-time` 可以单独检查官方接口的 UTC 采样。
