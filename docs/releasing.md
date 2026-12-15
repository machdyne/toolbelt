# Releasing

Releases are made by GitHub Actions (`.github/workflows/ci.yml`): it runs
the host tests, builds every board in `boards/`, runs the emulator tests on
each, and only then publishes. Nothing is built by hand.

## Making a release

1. **Set the version** in `CMakeLists.txt` (`set(TB_VERSION 1.2)`) and add
   a `## 1.2` section to `CHANGELOG.md`; push to `main` and wait for its run
   under **Actions → ci** to go green.
2. **Release it:** **Actions → ci → Run workflow**, branch `main`, version
   `v1.2` (the same number, with a `v`), **Run workflow**.

In a few minutes the release appears under **Releases**, tagged on the
commit that was built. It has:

| File | |
|---|---|
| `toolbelt-BOARD.uf2` | the installer, one per board |
| `toolbelt-BOARD-NM.uf2` | Toolbelt alone for an N MB flash, to update a board that has it already |
| `SHA256SUMS` | their checksums |

and notes: this version's section of `CHANGELOG.md`, a table of the
boards, then the commits since the last release (GitHub's generated notes).

**Instead of Run workflow**, either of these works too:

- `git tag v1.2 && git push origin v1.2`;
- **Releases → Draft a new release** with a new tag `v1.2`: the workflow
  adds the files to that release and publishes it (a draft is seen only by
  the repository's members until then).

## When it stops

- **"the release is v1.2 but CMakeLists.txt says TB_VERSION 1.1"**: the
  version and the tag must match. Fix one, push, release again.
- **a test or a board fails**: nothing is published. The run's log says
  which.
- **a permissions error** when publishing: **Settings → Actions → General →
  Workflow permissions** must allow "Read and write" (an organisation
  setting can override the workflow's own request).

A release is fixed by deleting it and its tag (Releases page) and releasing
the same version again.

## A new board in a release

Nothing to do: CI builds every `boards/*.cmake`, and the release takes
whatever was built. A board whose build or emulator test fails stops the
release, so a new board file is checked before it ships.

## The Pico SDK

The workflow builds with the Pico SDK 2.1.0, pinned by commit
(`PICO_SDK_COMMIT`). A newer SDK is a deliberate change: update both values,
and check the emulator tests and a board before releasing.
