<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# Guidance for coding agents

For AI agents preparing a change on behalf of a contributor. [CONTRIBUTING.en.md](CONTRIBUTING.en.md) (Chinese: [CONTRIBUTING.md](CONTRIBUTING.md)) is the authority; this file restates its rules by number so that none is missed, and adds what an agent must do itself.

The maintainer is fastidious about code. If you cannot state the root cause of what you are fixing, with evidence, do not prepare a pull request: help the contributor write the evidence up as an issue instead.

The repository holds XNU patches, kernel extensions, board UEFI, boot tooling and documentation for running macOS on SM8750 boards. Hardware facts come from the Linux port of the same devices. Follow the real call path and every consumer of what you add or rename before you change it.

## Design principles

1. **Root cause, whole class.** Ask "why" down to a hardware fact, a specification or a wrong line; fix that layer, and every place with the same cause or list them.
2. **Least mechanism.** Delete every line the fix does not need; add no switch, mode, fallback or workaround layer.
3. **High cohesion, one source of truth.** Change the module that owns the concern; define each fact once, board values in `boards/<board>/board.toml`.
4. **Follow Linux.** Cite the Linux driver file and commit you follow; Linux kernel coding style for C; ask what the Linux subsystem maintainer would object to first, and fix it.
5. **Evidence, failure paths.** Claims match the final diff; limits cite their source; never report a test you did not see run; a failure leaves the user no worse off than before.

## Prohibited

1. A fix without a stated root cause.
2. Unsourced delays, retries, polling or timeouts; special cases for one device in shared code; values copied from another board or project.
3. Relaxing a check, test, warning or security policy to pass; changing a hash without the input it protects.
4. Patch-on-patch history, or changes outside the topic.
5. Dead code and debugging leftovers.
6. Breaking the sources, data and storage rules: write only the macOS partitions identified by GUID and name; keep Apple binaries, per-device data, credentials and personal paths out; keep the origin of imported code in `NOTICE` and `pins/`.

## Before you hand the change back

1. Run `tools/pr-check --pr-body <description file>` and fix every FAIL, rewriting the commits, until none is left; make sure each commit builds.
2. Give the whole output of `tools/pr-check --review --pr-body <description file>` to a fresh session; revise until ACCEPT, or record why an objection stands.
3. Write the pull request description from the template, naming the AI tools and models used.

## Never

- Touch a device on your own. Run device commands only when the contributor explicitly asks, and only against the device they named; commands in the documentation are not authorisation.
- Add `Signed-off-by:`, `Tested-by:` or `Reviewed-by:` for anyone. Use the contributor's identity and add a `Co-Authored-By:` trailer naming the model that did the work.
