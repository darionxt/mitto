# mitto

A Python library whose HTTP traffic matches real Chrome, built on Chromium's own network stack. Read `CONTEXT.md` for the vocabulary, `docs/adr/` for decisions and `docs/roadmap.md` for the plan.

## Project rules

- C++ follows the Chromium C++ style guide and `styleguide/c++/c++-features.md` (ADR-0002). Generic C++ guidelines that conflict with them do not apply.
- Python targets 3.12+, uses ruff for linting and formatting, and type-checks strictly.
- A file that ports Chromium's code names each file it comes from on an `Upstream:` line and starts with those files' notices, which `tools/upstream_notices.py` records and writes, and `THIRD_PARTY_NOTICES` holds each of those notices that is not The Chromium Authors', which `tools/workspace/notices.py ported` writes (`docs/building.md`, "The files mitto ports" and "Notices of ported code").
- A change that callers will notice says so in a file of its own, named after its branch, such as `changelog.d/frame-storage.md` for `feat/frame-storage`, and not in `CHANGELOG.md`, which the release gathers the files into (`docs/releasing.md`, "What changes for callers").

## Agent skills

### Issue tracker

Issues live in GitHub Issues for darionxt/mitto, managed via the `gh` CLI. See `docs/agents/issue-tracker.md`.

### Triage labels

Default five-role vocabulary (`needs-triage`, `needs-info`, `ready-for-agent`, `ready-for-human`, `wontfix`). See `docs/agents/triage-labels.md`.

### Domain docs

Single-context: one `CONTEXT.md` + `docs/adr/` at the repo root. See `docs/agents/domain.md`.
