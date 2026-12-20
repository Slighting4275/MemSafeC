# Sealed local evidence

The approved location is the GD31 validation worktree. Use [the replay procedure](review.md) with [the SHA-256 manifest](packages.sha256). All four artifacts remain local.

| Artifact | Path under build | SHA-256 |
|---|---|---|
| Source | safec23-05852bd9ab0e5856368682ff666569d252bcc284.tar.gz | `7e8ab433a572ffa2c1d58d92b0c3600be42d2bd1996ea57eeb11155cc5a293e0` |
| Original review | final/msc024-review-05852bd.tar.gz | `e970228c7e91b9f50fd9a2a39c0db86a3b3d4b0c5372d1b326db3527b89fbca1` |
| Compact review | compact/final/msc024-review-05852bd.tar.gz | `48818663e02cefa096abf84b47d76c1c20c531407ad2e0b93c9986c4ed8a1e72` |
| Hardware | final/hardware-05852bd.tar.gz | `365726deae218d0cc4e1676790c587864e8c75e8f2520e31073efc72b4dce341` |

The implementation worktree is memsafec-msc024-bindgen-heap-logic on verification/msc024-bindgen-heap-logic. Four detached worktrees use memsafec-msc024-gd31- followed by validation, test, legacy and aliases. All five are under the local src directory. The two extracted-source builds are under build/B and build/C in validation. The review histories contain restricted evidence. Only permitted aggregate and file identity records belong in the repository.
