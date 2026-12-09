# Repository instructions

## Start with the shared context

- Read [PROJECT_CONTEXT.md](PROJECT_CONTEXT.md), [CHANGELOG.md](CHANGELOG.md), and [docs/task_status.md](docs/task_status.md) before implementation. Confirm the current branch and revision with Git. Use the repository source and public headers to resolve stale context.
- Read [req.md](req.md) for architecture and [rule_coding/rule.md](rule_coding/rule.md) for the project's C++ naming conventions. Use [docs/build-commands.md](docs/build-commands.md) for build and verification commands.

## Preserve the design

- Keep the SDK independently buildable from Qt. Keep CEF lifecycle and request adaptation separate from security policies. Use the installed SDK package for standalone host apps.
- Preserve the public C ABI, opaque handle ownership, initialization-thread requirements, and close/release/shutdown order. Keep AdBlock snapshot replacement atomic and validate rule files before publishing them.
- Add future policies through the relevant SDK module and CEF callback. Preserve existing behavior unless the task calls for a change.

## Update the handoff after every implementation task

Before marking **each implementation task** complete, update all three tracked files:

1. [PROJECT_CONTEXT.md](PROJECT_CONTEXT.md) — Record relevant changes to behavior, structure, build instructions, constraints, and recent work. Refresh the reviewed branch and application revision. If the change is still uncommitted, state that the recorded revision is the baseline for the pending change.
2. [CHANGELOG.md](CHANGELOG.md) — Add a concise entry under `Unreleased` describing the change and its impact for users or developers.
3. [docs/task_status.md](docs/task_status.md) — Record what was completed, what was verified, any blocked or untested checks, and the actionable next step. Specify whether a check used a fresh SDK or an existing installed package.

Review these updates against the source and verification results. Include the handoff documents with related changes when a commit is requested. Share the completed commit SHA with ChatGPT or Codex IDE so the receiving session can use the same snapshot. Include only shareable context and keep credentials, tokens, private keys, and sensitive logs out of repository documents and handoff excerpts.
