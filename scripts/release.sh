#!/usr/bin/env bash
# Releases foo_musical_key in one command:
#
#   scripts/release.sh <version> [--dry-run] [--skip-foobar] [--no-watch] [--no-tone]
#
# Run it from WSL (or MSYS2) where git signs commits and tags with GPG; the
# Windows builds and tests run through PowerShell 7 (pwsh.exe / pwsh). Only
# relative paths are used, so it works wherever the repository is checked out.
#
# Steps, each reported on its own line (never redrawn, for screen readers):
#  1. Preconditions: version newer than the current one, on master, clean
#     working tree in sync with origin, tag not yet used, release notes under
#     "## [Unreleased]" in CHANGELOG.md.
#  2. Version bump in src/foo_musical_key.cpp and vcpkg.json; "Unreleased"
#     becomes "## [<version>] - <date>" in CHANGELOG.md.
#  3. Unit tests with a full rebuild (x64, x86), packaging, and the checks in
#     throwaway foobar2000 installs (start foobar2000 minimised; skip with
#     --skip-foobar).
#  4. Signed commit "chore(release): v<version>" and signed tag v<version>,
#     pushed together (atomic); the release workflow then builds and publishes.
#  5. Waits for the release workflow and checks the GitHub release has the
#     .fb2k-component (skip with --no-watch).
# --dry-run runs every check on the current code and changes nothing.
# Ends with a high tone on success, a low tone on failure.

set -euo pipefail

usage() { echo "usage: scripts/release.sh <version> [--dry-run] [--skip-foobar] [--no-watch] [--no-tone]" >&2; exit 2; }

version=""
dry_run=0; skip_foobar=0; watch=1; tone=1
for arg in "$@"; do
    case "$arg" in
        --dry-run) dry_run=1 ;;
        --skip-foobar) skip_foobar=1 ;;
        --no-watch) watch=0 ;;
        --no-tone) tone=0 ;;
        -*) usage ;;
        *) [[ -z "$version" ]] || usage; version="$arg" ;;
    esac
done
[[ -n "$version" ]] || usage

cd "$(dirname "$0")/.."

say() { echo "release: $*"; }

if command -v pwsh.exe >/dev/null 2>&1; then PWSH=pwsh.exe
elif command -v pwsh >/dev/null 2>&1; then PWSH=pwsh
else echo "release: FAILED: PowerShell 7 (pwsh.exe or pwsh) not found" >&2; exit 1; fi

# PowerShell writes CRLF; strip it so lines read cleanly.
ps() { "$PWSH" -NoProfile -ExecutionPolicy Bypass "$@" 2>&1 | tr -d '\r'; return "${PIPESTATUS[0]}"; }

beep() {
    [[ $tone -eq 1 ]] || return 0
    "$PWSH" -NoProfile -Command "try { [console]::Beep($1, $2) } catch { }" >/dev/null 2>&1 || true
}

# Files the release commit contains; restored to HEAD (index and working tree,
# since they may already be staged) if anything fails before the commit is
# verified.
bumped=0
head_before=""
pushed=0
bump_files=(src/foo_musical_key.cpp vcpkg.json CHANGELOG.md .beads/issues.jsonl)
on_exit() {
    local code=$?
    if [[ $code -ne 0 ]]; then
        if [[ $bumped -eq 1 && $pushed -eq 0 ]]; then
            # Everything before the push is local and is undone completely:
            # tag, release commit (if the hook kept it), then the files.
            git rev-parse -q --verify "refs/tags/$tag" >/dev/null && git tag -d "$tag" >/dev/null && say "local tag $tag removed"
            if [[ -n "$head_before" && "$(git rev-parse HEAD)" != "$head_before" ]]; then
                git reset --quiet --soft "$head_before" && say "local release commit removed"
            fi
            git restore --staged --worktree --source=HEAD -- "${bump_files[@]}"
            if [[ "$(git rev-parse HEAD)" == "${head_before:-$(git rev-parse HEAD)}" && -z "$(git status --porcelain -- "${bump_files[@]}")" ]]; then
                say "version bump undone; the repository is as before."
            else
                say "could not fully undo the version bump; check 'git status' and 'git log -1'."
            fi
        fi
        if [[ $pushed -eq 1 ]]; then
            say "note: commit and tag were already pushed; do not run the release again, check GitHub."
        fi
        say "FAILED (exit code $code); see the line above."
        beep 220 600
    fi
}
trap on_exit EXIT
# Any command that fails outside fail() still says where, so no failure is silent.
trap 'say "command failed at line $LINENO: $BASH_COMMAND"' ERR

