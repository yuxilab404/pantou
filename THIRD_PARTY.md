# 第三方来源与许可

绿色包中的 `licenses` 目录随程序分发。本项目对下列材料的修改沿用 MIT 许可，各原作者保留自己的著作权。

| 来源 | 固定版本与原作者 | 使用范围 | 授权全文 |
| --- | --- | --- | --- |
| [1125wei/desktop-widget](https://github.com/1125wei/desktop-widget/tree/a91db287a5123a592f1b03d97082fa451d1be746) | `a91db287a5123a592f1b03d97082fa451d1be746` · Copyright (c) 2026 周钰林 (1125wei) | 将 `src/DesktopLayer.cpp` 的桌面查找、窗口样式、坐标映射和层级逻辑移植至 `src/desktop.cpp`，调整可见区域检查与恢复逻辑。参考并改写 `AutoStart.cpp`、`CardBackend.cpp`、`Festivals.cpp` 及 `tools/make_zip.py`。 | [MIT](licenses/desktop-widget-MIT.txt) |
| [NateScarlet/holiday-cn](https://github.com/NateScarlet/holiday-cn/tree/0c106622e12fb4d502217857a07da9bfe7ee45fe) | `0c106622e12fb4d502217857a07da9bfe7ee45fe` · Copyright (c) 2019 NateScarlet | 原样收录 2025、2026、2027 三份年度 JSON，编译时嵌入程序，仅使用七类全国性节假日及调休记录。 | [MIT](licenses/holiday-cn-MIT.txt) |
| [Dropbox/json11](https://github.com/dropbox/json11/tree/2df9473fb3605980db55ecddf34392a2e832ad35) | `2df9473fb3605980db55ecddf34392a2e832ad35` · Copyright (c) 2013 Dropbox, Inc. | 原样收录 `json11.cpp`、`json11.hpp`，用于读取本地配置和日历。 | [MIT](licenses/json11-MIT.txt) |

日出图标和卡片上的山丘由本项目自行绘制。没有分发上游的猫咪图片、图标、截图或其他未获授权素材。程序使用 Windows 原生接口和系统字体，未包含 Qt、QML、.NET 或第三方字体。正式 Windows 包用 MSVC 静态链接 C++ 运行库。

## 数据核对

- [2025 年国务院办公厅通知](https://www.gov.cn/zhengce/zhengceku/202411/content_6986383.htm)包括合并放假的国庆节、中秋节。
- [2026 年国务院办公厅通知](https://www.gov.cn/zhengce/zhengceku/202511/content_7047091.htm)包括 6 个周末补班日。
- [2027 年国务院办公厅通知](https://www.gov.cn/zhengce/zhengceku/202611/content_7085102.htm)包括 9 天春节假期，端午节和中秋节分别休 1 天。

用户导入的文件由用户自行核对。程序不访问文件中列出的网址。
