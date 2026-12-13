# CLAUDE.md

The project's rules, build and test commands live in [`AGENTS.md`](AGENTS.md),
shared by every coding agent. Read it first; this file only adds where the
project's knowledge and open work are kept.

- [`HANDOFF.md`](HANDOFF.md): what is known, what proves it, open questions
  (permanent numbers `6.x`, never renumbered) and next steps. Replace a
  paragraph that stopped being true with what holds now and a short note on
  why it changed.
- Beads (`bd`): one bead per piece of open work, pointing to its evidence in
  `HANDOFF.md`. Start with `bd ready`. See "Beads" in `AGENTS.md` for the
  rules (export before committing, no Dolt remote, no `bd remember`).
- [`docs/TODO.md`](docs/TODO.md): the public roadmap only, no checklists.
