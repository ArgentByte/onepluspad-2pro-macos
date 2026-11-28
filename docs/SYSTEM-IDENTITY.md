<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# 系统版本与许可

项目：https://github.com/yzddmr6/onepluspad-2pro-macos ，作者：yzddmr6。

项目版本唯一来源为源码根目录的 `VERSION`。构建时记录该仓库的 12 位 Git 提交号；本地未提交改动不包含在提交号中。

在终端运行 `ioreg -p IODeviceTree -n chosen -r -l` 查看 `system-firmware-version`（项目版本及提交号）和 `firmware-version`（DarwinBoot、UEFI 的钉住提交）。运行 `uname -v` 查看 XNU 的项目版本及作者。项目 kext 和相机 App 的 Info.plist 同样带项目版本及版权。

本目录的 `VERSION` 记录项目版本、提交号和 UTC 构建日期；`NOTICE`、`LICENSE`、`LICENSES`、`components` 保存项目与组件的声明和许可。源码构建可用 `SOURCE_DATE_EPOCH` 固定构建日期。

升级请从项目地址获取目标版本，按该版本 BUILD 文档构建，再按安装文档更新共存安装。保留自己的 Data 数据；仅替换启动载荷不会自动更新已存在 Data 卷中的本目录或 App，应同时应用新 Data 种子中的项目文件。不要用本目录的版本代替对当前载入内核的检查。
