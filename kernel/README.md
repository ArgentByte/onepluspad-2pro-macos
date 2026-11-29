<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# 内核

[English](README.en.md)

此目录以 Apple 公开 XNU 源码上的补丁序列提供 SM8750 原生启动支持。独立内核扩展在 [drivers](../drivers)。

## 布局

`patches/<XNU 版本>/series` 定义完整应用顺序，`local/` 存放本项目追加改动，`config/` 存放配置片段。导入补丁保留作者、日期、说明及标明仓库和提交的 `Origin:`。XNU 版本与来源见 [kernel.lock.toml](../pins/kernel.lock.toml)。

## 修改内核

在项目根目录运行 `tools/xnu-tree sync <dir>`，生成每个补丁对应一个提交的派生 Git 树。在派生树修改、提交后，用 `tools/xnu-tree export <dir>` 导出。这里的补丁序列是权威，检出树可重新生成。XNU 衍生补丁使用 APSL-2.0。

## 钉住的导入

`series` 列出完整的顺序。以 `@` 开头的条目引用锁文件中的 URL 和 SHA-256。原始补丁在仓外缓存，保留内容和归属，包括旧上游构建文件。缺少邮箱的原始邮件保留作者名，以锁文件登记的占位地址表示；普通 diff 的归属也记在锁文件。导出不改固定的导入补丁，新增修改追加为本地提交。

`--cache <dir>` 指定补丁缓存，`--reference <git-dir>` 从现有 Git 树获取固定的 Apple 提交。
