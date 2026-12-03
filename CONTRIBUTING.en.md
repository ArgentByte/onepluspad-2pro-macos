<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# Contributing

[中文](CONTRIBUTING.md)

## What the maintainer expects

This project's maintainer is fastidious about code. Every merged line has to survive questioning: which problem's root cause does it remove? Could it be smaller? Is each fact stated in exactly one place? Would a Linux subsystem maintainer take it?

We would rather ship a fix one release later than merge a patch that works around a problem: ten lines that remove a root cause beat five hundred that seem to work for reasons nobody can state. The principles below govern the result and its evidence, not your method or your tools. You may depart from a principle if you say why; the prohibitions have no exceptions. If you cannot state the root cause, an issue with your evidence helps more than a pull request.

## Design principles

1. **Root cause, whole class.** Question the symptom the Socratic way, asking "why" until you reach a hardware fact, a clause of a specification or a wrong line of code, and fix it at that layer. Fix the other places with the same cause too, or list them in the pull request.
2. **Least mechanism.** Apply Occam's razor: delete every line without which the fix still holds. Add no switch, option, mode or fallback layer the problem does not need, and never pad over a bug with another layer. The history should read as if you got it right the first time.
3. **High cohesion, one source of truth.** Put the change in the module that owns the concern; a caller does not make up for a callee's defect. Define every fact (board parameter, constant, table, policy) once; elsewhere, refer to it or derive it.
4. **Follow Linux.** The Linux driver of this device is the specification of hardware behaviour: cite the file and the commit, in the file header of a driver written after one. A departure states its hardware reason. C follows the Linux kernel coding style, other languages the file they are in; comments say why. Before you submit, ask what the maintainer of the matching Linux subsystem list would raise first, three points, and revise until they would take it.
5. **Evidence, failure paths.** Statements match the final diff; every limit, threshold and timeout cites its source; a test statement names the build, the scenario and the result, and a test that did not run is not reported. When the new code fails or the hardware is absent, the user is no worse off than before the change.

## Prohibited

1. A fix without a stated root cause. Open an issue with your evidence instead.
2. Delays, retries, polling or longer timeouts without a hardware or protocol source; special cases for one device in shared code; parameters copied from another board or another project.
3. Disabling or relaxing a check, test, assertion, compiler warning or security policy to make something pass; changing a hash without the input it protects.
4. Patch-on-patch history (a later commit changing lines an earlier one added, "address review" commits) and changes outside the topic: reformatting, renaming, refactoring.
5. Dead code and debugging leftovers: commented-out code, `#if 0`, switches reserved "for later", debug logging left on.
6. Breaking any rule under "Sources, data and storage" below.

## Where changes go

| Change | Location |
| --- | --- |
| XNU changes | one patch in `kernel/patches/<xnu version>/` and one line in its `series` |
| Drivers for SoC hardware | `drivers/soc/` |
| Drivers for parts on one board only | `drivers/board/<board>/` |
| Fixed addresses, GPIOs, buses, voltages, timings | `boards/<board>/board.toml`, not constants in shared code |
| New external inputs | `pins/`, with the URL, version and SHA-256 |

## Form of a contribution

1. **One topic per pull request**, based on the latest `main`. Open an issue to agree the design before a large change (about 300 or more changed lines outside tests, or more than two modules).
2. **Each commit is one logical change** that builds on its own. Commit messages are in English: a subject `area: summary` of at most 80 characters, and a body that says why.
3. **Commit under your own identity.** A change written by an AI model carries a `Co-Authored-By:` trailer naming the model; the pull request names the tools and models used. Never add `Signed-off-by:`, `Tested-by:` or `Reviewed-by:` for anyone.
4. **Every file has an SPDX identifier**, in the file or in a `.license` file next to it.

## Sources, data and storage

1. **Hardware parameters have a source**: stock firmware, a named commit of a Linux driver, or a datasheet. They must hold for every memory size of the board.
2. **Imported code** keeps its authors, dates, messages and licence, adds an `Origin:` line with the source repository and commit, and is recorded in `NOTICE` and `pins/`. Local changes go in separate commits.
3. **Stock firmware** shared by the model may go under `firmware/vendor/`, with the stock image, member path, SHA-256 and licence information.
4. **Never in commits, issues, pull requests or attachments**: Apple restore image members, kernel collections, system volumes and boot images containing them; serial numbers, wireless addresses, per-device calibration and identifiers; credentials, private keys, personal paths and session logs. Scripts that obtain such inputs locally are welcome.
5. **Storage safety.** Code that can write internal storage accepts only the macOS partitions: Apple APFS type GUID and the name `macos_root` or `macos_data`. Everything else is refused at run time, and default drivers do not enable writing. Host install tools may lay out the dedicated `macos_esp` after checking its EFI type GUID and name; boot partitions are handled by the explicit coexistence install flow. The standalone host installer, after the user passes `--erase-android` explicitly and host backups are complete, may adjust userdata and the Linux/macOS partitions after it in the GPT according to the known layout, erase userdata/metadata and write boot_a; only when restoring the stock triplet may it write init_boot_a and vendor_boot_a. All other partitions stay read-only.

## Before you submit

1. **The hard checks pass.** Run `tools/pr-check --pr-body <description file>` and fix every FAIL, rewriting the commits, until none is left. It runs each commit's affected host tests (`tests/host-tests.toml`) and checks the commit messages, `git diff --check`, SPDX, the Chinese and English document pairs, the description against the template, and leftovers such as `#if 0` or removed assertions. Its CHECK lines (a delay with no cited source, lines a later commit rewrites, and the like) do not fail; the self-review judges them. Each commit must also build with `tools/build`. Every pull request runs the same checker in CI.
2. **Adversarial self-review.** Open a new session without the context in which the code was written, preferably with a stronger model or one from another vendor. Give it the whole output of `tools/pr-check --review --pr-body <description file>`: the sections "What the maintainer expects", "Design principles" and "Prohibited" of this file, the [review prompt](.github/review-prompt.md), the description, the CHECK lines, the commits and the diff. On REVISE or REJECT, revise and review again in a new session until ACCEPT, or state in the pull request, objection by objection, why you did not change it.
3. **The pull request description states** the symptom, the root cause and its evidence; the layer changed and the other places with the same cause; the Linux driver followed; the self-review verdict; the validation (build, scenario, result) and what was not tested.

Testing on a device is yours to do. Nothing in this repository's documentation authorises a tool or agent to flash, wipe or reboot a device.

## How the maintainer handles pull requests

- A pull request that fails the hard checks, leaves the description empty or states no root cause is closed without a line-by-line review. You are welcome to reopen it once it is fixed.
- When the evidence is valuable but the code is not acceptable, the maintainer rewrites the fix at the root cause, credits you with `Reported-by:` or `Suggested-by:`, and says so in the pull request.
- An issue with only evidence (logs, register readings, steps to reproduce) is a good contribution too.
