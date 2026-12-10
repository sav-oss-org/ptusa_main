---
name: multiagent-pipeline
description: Run the ptusa_main issue-to-PR pipeline as a bounded
  multi-agent loop. Claim eligible issues, spawn one sub-agent per issue
  through to an open PR, answer review threads, and watch CI. Use when
  asked to "run the pipeline", "process issues with agents", or a
  "conveyor tick".
---

# Multi-agent issue pipeline

GitHub is the state machine. Agents tick and exit; no resident daemons.
One tick = one pass over every active process, then report and exit.

## Label protocol

The labels below already exist in `sav-oss-org/ptusa_main`; create
them only where they are missing:

- `agent:ok` — triaged by a maintainer as agent-suitable.
- `agent:claimed` — an active pipeline process; its PR is linked in a
  comment on the issue.
- `agent:done` — set on the PR once its process is handed off: CI is
  green, review threads are answered, and human review is pending.
  The pipeline does not touch such a PR until a human reacts (new
  review threads, a request, or regressed checks).
- `agent:needs-input` — escalated; a human must act before continuing.

A process holds `agent:claimed` only while it needs agent work: the
pipeline removes the label when the PR is handed off to human review
(then the PR carries `agent:done`) or the issue escalates to
`agent:needs-input`. `agent:done` PRs are idle; they do not occupy a
concurrency slot.

Concurrency limit: at most **5** issues with `agent:claimed`. Never
claim an issue that is assigned to a human, already linked to an open
non-agent PR, missing `agent:ok`, or carrying `agent:needs-input`;
escalation keeps `agent:ok`, so only an explicit human action
(removing `agent:needs-input`) makes an issue claimable again. Once
a machine account such as
`ptusa-bot` exists, the claim signal may move from the
`agent:claimed` label to assigning the issue to the bot; eligibility
(`agent:ok`) and escalation (`agent:needs-input`) stay labels.

