#!/bin/sh
# Every library has a skill, and the skills name only functions and files that exist.
# Run from the repository root: make skills-check
failed=0
bad() { echo "check-skills: $*" >&2; failed=1; }

# Each public header is taught by some SKILL.md, and its folder's README links to a skill.
for header in libs/*/*.h; do
    base=$(basename "$header")
    grep -qF "$base" skills/*/SKILL.md || bad "$header is in no skills/*/SKILL.md"
done
for lib in libs/*/; do
    grep -q 'skills/[a-z-]*/SKILL\.md' "$lib/README.md" || bad "$lib/README.md does not link to its skill"
done

tmp_links=$(mktemp) || exit 1
tmp_decls=$(mktemp) || exit 1
tmp_calls=$(mktemp) || exit 1
tmp_marshal_decls=$(mktemp) || exit 1
trap 'rm -f "$tmp_links" "$tmp_decls" "$tmp_calls" "$tmp_marshal_decls"' EXIT

for skill in skills/*/; do
    name=$(basename "$skill")
    skill_md="${skill}SKILL.md"
    if [ ! -f "$skill_md" ]; then
        bad "$skill is missing SKILL.md"
        continue
    fi

    # Validate YAML frontmatter: starts on line 1 with ---, closes with ---,
    # contains name: <folder>, and has a non-empty description:.
    awk -v expected="$name" '
        NR == 1 {
            if ($0 != "---") { print "missing opening ---"; exit 1 }
            in_fm = 1
            next
        }
        in_fm && $0 == "---" { closed = 1; exit 0 }
        in_fm {
            if ($0 == "name: " expected) has_name = 1
            if ($0 ~ /^description:[[:space:]]*[^[:space:]]/) {
                val = $0
                sub(/^description:[[:space:]]*/, "", val)
                if (val == ">-" || val == ">" || val == "|-" || val == "|") pending_desc = 1
                else has_desc = 1
            } else if (pending_desc && $0 ~ /^[[:space:]]+[^[:space:]]/) {
                has_desc = 1
                pending_desc = 0
            }
        }
        END {
            if (in_fm && !closed) { print "unclosed YAML frontmatter"; exit 1 }
            if (!has_name) { print "missing or mismatched name: " expected; exit 1 }
            if (!has_desc) { print "missing or empty description"; exit 1 }
        }
    ' "$skill_md" | while IFS= read -r err; do
        bad "$skill_md: $err"
    done

    grep -qF "skills/$name/SKILL.md" README.md || bad "README.md does not list $skill"

    # Check all relative markdown links (excluding http://, https://, mailto:, and #anchors).
    for page in "$skill_md" "${skill}"references/*.md; do
        [ -f "$page" ] || continue
        awk '
            {
                s = $0
                while (match(s, /\]\([^)[:space:]]+\)/)) {
                    url = substr(s, RSTART + 2, RLENGTH - 3)
                    s = substr(s, RSTART + RLENGTH)
                    sub(/#.*/, "", url)
                    if (url == "" || url ~ /^https?:\/\// || url ~ /^mailto:/) continue
                    print url
                }
            }
        ' "$page" > "$tmp_links"
        dir=$(dirname "$page")
        while IFS= read -r link; do
            [ -n "$link" ] || continue
            [ -e "$dir/$link" ] || bad "$page links to $link, which does not exist"
        done < "$tmp_links"
    done
done

# Collect public declarations (before *_IMPLEMENTATION) from libs/*/*.h.
: > "$tmp_decls"
for header in libs/*/*.h; do
    awk '
        /^#ifdef[[:space:]]+[A-Z0-9_]+_IMPLEMENTATION/ || /^#if[[:space:]]+defined\([A-Z0-9_]+_IMPLEMENTATION\)/ { exit }
        {
            s = $0
            while (match(s, /(ms|ts|mrui|lm)_[a-z0-9_]+\(/)) {
                tok = substr(s, RSTART, RLENGTH - 1)
                print tok
                s = substr(s, RSTART + RLENGTH)
            }
        }
    ' "$header" >> "$tmp_decls"
done
sort -u "$tmp_decls" -o "$tmp_decls"

# Verify calls to our own functions in skills (excluding handmade-style) are public declarations.
find skills -name '*.md' ! -path '*/handmade-style/*' -exec awk '
    {
        s = $0
        while (match(s, /(^|[^A-Za-z0-9_])(ms|ts|mrui|lm)_[a-z0-9_]+\(/)) {
            m = substr(s, RSTART, RLENGTH)
            if (substr(m, 1, 1) ~ /[^A-Za-z0-9_]/) m = substr(m, 2)
            sub(/\($/, "", m)
            print m
            s = substr(s, RSTART + RLENGTH)
        }
    }
' {} + | sort -u > "$tmp_calls"

while IFS= read -r call; do
    [ -n "$call" ] || continue
    grep -qxF "$call" "$tmp_decls" || bad "a skill calls $call, which is not declared publicly in libs/*/*.h"
done < "$tmp_calls"

# Verify marshal_* calls in skills/marshal-raylib-ui/ appear in vendor/marshal/marshal.h.
awk '
    {
        s = $0
        while (match(s, /(^|[^A-Za-z0-9_])marshal_[a-z0-9_]+\(/)) {
            m = substr(s, RSTART, RLENGTH)
            if (substr(m, 1, 1) ~ /[^A-Za-z0-9_]/) m = substr(m, 2)
            sub(/\($/, "", m)
            print m
            s = substr(s, RSTART + RLENGTH)
        }
    }
' vendor/marshal/marshal.h | sort -u > "$tmp_marshal_decls"

find skills/marshal-raylib-ui -name '*.md' -exec awk '
    {
        s = $0
        while (match(s, /(^|[^A-Za-z0-9_])marshal_[a-z0-9_]+\(/)) {
            m = substr(s, RSTART, RLENGTH)
            if (substr(m, 1, 1) ~ /[^A-Za-z0-9_]/) m = substr(m, 2)
            sub(/\($/, "", m)
            print m
            s = substr(s, RSTART + RLENGTH)
        }
    }
' {} + | sort -u > "$tmp_calls"

while IFS= read -r call; do
    [ -n "$call" ] || continue
    grep -qxF "$call" "$tmp_marshal_decls" || bad "skills/marshal-raylib-ui calls $call, which is not in vendor/marshal/marshal.h"
done < "$tmp_calls"

# Ensure the skill copy of minimal_app.c stays identical to the library example.
if ! cmp -s libs/marshal_raylib_ui/examples/minimal_app.c skills/marshal-raylib-ui/examples/minimal_app.c; then
    bad "skills/marshal-raylib-ui/examples/minimal_app.c differs from libs/marshal_raylib_ui/examples/minimal_app.c"
fi

[ "$failed" = 0 ] && echo "check-skills: all checks passed"
exit "$failed"