fail() { say "FAILED: $*"; exit 1; }

# ---- 1. Preconditions -------------------------------------------------------
[[ "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || fail "version must look like 1.2.1, got '$version'"
tag="v$version"
for tool in git gh; do command -v "$tool" >/dev/null 2>&1 || fail "$tool not found"; done
# Checked up front, so following the workflow after the push cannot fail silently.
gh auth status >/dev/null 2>&1 || fail "gh is not logged in to GitHub; run 'gh auth login'"

# The version is the first number-only string inside the macro's parentheses.
current=$(sed -n '/DECLARE_COMPONENT_VERSION(/,/)/p' src/foo_musical_key.cpp | grep -o '"[0-9][0-9.]*"' | head -1 | tr -d '"' || true)
[[ -n "$current" ]] || fail "could not read the current version from src/foo_musical_key.cpp"
if [[ "$(printf '%s\n%s\n' "$current" "$version" | sort -V | tail -1)" != "$version" || "$current" == "$version" ]]; then
    fail "version $version is not newer than the current $current"
fi
say "releasing $tag (current version $current)$([[ $dry_run -eq 1 ]] && echo ', dry run: nothing will be changed')"

branch=$(git rev-parse --abbrev-ref HEAD)
[[ "$branch" == "master" ]] || fail "on branch '$branch', not master"
[[ -z "$(git status --porcelain)" ]] || fail "the working tree has uncommitted changes"
say "fetching origin ..."
git fetch --quiet origin
[[ "$(git rev-parse HEAD)" == "$(git rev-parse origin/master)" ]] || fail "master is not in sync with origin/master; pull or push first"
git rev-parse -q --verify "refs/tags/$tag" >/dev/null && fail "tag $tag already exists locally"
[[ -z "$(git ls-remote --tags origin "refs/tags/$tag")" ]] || fail "tag $tag already exists on origin"
say "repository: master, clean, in sync with origin; $tag is free."

say "release notes (CHANGELOG.md, Unreleased):"
ps -File scripts/release-notes.ps1 -Version Unreleased || fail "CHANGELOG.md needs release notes under '## [Unreleased]'"

# ---- 2. Version bump --------------------------------------------------------
if [[ $dry_run -eq 0 ]]; then
    bumped=1
    sed -i "/DECLARE_COMPONENT_VERSION(/,/)/ s/\"$current\"/\"$version\"/" src/foo_musical_key.cpp
    sed -i "s/^  \"version\": \"$current\",/  \"version\": \"$version\",/" vcpkg.json
    # No "$" anchor: the working-tree copy has CRLF line ends (.gitattributes),
    # and Git normalises the line ends the insertion adds.
    sed -i "s/^## \[Unreleased\]/## [Unreleased]\n\n## [$version] - $(date +%F)/" CHANGELOG.md
    grep -q "\"$version\"" src/foo_musical_key.cpp || fail "version not set in src/foo_musical_key.cpp"
    grep -q "\"version\": \"$version\"" vcpkg.json || fail "version not set in vcpkg.json"
    grep -q "^## \[$version\] - " CHANGELOG.md || fail "CHANGELOG.md section not created"
    say "version set to $version in src/foo_musical_key.cpp, vcpkg.json and CHANGELOG.md."
fi

# ---- 3. Build, test, package, foobar2000 checks -----------------------------
for platform in x64 x86; do
    say "unit tests, full rebuild, $platform ..."
    ps -File scripts/run-tests.ps1 -Platform "$platform" -Rebuild -NoTone || fail "tests failed on $platform"
done

say "packaging ..."
rm -f "dist/foo_musical_key-$version.fb2k-component"
ps -File scripts/package.ps1 -Version "$version" -RequireBothArchitectures || fail "packaging failed"
[[ -f "dist/foo_musical_key-$version.fb2k-component" ]] || fail "dist/foo_musical_key-$version.fb2k-component was not created"

if [[ $skip_foobar -eq 0 ]]; then
    say "checks in throwaway foobar2000 installs: foobar2000 will start minimised several times."
    ps -File scripts/fb2k-smoke.ps1 -NoTone || fail "load check in foobar2000 failed"
    ps -File scripts/fb2k-settings-test.ps1 -NoTone || fail "settings check in foobar2000 failed"
    ps -File scripts/fb2k-detect-test.ps1 -NoTone || fail "detection check in foobar2000 failed"
else
    say "skipping the foobar2000 checks (--skip-foobar)."
fi

if [[ $dry_run -eq 1 ]]; then
    say "PASSED: dry run for $tag; nothing was changed, committed or pushed."
    beep 880 250
    exit 0
fi

# ---- 4. Commit, tag, push ---------------------------------------------------
if command -v bd >/dev/null 2>&1; then
    bd export -o .beads/issues.jsonl >/dev/null 2>&1 || fail "bd export failed"
fi
head_before=$(git rev-parse HEAD)
git add "${bump_files[@]}"
git commit --quiet -m "chore(release): $tag" || fail "git commit failed"
# The post-commit hook undoes an unsigned commit without failing git commit,
# so make sure HEAD really is the new release commit before trusting %G?.
[[ "$(git rev-parse HEAD)" != "$head_before" && "$(git log -1 --format=%s)" == "chore(release): $tag" ]] \
    || fail "the release commit was not created (an unsigned commit is undone by .githooks/post-commit)"
# G or U (good signature, key not ultimately trusted), as the hooks accept.
[[ "$(git log -1 --format=%G?)" =~ ^[GU]$ ]] || fail "the release commit is not validly signed"
say "signed commit $(git rev-parse --short HEAD) created."
git tag -s "$tag" -m "$tag" || fail "git tag failed"
git tag -v "$tag" >/dev/null 2>&1 || fail "the tag $tag is not validly signed"
say "signed tag $tag created; pushing master and $tag together ..."
# Until the push succeeds everything is local, and on_exit undoes it all
# (tag, commit, files), so a failed push leaves the repository as before.
if ! git push --quiet --atomic origin master "$tag"; then
    # The connection can drop after origin has accepted the push: ask origin
    # before undoing anything, and undo nothing if it cannot be asked.
    if ! remote_tag=$(git ls-remote origin "refs/tags/$tag" 2>/dev/null); then
        bumped=0
        fail "push failed and origin cannot be reached to check it; nothing was undone. Check 'git ls-remote origin $tag' before running the release again."
    fi
    [[ -n "$remote_tag" ]] || fail "push failed"
    say "git push reported an error, but origin has $tag: the push went through."
fi
pushed=1
bumped=0
say "pushed."

# ---- 5. Follow the release workflow -----------------------------------------
if [[ $watch -eq 1 ]]; then
    say "waiting for the release workflow (checked every 30 s, up to 45 minutes) ..."
    last=""; run_id=""
    for _ in $(seq 1 90); do
        # A failed query (network, API) is reported and retried, never fatal:
        # the release is already pushed at this point.
        if [[ -z "$run_id" ]]; then
            if runs=$(gh run list --workflow release.yml --limit 20 --json databaseId,headBranch \
                    --jq ".[] | select(.headBranch == \"$tag\") | .databaseId" 2>/dev/null); then
                run_id=$(head -1 <<<"$runs")
                lookup="no release workflow run for $tag yet"
            else
                lookup="could not query GitHub for the workflow run, retrying"
            fi
            if [[ -z "$run_id" && "$lookup" != "$last" ]]; then say "$lookup"; last="$lookup"; fi
        fi
        if [[ -n "$run_id" ]]; then
            state=$(gh run view "$run_id" --json status,conclusion --jq '.status + " " + .conclusion' 2>/dev/null || echo "could not query GitHub, retrying")
            if [[ "$state" != "$last" ]]; then say "release workflow $run_id: $state"; last="$state"; fi
            if [[ "$state" == completed* ]]; then break; fi
        fi
        sleep 30
    done
    [[ "$last" == "completed success" ]] || fail "the release workflow did not succeed ($last); see 'gh run view $run_id'"
    asset=$(gh release view "$tag" --json assets --jq '.assets[].name' | grep -c "foo_musical_key-$version.fb2k-component" || true)
    [[ "$asset" -ge 1 ]] || fail "the GitHub release $tag has no foo_musical_key-$version.fb2k-component"
    say "GitHub release $tag is published with foo_musical_key-$version.fb2k-component: $(gh release view "$tag" --json url --jq .url)"
fi

say "PASSED: $tag released."
beep 880 250