The same conventions are documented for humans in
`docs/CONTRIBUTING.md` (sections "Branch Names" and "Issue Types and
Labels").

## Tick procedure

Before touching anything, take the tick lock: `mkdir -p ../ptusa-wt`,
then `mkdir ../ptusa-wt/tick.lock`. It serializes the whole tick -
replies, pushes, re-labels, claiming - not just claiming; remove it
on exit. Transient coordination, not state. Ticks run on one
machine, so a local lock suffices. The holder writes its start UTC
epoch to `tick.lock/owner`; a lock whose epoch is older than 30
minutes is stale and may be removed and retaken, so a killed tick
cannot block later ones.

1. Sync: `git fetch sav-oss-org master --quiet`. The remote name
   `sav-oss-org` is the upstream
   `https://github.com/sav-oss-org/ptusa_main.git`; create it during
   clone setup when missing (`git remote add sav-oss-org <url>`);
   `origin` stays the maintainer fork.
2. Advance every `agent:claimed` process exactly one step:
   - PR has failing checks: if the same check already failed with the
     same cause before, do not retry; if it is unrelated to the diff,
     report it as infra; otherwise diagnose and push a fix. Max 3
     attempts per check, then `agent:needs-input`. The count comes
     from GitHub, not local files: earlier failed runs of the same
     check with the same cause under previous heads of the PR.
   - PR has unaddressed review threads: reply in each thread and push
     fixes. Max 3 rounds per thread (earlier agent replies in that
     thread), then `agent:needs-input` and a mention of the
     reviewer. Never resolve a thread opened by a human.
   - PR is green with open threads answered: add `agent:done` to the
     PR once, remove `agent:claimed` to free the slot, and stop
     touching it; merging is humans only. Post a "ready for human
     review" comment only when it carries extra context worth
     explaining.
3. Advance handed-off processes: for every open PR labeled
   `agent:done`, if a human opened new review threads, submitted a
   `CHANGES_REQUESTED` review, or required checks turned red, take
   the PR back: remove `agent:done`, apply `agent:claimed` to the
   linked issue (no eligibility re-checks), and let the next tick
   advance it like any claimed process. Reactivation occupies a
   slot, so it obeys the limit of 5: when all slots are busy, leave
   `agent:done` in place; the trigger persists and a later tick
   retries.
4. Claiming runs under the tick lock taken before step 2 (GitHub has
   no atomic label compare-and-set). While holding it, take the
   oldest unclaimed
   `agent:ok` issue. Before claiming, verify no human already works
   on it: no assignees, no entry in
   `closedByPullRequestsReferences` pointing at an open PR, and no
   open PR body mentioning `#<issue>` (`gh pr list --state open`).
   Claim only then: label it `agent:claimed`, and spawn one sub-agent
   with the full contract below. If the worktree creation or the
   spawn fails, release the claim (remove `agent:claimed`) before
   the tick exits; a repeated failure becomes `agent:needs-input`
   with a report, so no slot leaks.
5. Print a summary table (issue, PR, state, next action) and exit.

## Working copies

Claimed work runs in a dedicated linked worktree, never in the main
checkout:

```bash
git worktree add ../ptusa-wt/wt-<issue> -b <prefix>_<slug> \
    sav-oss-org/master
git -C ../ptusa-wt/wt-<issue> submodule update --init --recursive
```

Each worktree builds into its own `bin/build/...` because the CMake
presets bind the binary directory to the source directory: parallel
builds cannot clobber each other, but they each pay a full build.
Therefore limit concurrent full builds to one or two, prefer
sub-agent phases that do not compile at all, and remove finished
worktrees with `git worktree remove` plus `git worktree prune`.
Sharing compiled objects across worktrees via ccache needs
`base_dir` set to the common `../ptusa-wt` root: treat that as an
experiment and measure before relying on it.

## Issue-agent contract

Include all of this in the sub-agent prompt:

- Timing bookends: the prompt carries the absolute worktree path,
  the sub-agent exports `WT` to it before any other action, and the
  first action is `date -u +%s > "$WT/.agent_start"`; the final
  report must include wall-clock runtime computed from it.
- Read `AGENTS.md`, `docs/CONTRIBUTING.md`, and
  `.github/copilot-instructions.md` before coding.
- One issue, one branch (snake_case), one focused PR into
  `sav-oss-org/ptusa_main:master` from the configured fork. Issue kind
  is decided in order: native issue type (`issueType`, the intended
  canonical source, not yet populated on older issues), then labels
  (`bug`, `enhancement`), then the template title prefix (`[BUG]:`,
  `[FEATURE]:`, `[DEVICE]:`) as mirror and fallback; the title-only
  submarkers `[DEVICE]` and `[DISCUSSION]` (the latter means humans
  only) have no type or label equivalent yet. Branch prefixes are a
  closed set, mapped from the issue kind and the commit verb: `fix_`
  (`bug`), `add_`
  (`enhancement`, `[DEVICE]`, new devices as `add_device_<name>`),
  `remove_`, `refactor_`, `ci_` (CI and test infrastructure), `docs_`.
  A `Task` takes its prefix from the verb of the change (typically
  `fix_`, `add_`, or `refactor_`); when the verb is unclear, treat
  the issue as needing maintainer input instead of guessing.
  Never use Conventional Branch slashes (`feat/`, `fix/`);
  `dependabot/*` belongs to the bot. Do not confuse the `bug` label
  (issues) with the `bugfix` label (PR kind).
- House style: C++17, brace initialization, 80-column lines. Verify the
  project style skills when touching C++ or commits. The prefix and
  classification rules above are documented in `docs/CONTRIBUTING.md`;
  read them from the file, this contract is only a summary.
- Commits follow the house commit policy: imperative subject within 50
  characters, body wrapped at 72, AI provenance trailers verbatim and
  never wrapped.
- The PR body starts with the AI-assistance marker, states scope, risk,
  and validation, and links the issue.
- The PR itself must carry an issue type (`Task`, `Bug`, or
  `Feature`) that mirrors the linked issue's type, set right
  after opening the PR:
  `gh api -X PATCH repos/sav-oss-org/ptusa_main/issues/<PR_N>
  -f type=<TypeName>`. GitHub has no `--type` flag for `gh pr
  create` and no GraphQL field for a PR issue type, so the
  REST issues endpoint is the only supported way; confirm the
  change with a `GET` on the same path (`.type.name`).
- Once the PR is open, comment the PR URL on the issue
  (`gh issue comment <issue> --repo sav-oss-org/ptusa_main --body
  "<pr-url> plus the AI footer below"`): that comment is the claim
  signal the label protocol promises.
- Request the issue author as a reviewer on the PR
  (`gh pr edit <PR> --repo sav-oss-org/ptusa_main --add-reviewer
  <issue-author>`), so the reporter verifies the fix against the
  reported problem; skip it when the issue author is the PR author.
- Every GitHub post an agent writes under the maintainer account
  (issue/PR comments, review-thread replies) must end with its own
  final line: `🤖 Posted with AI assistance (<agent-name>)` naming
  the executing agent (`Zed agent` for Zed). Bodies
  of issues and PRs keep using the opening `🤖 Generated with AI
  assistance` instead; never hide the maintainer's identity in prose.
- Forbidden without a human decision: merging, approving, resolving
  human threads, touching `deps/` submodules, adding labels beyond
  the documented `agent:*` pipeline-state transitions above,
  `git commit --amend` of pushed commits, force-push. Editing
  workflows or CI files is allowed only for a claimed `ci_` issue,
  only within its stated scope, and never to job permissions,
  secrets, or the trusted-author CI gate.
- Verification is scoped: prefer targeted `ctest -R` runs from the
  build directory; full builds only when the change needs them and the
  user allowed builds.
- If the task cannot be decided from repository docs and code, stop
  with the line `NEEDS-HUMAN: <question>` instead of guessing. The
  tick then hands the process to a human: label `agent:needs-input`,
  remove `agent:claimed` to free the slot, and post the question as
  an issue comment with the AI footer.

## Review replies

- Reply to each inline thread with the concrete fix or the verified
  reason for disagreeing, citing the command and result. No generic
  agreement.
- Match the reviewer's language. Keep code pushes in the same PR.

## Stop conditions

- 5 processes claimed: do not claim more; advance and report only.
- The same tick step fails 3 ticks in a row for one process: label
  `agent:needs-input` and report. The counter is the number of
  earlier `pipeline: <step> failed (<cause>)` report comments for
  that step on the issue, so it survives a tick restart.
- Infra or flaky-external failures: report once, then hand the
  process to a human (`agent:needs-input`, `agent:claimed` removed),
  never loop; a human re-includes it by clearing the label.

## Command reference

```bash
gh issue list --repo sav-oss-org/ptusa_main --label agent:ok \
  --json number,title --jq '.[] | "#\(.number) \(.title)"'
gh issue edit N --repo sav-oss-org/ptusa_main --add-label agent:claimed
gh pr edit N --repo sav-oss-org/ptusa_main --add-label agent:done
gh pr edit N --repo sav-oss-org/ptusa_main --remove-label agent:done
gh pr edit N --repo sav-oss-org/ptusa_main --add-reviewer <author>
gh pr list --repo sav-oss-org/ptusa_main --state open \
  --label agent:done --json number,title
gh pr checks N --repo sav-oss-org/ptusa_main
gh api repos/sav-oss-org/ptusa_main/pulls/N/comments \
  --jq '.[] | "\(.id) \(.path):\(.line) \(.user.login)"'
gh api -X PATCH repos/sav-oss-org/ptusa_main/issues/N \
  -f type=Task
gh api repos/sav-oss-org/ptusa_main/issues/N --jq .type.name
```

`N` is the issue number in `gh issue` commands and the PR number in
`gh pr` commands, `issues/N`, and `pulls/N` API paths. The
`issues/N` pair above sets and reads a PR's own issue type. All
state lives in GitHub labels, PR threads, and check results;
never in local files.

CI gotcha: required checks on fork PRs run the base branch's copy
of the workflow through `pull_request_target`, gated by trusted
author (see the build job condition in `cmake.yml`). A workflow
job added in a pull request therefore cannot run on its own PR;
new jobs must mirror that gate and check out the PR head sha.
