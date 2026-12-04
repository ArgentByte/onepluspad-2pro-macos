<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# Ubuntu 和 macOS 的一次性选择

[English](README.en.md)

双系统的 `boot_a` 是共存入口：发布的 Ubuntu 内核及其原始 initramfs 和命令行，后面接 pmsg 选择器和 Erhai BootShim。默认启动 Ubuntu。若现有 pmsg 环中有有效的一次性 macOS 请求，选择器先清除并读回请求区域，再进入 BootShim 和板级 UEFI。无效记录、冲突记录或清除失败都走 Ubuntu。

入口由平板上的 Ubuntu 生成：主机只构建 macOS 那一半（入口文件），Ubuntu 内核包每次安装新内核时，由合成器用新内核和入口文件生成入口，再由 `erhai-switch` 写进切换存档和 `boot_a`。`boot_a` 始终只有 `erhai-switch` 一个写者。需要 Ubuntu 内核 v1.0.1 及以上：内核清单带 `"abl_display_handover": true`，表示内核保留引导程序留在显示供电轨上的电压；入口沿用引导程序的显示，没有这一项的内核在入口里会复位。

## 入口文件

在项目根目录构建，输入是生产配置的 ESP 加载器镜像：

```sh
tools/build desktop --inputs /path/to/inputs --output /path/to/build \
  --esp --persistent-data --reset-after 0
python3 tools/boot-build-coexist.py \
  --macos-image /path/to/build/boot-esp-persistent.img --output /path/to/macos-entry.bin
```

入口文件含选择器、ESP 加载器的 BootShim，以及合成所需的板级值：引导程序的装载窗口、splash 帧缓冲和 `boot_a` 容量。选择器只编译一次：它在 Linux Image 中的位置、到 BootShim 的距离、Linux 原来的第一条跳转和 Image 长度都写在它的 `ERHSEL01` 参数块里，由合成器填写。从任何合成出的入口都能还原出原始 Linux Image。用安装包装双系统时，入口文件就是安装包里的 `macos-entry.bin`。

## 合成

`compose-coexist` 是 `erhai-switch-install-ubuntu-images` 的钩子，在新的一套 Ubuntu 镜像进入存档之前运行，参数是暂存目录和来源目录。它只用 Python 标准库和随仓的 Android avbtool，平板和构建主机都能运行。

- 没装入口文件：什么都不做。
- 暂存的 `boot.img` 是内核包发布的 boot：要求内核清单带上述标记；按清单核对 Linux Image、两个 ramdisk、设备树和命令行；让引导程序在设备树的 `/reserved-memory/splash_region` 找到启动画面显存：设备树已经保留这段显存时（v1.0.0 起的 `splash@fc800000`）把那个节点改成这个名字，否则新加一个，这段显存只保留一次；把选择器和 BootShim 接在 Image 之后，按解压后的长度检查装载窗口，内核用 gzip 压缩（引导程序把它解压到装载地址），生成 Android v2 镜像并检查容量；用 AVB 哈希尾部封装到 `boot_a` 的大小（算法 NONE，回滚元数据取自发布的 boot，salt 由载荷派生，同样的输入得到逐字节相同的镜像）；替换 `boot.img` 和 `SHA256SUMS` 中对应的一行。
- 暂存的 `boot.img` 已经是用同一内核合成的入口（从 `ubuntu.prev` 回滚）：原样保留。
- 其他情况拒绝并以非零状态退出，暂存目录不变，`erhai-switch-install-ubuntu-images` 随之停止，存档和 `boot_a` 保持原样。

内核升级时合成被拒，`erhai-kernel` 停在未配置完成的状态，apt 显示合成器给出的原因；平板继续用原来的内核和入口启动。

在构建主机上可以用发布的内核包检查合成结果：把包中 `/usr/lib/erhai/boot/<release>/` 的三个镜像和 `SHA256SUMS` 复制到一个目录，`meta.json` 复制为其中的 `kernel.json`，然后运行

```sh
python3 boot/select/compose-coexist /path/to/staging /path/to/release \
  --entry /path/to/macos-entry.bin --avbtool tools/build-support/avbtool.py
```

## 安装到平板

把构建用的这份仓库和入口文件拷到平板上，在平板的 Ubuntu 里、仓库根目录运行：

```sh
sudo boot/select/launcher/install /path/to/macos-entry.bin
```

它在应用菜单里加上“重启到 macOS”，把合成器、avbtool 和入口文件装到 `/usr/lib/erhai/coexist/`，在 `/usr/lib/erhai/switch/ubuntu-set.d/` 放钩子，解除早期版本对 `erhai-kernel` 设的固定，再对 Ubuntu 下次启动的内核运行一次内核包安装时的同一条命令 `erhai-switch-install-ubuntu-images /usr/lib/erhai/boot/<release>`，入口经同一条路生成并写进存档和 `boot_a`。那个内核还不带上述标记时，这一步不运行，原来的入口不动，升级 Ubuntu 内核时入口自动生成。换了新版本的入口文件，或者新版本改了合成器（更新记录会写明），再运行一次即可。

`sudo boot/select/launcher/install --uninstall` 删除菜单、钩子和 `/usr/lib/erhai/coexist/`，再运行同一条命令，存档和 `boot_a` 回到普通 Ubuntu。制作 Ubuntu 根文件系统时，可用 `make -C boot/select/launcher DESTDIR=/path/to/rootfs ENTRY=/path/to/macos-entry.bin install` 暂存这些文件，不运行最后一步。

## Ubuntu 应用菜单

当前本地桌面会话可以点击“重启到 macOS”。点击会立即请求重启，请先保存文件。Polkit 仅为此操作授权，helper 只接受零个参数。它运行 `tools/reboot-macos`：读取 live DT 的环尺寸，对 `/dev/pmsg0` 做一次写入并发起普通重启。复位后的下一次启动仍默认进入 Ubuntu。

在 Linux 构建主机可运行 `python3 boot/select/check-request.py` 检查实际 C 解码器的环相位、位翻转和一次性消费行为。
