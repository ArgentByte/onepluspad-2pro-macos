<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# 常见问题

[English](FAQ.en.md)

## 默认账户和口令是什么

账户 `erhai`，口令 `yzddmr6`，是管理员。开机跳过设置向导，自动登录进桌面。

装好以后请在“系统设置 → 用户与群组”里改掉这个口令。 也可以在构建时用 `--recipe /path/to/private.toml` 换成自己的账户设置，见[构建](BUILD.md#完整桌面构建)。构建输出里有账户数据，请留在自己的电脑上。

## 怎么取日志

提 Issue 时请附上版本、安装方式（只装 macOS 还是双系统）、复现步骤和相关的日志：

- **版本**：在终端运行 `ioreg -p IODeviceTree -n chosen -r -l`，复制 `system-firmware-version` 一行；或者附上 `/Library/Application Support/onepluspad-2pro-macos/VERSION` 的内容。
- **系统日志**：问题出现后尽快运行 `log show --last 10m --style compact > ~/Desktop/system-log.txt`，附上这个文件。
- **应用崩溃**：崩溃报告在 `/Library/Logs/DiagnosticReports` 和 `~/Library/Logs/DiagnosticReports`。
- **内核日志**：`sudo dmesg > ~/Desktop/kernel-log.txt`。
- **安装或升级出错**：附上 `tools/install` 在终端里的完整输出。不要附上 `--work` 里的备份文件。

附上之前去掉序列号、Wi‑Fi 名称、账户等个人信息。安全问题不要公开提 Issue，见[安全说明](../SECURITY.md)。

## 为什么不能用 App Store、iCloud 和 Apple 账户

Apple 账户、iCloud、App Store 和 FileVault 都依赖 Mac 的安全芯片和 Apple 的安全启动。这台平板没有 Apple 的安全芯片，内核也是本项目自己编译的，见[安全说明](../SECURITY.md)，所以这些都用不了。

系统在线更新也用不了：系统是在你的电脑上按固定的 macOS 版本组装的。本项目适配新的 macOS 版本后，需要重新安装才能换版本；[升级](UPGRADE.md)只更新本项目自己的组件。

应用可以从开发者的网站下载 arm64 版本安装，包括只有 ad-hoc 签名的应用。x86 应用不能运行。

## 为什么看视频和锁屏航拍很耗电

硬件视频解码还有问题，默认关闭，视频由 CPU 软件解码，所以看视频比原生 macOS 耗电。

锁屏的航拍壁纸是 4K HEVC 视频，同样由软件解码。 想省电，可以在“系统设置”里把墙纸换成静态图片，屏幕保护程序也不选航拍。

## 装完和原生 macOS 有哪些设置不同

只改了不得不改的：

| 设置 | 这里 | 原因 |
| --- | --- | --- |
| 开机设置向导、键盘设置助理 | 跳过 | 装完开机就能直接用 |
| 界面语言、输入法 | 简体中文，另开简体拼音（默认仍是 ABC） | 跳过了本该选语言的设置助理，所以默认用中文；可在“系统设置 → 通用 → 语言与地区”和“键盘 → 输入法”里改 |
| 自动登录 `erhai`，管理员 | 开 | 同上 |
| 账户的 SecureToken | 不启用 | 平板没有 Apple 的安全芯片，启用后改不了口令 |
| 锁屏延时 | 多了一项系统配置 | 没有安全芯片时系统会一熄屏就锁屏；有了这一项，锁屏按原生的延时 |
| 后台服务 watchdogd、PerfPowerServices、audiomxd、AppSSODaemon、cryptexd、apsd、msrpc.* | 关闭 | 这台平板上没有它们要用的硬件或服务，开着只会反复报错 |
| 硬件视频解码 | 关闭 | 还有问题，见上一节 |

壁纸、屏幕保护程序、唤醒时要不要口令和 Spotlight 都和原生一样。安全方面的不同见[安全说明](../SECURITY.md)。

## 能装在别的 SM8750 设备上吗

不能。安装器只接受一加平板 2 Pro（OPD2413）的 512 GB 分区布局，并且会核对机型和 project ID，不对就拒绝。请不要在别的设备上运行它。

代码把芯片通用的部分和每块板子的部分分开了。移植到别的 SM8750 设备要写这块板子的参数和驱动，见[架构](ARCHITECTURE.md)和[参与贡献](../CONTRIBUTING.md)。
