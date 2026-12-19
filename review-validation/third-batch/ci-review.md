# Third-batch fork CI follow-up

The two original Apps workflows tried to fetch the fork's review branch from the Apache repositories. The corrected review branches use the actual draft head and base commit for Check, and pin the Bluetooth companion to the revision used in the Pico hardware campaign. The existing workflow jobs and mandatory commit-message checks remain in place.

## Reviewed source and draft commits

The CI-only commits are on `review/wave3-ci` in each fork.

| Repository | Original tested upstream base | Fork-only CI base |
|---|---|---|
| NuttX | `ea17c68998b07d616f6c62e484ae239403220265` | `0be7a78c7751efb27ee17b6e2f331c786ae0678d` |
| NuttX Apps | `88cbf7b8225c5a711d5b06995b4493555fcc1253` | `3f99f6cf51521234955e2aad27b972d4184fbfd6` |

| Draft | Original tested production commit | Current fork review head |
|---|---|---|
| [NuttX #15](https://github.com/yongkyuns/nuttx/pull/15) | `5aa666920df9e361a00dbed67f9457b0525bb5d7` | `2cc030c277348e4ac6b158fb5639209d406b5004` |
| [NuttX #16](https://github.com/yongkyuns/nuttx/pull/16) | `6ed9f06e506bcfb105276d061da3f81d914b44ec` | `8fd63817b961d9c964a24c9f793d69ca9b4d3d12` |
| [Apps #2](https://github.com/yongkyuns/nuttx-apps/pull/2) | `328a78c06ad44cd5e46eee30e6d4212cc89cbca9` | `35e1850493e8311646d05bfb03c778e1ff9b3d6e` |

Each rebased draft has exactly one production commit above its review base. Its production source blobs match [the original hardware-tested blobs](cases.json) byte-for-byte. All affected source files at the current Apache master revisions also match the recorded original source blobs. Full-file nxstyle passed again; the two NuttX files passed the pinned upstream codespell rules and UTF-8 conversion checks. The original physical test evidence remains applicable.

When preparing an external Apache PR, start from the actual Apache receiving branch and cherry-pick the single production commit, leaving the fork-only CI base behind. The human contributor must certify the commit with their own DCO sign-off.

## Hosted CI

| Check, exact Apps head `35e1850493e8311646d05bfb03c778e1ff9b3d6e` | Result |
|---|---|
| [Check](https://github.com/yongkyuns/nuttx-apps/actions/runs/50544714947) | Correct NuttX SHA and Apps head checked out, exact one-commit range checked. Only failure: missing human Signed-off-by. |
| [Bluetooth](https://github.com/yongkyuns/nuttx-apps/actions/runs/50544715527) | Pinned NuttX and BSWorld checkouts and build passed; 2 integration tests passed. |
| [Lint](https://github.com/yongkyuns/nuttx-apps/actions/runs/50544714977) | Passed. |
| [Build](https://github.com/yongkyuns/nuttx-apps/actions/runs/50544714944) | Skipped by the existing draft gate. |

The NuttX fork reported no GitHub Actions runs for either exact current draft head after reopening and updating the review branches. Their local style, spelling, encoding, hardware and reproducible test evidence is complete for the stated scope. Hosted CI remains unverified for those two drafts.

All three remain open draft PRs with one focused change each. None was submitted to Apache. The only demonstrated failing check after correcting checkout is the mandatory human sign-off.
