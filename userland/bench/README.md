<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
[English](README.en.md)

`erhai-bench cpu 5 8` 先跑单线程、再跑八线程，输出整数依赖链的百万次迭代/秒，数值越大越好。这是微基准，不是综合 CPU 得分。线程统一起跑，打印 checksum 防止编译器删除工作。

在项目钉住的构建容器内运行 `python3 userland/bench/build.py OUTPUT`；设置 `MACOS_SDK`、`LD`（项目 darwin-ld）、`SIGNER`（rcodesign）。Linux 目标需要 aarch64 glibc 头文件和链接库，Clang 从 `/usr` 的交叉 GCC 工具链读取。输出 macOS arm64e、Linux aarch64 及 `cdhash.txt`；把该 SHA-256 CodeDirectory 的 20 字节摘要交给现有 `trust_bundle`，与原信任清单合并。两平台均用 Clang 21、`-O2`。Ubuntu 本机也可 `gcc -O2 -pthread erhai-bench.c -o erhai-bench`，但 GCC 与 Clang 结果不应混为同编译器对比。

`erhai-bench freq` 读取 PianoThermal 的 SCMI 读回档位或 Linux cpufreq sysfs。这些是固件报告的档位，不是周期计数器测出的瞬时频率。

PianoThermal 的 `kern.erhai_cpu.mode`：0 恢复启动档，1 固定档，2 负载 governor（默认）。`fixed0_khz`、`fixed1_khz` 选择固定频率；`cap0_khz`、`cap1_khz` 限上限。0 表示固件最高档；非零向下取可用档位，低于最低档时取最低档。所有模式保留温度保护。配置下一次采样生效，通常 100 ms，若固件要求更长间隔则遵守固件值。

默认 governor 按每簇的 CPU 需求调频。需求取两者中较大的一个：每核 100 ms 窗口的忙碌率，以及跟随线程的利用率。后者来自调度器的上下文切换回调，按 32 ms 半衰期衰减，做法同 Linux PELT；线程换核时利用率跟着走，所以在几个核之间迁移的单线程不会被误判为不忙。目标利用率 80%，达到 90% 时直接请求固件最高档，空闲时取最低档；没有电池模式限频、持续档上限或延迟降档。100 ms 和负载阈值是可调整的软件策略，不是硬件额定值。最高档来自本机 SCMI 表；固件仍可施加硬件保护。`ioreg -r -n PianoThermal -l` 可读回每档停留时间（`cpu<d>-residency-ms`）、每核忙碌格数（`cpu-busy-ticks`）和跟随线程抬高档位的次数（`cpu<d>-task-raised-samples`）。

`erhai-bench frames 10` 在 macOS 读取 NativeGopDisplay 的 `frames-shown` 增量，需显示驱动导出该累计属性；没有属性时明确失败。它对应真正提交到显示硬件的新内容：DPU 目标在 vsync 锁存成功，或全部复制线程完成向面板缓冲的写入；切回面板缓冲时还须确认目标锁存。重复刷新、未锁存的原目标重显、未完成任务及失败复制不计数；成功重试只计一次。它不是完整面板扫描结束的计数，不能用 vblank 数代替。在 Linux 输出 DRM trace 命令：按同一 CRTC 统计 vblank 和 page-flip 交付；vblank 只是刷新节拍，交付计数也必须确认桌面合成器在请求事件。

比较时固定分辨率、刷新率、供电、温度起点、线程数、工具版本和操作脚本；每种配置至少三次，保留每次结果并报告中位数。先测 mode=0，再测 mode=2，最后用相同二进制工作负载测 Ubuntu；另记温度及频率读回。帧数在相同操作时间窗内独立测，不与 CPU 压力测试同时跑。
