<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# 构建

[English](BUILD.en.md)

构建在 x86_64 Linux 上完成，不需要 Mac。所有输入都钉在 [`../pins/`](../pins/)；Apple 的文件由构建工具从 Apple 的服务器下载，不在本仓库里。

各部分的构建入口在 [`../tools/`](../tools/)。每条构建线落地时，对应的命令补在这里。
