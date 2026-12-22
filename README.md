# 盼头

在 Windows 桌面瞄一眼，还有多久下班、什么时候周休、下一段假期从哪天开始，以及还剩多少年假。

[下载最新绿色版](https://github.com/yuxilab404/pantou/releases/latest)　·　[构建与测试](https://github.com/yuxilab404/pantou/actions/workflows/windows.yml)　·　[数据和开源许可](THIRD_PARTY.md)

![盼头挂件在工作日显示下班、周末、下一段假期和年假余额](docs/card.png)

支持 Windows 10 / 11 x64。免安装，无需管理员权限、开发环境、额外运行库或账号。程序离线运行，不收集遥测。

## 下载和启动

1. 在 [Releases](https://github.com/yuxilab404/pantou/releases/latest) 的 **Assets** 下载 `Pantou-版本号-windows-x64.zip`。首版文件名为 `Pantou-0.1.0-windows-x64.zip`。带有 `Source code` 的压缩包是源码。
2. 解压到长期保留的目录，例如 `%LOCALAPPDATA%\Programs\Pantou`。双击里面的 **Pantou.exe**。不要在压缩包预览窗口内直接运行。
3. 按 **Win + D** 查看桌面右上角。普通办公窗口可以盖住挂件。右下角通知区域的太阳图标提供全部操作，必要时展开隐藏图标。
4. **首次启动默认开启当前用户登录自启。** 右击太阳图标进入“设置”，可取消“登录 Windows 后自动启动盼头”并保存。无需修改系统级设置。

### 交给 WorkBuddy

可将下段指令交给能操作本机的 WorkBuddy。

> 从 https://github.com/yuxilab404/pantou/releases/latest 下载 Windows x64 的 Pantou ZIP 和同名 .sha256 文件。用 PowerShell 的 Get-FileHash 核对 SHA-256，不一致就停止。把 ZIP 完整解压到当前用户长期保留的应用目录，找到 Pantou.exe 并以普通用户身份启动一次。请确认桌面挂件和托盘图标出现，告知我程序位置和自启动开关在哪里。若系统或组织策略阻止运行，请停下来说明原因。

首版未做商业代码签名。请从仓库的正式发布页下载并核对文件，遵守本机安全策略。校验示例在 ZIP 所在目录执行。

```powershell
$zip = 'Pantou-0.1.0-windows-x64.zip'
$expected = ((Get-Content "$zip.sha256" -Raw) -split '\s+')[0]
if ((Get-FileHash $zip -Algorithm SHA256).Hash -ne $expected) { throw '校验失败' }
```

## 日常使用

| 操作 | 方法 |
| --- | --- |
| 显示、隐藏 | 单击托盘太阳图标，或右击选对应菜单。重复启动会唤回已有实例。 |
| 拖动、保存位置 | 右击托盘选“移动位置”，拖动卡片，松手即保存。右击取消，60 秒未完成会返回原位。 |
| 找回挂件 | 选“重置位置到右上角”。换屏、缩放或显示器移除后会自动校正。 |
| 下班和工作周 | “设置”里输入 24 小时制时间，默认 17:30。默认周一至周五上班，可改为单休或自定义周休。 |
| 年假 | 默认 5 天。可直接输入余额或扣半天、扣一天，保存前可连续撤销本次扣减。跨年保留余额，在新年度手动改为新额度。 |
| 放假日历 | 打开“放假安排”，按年度查看放假起止、合计天数和补班日期，可导入下一年度。 |
| 退出 | 选“退出盼头”结束进程。若下次登录也不想启动，请先在设置关闭自启。 |

程序按本机日期与时间运行。工作日每秒刷新，到点后显示“下班啦”。补班优先于个人工作周，法定假期优先于正常排班。年假仅登记余额，不推断具体请假日期。

周休按自然日距离计算，寻找下一个实际休息的常规周休日。周六补班就继续找周日。法定放假与周末重叠时两项都展示。长假从通知规定的首日开始倒数，假期剩余天数包含今天。合并放假的国庆节、中秋节算一段。

## 离线日历与更新

内置 **2025、2026、2027** 三年的全国放假安排，覆盖元旦、春节、清明节、劳动节、端午节、中秋节和国庆节。数据来自 [holiday-cn 固定版本](https://github.com/NateScarlet/holiday-cn/tree/0c106622e12fb4d502217857a07da9bfe7ee45fe)，[逐年通知与许可](THIRD_PARTY.md)可供核对。未收录的年份显示“日历待更新”，周休按工作周估算并标明“估”。没有可靠的下一段假期时显示“待更新”。

- **最简单的更新方式**是先从托盘退出，再解压新版替换程序文件。保留原设置和年假余额。移动目录后手动启动一次，已开启的自启动路径会随之更新。
- **只更新日历**时，等国务院公布新年度安排后，从 [holiday-cn](https://github.com/NateScarlet/holiday-cn) 下载对应的原始 `YYYY.json` 文件。核对文件中所引通知和全部调休日，再在“放假安排”点“导入下一年 JSON”。按年份连续追加。程序检查大小、日期、七类节日、重复及冲突，不验证发布者身份。导入成功立即生效，取消设置不会撤销这次导入。
- 文件有误或无法保存时保留原日历。导入文件损坏时保留内置和此前有效年份。退出后可移走对应 `calendars\YYYY.json`，重新启动再导入。新版程序内置的同年数据优先。

## 存储与故障排查

- 配置在 `%LOCALAPPDATA%\Pantou\settings.json`，新导入的日历在同目录的 `calendars`。备份这个文件夹即可保留设置。手动修改前请先退出。
- 自启使用 [当前用户 Run 项](https://learn.microsoft.com/windows/win32/setupapi/run-and-runonce-registry-keys)中的 `Pantou` 值。路径过长、启动应用被系统停用或组织策略限制均可能影响自启。可检查任务管理器的“启动应用”。
- 桌面贴附依赖 Explorer 的 `WorkerW` 或 `Progman` 布局。缺少可用的桌面层时暂用不抢焦点的底层窗口，每 5 秒检查恢复。此时 Win + D、第三方壁纸工具和虚拟桌面的行为可能不同。
- 托盘异常时，在程序目录运行 `.\Pantou.exe --settings`、`.\Pantou.exe --reset` 或 `.\Pantou.exe --quit`，分别打开设置、显示并重置位置、退出。
- 卸载时关闭自启、从托盘退出，再删除解压目录。要同时清空个人设置和年假余额，可自行删除上述数据目录。

## 构建和测试

Windows 开发环境使用 Visual Studio 2022 的“使用 C++ 的桌面开发”组件、Windows SDK、CMake 3.21+ 和 Python 3.10+。构建阶段无需下载第三方源码。正式包只带程序、使用说明和许可文件。

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
python tools/package.py build/Release/Pantou.exe
```

产物位于 `dist`。非 Windows 开发机可运行纯逻辑测试。

```sh
cmake -S . -B build-native
cmake --build build-native
ctest --test-dir build-native -V
```

时钟通过日期和本地秒数注入，测试不修改系统时间。测试覆盖通知中的各组放假和补班、跨年、单休、下班临界点、周末冲突、导入失败及配置持久化。

[Windows 工作流](https://github.com/yuxilab404/pantou/blob/main/.github/workflows/windows.yml)在一次性用户环境中解压 ZIP，实际启动程序和设置窗口，验证单实例、挂件恢复、自启开关、保存重启和退出。手工执行该烟雾测试前，请使用全新的一次性 Windows 用户环境。测试会临时写入该用户的自启项与配置，发现已有配置或实例会停止。

```powershell
$env:PANTOU_DISPOSABLE_PROFILE = '1'
Expand-Archive (Get-Item dist/*.zip).FullName 'build/盼头 test'
& .\build\Release\smoke.exe 'build/盼头 test/Pantou/Pantou.exe'
```

在真实 Windows 10 / 11 桌面另行检查 Win + D、图标遮挡、混合 DPI 多屏拖放、睡眠唤醒、重启 Explorer 和重新登录。自动发送任务栏重建消息及重建挂件只覆盖部分恢复路径。上图来自隔离 Wine 环境中的运行截图，字体随系统变化。

## 维护与许可

新增年度时把已核对的 `YYYY.json` 放入 `data`，在 `tests/core_tests.cpp` 增加通知对照用例，并更新来源、许可和覆盖年份。运行上述测试，合并后等待 main 的 Windows 构建通过。按 CMake 版本在同一完整提交打 `vX.Y.Z` 标签，发布作业核对 main 提交及校验值，复用已通过启动测试的压缩包。

本项目采用 [MIT 许可](LICENSE)。桌面挂载等代码改自 [1125wei/desktop-widget](https://github.com/1125wei/desktop-widget)，使用独立绘制的日出图形。完整来源、固定版本与原作者版权见 [第三方声明](THIRD_PARTY.md)。
