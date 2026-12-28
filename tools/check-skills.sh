#!/bin/sh
# Every library has a skill, and the skills name only functions and files that exist.
# Run from the repository root: make skills-check
failed=0
bad() { echo "check-skills: $*" >&2; failed=1; }

# Each public header is taught by some SKILL.md, and its folder's README links to a skill.
for header in libs/*/*.h; do
    grep -qF "$(basename "$header")" skills/*/SKILL.md || bad "$header is in no skills/*/SKILL.md"
done
for lib in libs/*/; do
    grep -q 'skills/[a-z-]*/SKILL\.md' "$lib/README.md" || bad "$lib/README.md does not link to its skill"
done

for skill in skills/*/; do
    name=$(basename "$skill")
    grep -qx "name: $name" "$skill/SKILL.md" || bad "$skill/SKILL.md: the name in it is not $name"
    grep -qF "skills/$name/SKILL.md" README.md || bad "README.md does not list $skill"

    # links to files inside the repository, without their #section
    for page in "$skill"SKILL.md "$skill"references/*.md; do
        [ -f "$page" ] || continue
        for link in $(grep -o '](\.[^) ]*)' "$page" | sed 's/^](//; s/)$//; s/#.*//'); do
            [ -e "$(dirname "$page")/$link" ] || bad "$page links to $link, which does not exist"
        done
    done
done

# Calls of our own functions, such as ts_play(. handmade-style shows code of its own.
for call in $(find skills -name '*.md' ! -path '*/handmade-style/*' -exec grep -ohE '\b(ms|ts|mrui|lm)_[a-z0-9_]+\(' {} + | tr -d '(' | sort -u); do
    grep -qE "\b$call\(" libs/*/*.h || bad "a skill calls $call, which no library has"
done

[ $failed = 0 ] && echo "check-skills: every library has a skill"
exit $failed
