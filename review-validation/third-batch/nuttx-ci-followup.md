# NuttX fork Actions follow-up

The fork's Actions page reported that GitHub had disabled inherited fork workflows. Repository Actions permissions already allowed actions. Re-enabling Actions and reopening the two existing draft PRs started their normal workflows.

The first hosted Lint runs compared against `origin/master`, the fork's older diverged default branch. Both failed on the unrelated upstream file `tools/parsecallstack.py`. The fork-only review base now sets Super-Linter's `DEFAULT_BRANCH` to the actual pull request base. The existing linters and changed-files mode are preserved. Hosted logs confirm that Super-Linter resolved `origin/review/wave3-ci`, and both corrected Lint runs passed.

## Current reviewed heads

| Draft | Previously verified fork head | Current fork head |
|---|---|---|
| [NuttX #15](https://github.com/yongkyuns/nuttx/pull/15) | `2cc030c277348e4ac6b158fb5639209d406b5004` | `8ea0fc42d5abb7f8e7da6260e5e6e79cb01b2dd9` |
| [NuttX #16](https://github.com/yongkyuns/nuttx/pull/16) | `8fd63817b961d9c964a24c9f793d69ca9b4d3d12` | `f4e126eff4b2e6dbaf1b0e73ea4758b65310c576` |

The fork-only base advanced from `0be7a78c7751efb27ee17b6e2f331c786ae0678d` to `984aa9276748512e2a9719e4bce74cca06636ef2`. Each draft contains one production commit relative to this base. The source file hashes match the original hardware-tested blobs in [cases.json](cases.json), and the pull request merge trees contain only their corresponding C file changes relative to the new review base. The earlier [CI review mapping](ci-review.md) and [physical validation](README.md) therefore remain applicable. The fork-only CI base should be omitted when creating an eventual Apache submission. The fork default branch was untouched.

## Final hosted results

| Workflow | #15 | #16 |
|---|---|---|
| Lint | [Passed](https://github.com/yongkyuns/nuttx/actions/runs/50546693970) | [Passed](https://github.com/yongkyuns/nuttx/actions/runs/50546692345) |
| Bluetooth | [2 tests passed](https://github.com/yongkyuns/nuttx/actions/runs/50546693965) | [2 tests passed](https://github.com/yongkyuns/nuttx/actions/runs/50546692388) |
| Check | [Missing Signed-off-by only](https://github.com/yongkyuns/nuttx/actions/runs/50546694046) | [Missing Signed-off-by only](https://github.com/yongkyuns/nuttx/actions/runs/50546692396) |
| PR labeler | [Passed](https://github.com/yongkyuns/nuttx/actions/runs/50546693952) | [Passed](https://github.com/yongkyuns/nuttx/actions/runs/50546692463) |
| Build | [Skipped by draft gate](https://github.com/yongkyuns/nuttx/actions/runs/50546693990) | [Skipped by draft gate](https://github.com/yongkyuns/nuttx/actions/runs/50546692413) |
| MemBrowse | [Skipped](https://github.com/yongkyuns/nuttx/actions/runs/50546694007) | [Skipped](https://github.com/yongkyuns/nuttx/actions/runs/50546692470) |

Check used each actual draft head and the exact one-commit range. It ran the existing style, spelling, encoding and commit-message checks; the only reported error was missing human Signed-off-by. The mandatory DCO check remains enabled. A human contributor must sign the actual production commit before submission.

Both Bluetooth workflows built and ran against the exact PR merge source with companion Apps revision `88cbf7b8225c5a711d5b06995b4493555fcc1253` and BSWorld revision `bf94e2fcc0c876e244dafcea4fb0ea5ed3a1c157`. Both passed two integration tests. The earlier incorrect-baseline Lint runs are superseded by the results above.

The drafts remain in the user's fork. No Apache PRs were opened.
