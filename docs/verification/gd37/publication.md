# Checking the development base and publication

Use these checks from a worktree containing the GD37 follow-up. No release, tag, fetch, push, merge or branch move is performed by the checks.

## Before development

~~~sh
git status --short --branch
git remote -v
make verify-gd37-base
make verify-gd37-base GD37_BASE=main
~~~

The default candidate is HEAD. The second check selects local main. A candidate must contain the published GD37 documentation commit `a358f5ce0c10b78ae3b0022c016f1ced618041fd`. Compare its tip and selected worktree paths. A missing commit or failed ancestry check stops selection. The historical floor only excludes older bases. For later work, also require the precise new base by running `git merge-base --is-ancestor "$required_commit" "$candidate"` and verify the selected tree's status. Use an isolated worktree at that commit. Preserve existing worktrees and uncommitted changes.

The original local main at `816f5e2ce0173539fd408f7c7c8276ead1ec77b3` was seven commits behind the GD37 publication. It fails the ancestry check by design. A local branch name alone cannot establish a remote tip.

## After an authorized publication

Record the intended full source commit and each independent wiki commit from the reviewed local histories. Verify the source is descended from both previously observed project tips. Keep private evidence, host paths and credential material out of public records. With authorization to contact both hosts, supply the three IDs to the read-only target.

~~~sh
make verify-gd37-publication SOURCE_TIP="$source" GITHUB_WIKI_TIP="$github_wiki" GITLAB_WIKI_TIP="$gitlab_wiki"
~~~

The [checker](../../../verification/gd37/qualification/publication.c) checks local ancestry, then queries each SSH destination with Git's symbolic HEAD lookup. It compares both branch and commit, reports all four outcomes and fails on any mismatch or unavailable host. Save the four successful rows with the publication record. Do not use the values returned by the query itself as the expected commits. This command is separate from all offline gates.

| Repository | Default branch | Historical GD37 publication |
| --- | --- | --- |
| GitHub MemSafeC | main | `a358f5ce0c10b78ae3b0022c016f1ced618041fd` |
| GitLab MemSafeC | main | `a358f5ce0c10b78ae3b0022c016f1ced618041fd` |
| GitHub wiki | master | `e997fe4179a00f0088f9d389769e3ab8eac2a3a0` |
| GitLab wiki | main | `fee0a8976ac80e3b0d45425ef4c6b3b08d9ec8fc` |

These are historical values. The follow-up tested the checker against local Git fixtures using file-only transport, including a mismatched wiki. No current remote state is asserted.
