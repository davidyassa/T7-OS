#!/bin/bash

# Usage: ./antivirusd.sh dir malicious_dir interval_secs

# hardcoded flagged extensions/words
FLAGGED_EXTENSIONS="exe bat vbs scr ps1"
FLAGGED_KEYWORDS="virus|trojan|malware|worm|ransomware"

if [ $# -ne 3 ]; then
    echo "Usage: $0 dir malicious_dir interval-secs"
    exit 1
fi

DIR="$1"
MAL_DIR="$2"
INTERVAL="$3"

mkdir -p "$MAL_DIR"

# Returns 0 (true) if the file is malicious
is_malicious() {
    file="$1"
    name=$(basename "$file")

    # check extension
    for ext in $FLAGGED_EXTENSIONS; do
        case "$name" in
            *."$ext") return 0 ;;
        esac
    done

    # check keywords (caseless)
    # -q quiet,	-i caseless,	-E lets "|" mean "or"
    if grep -qiE "$FLAGGED_KEYWORDS" "$file"; then
        return 0
    fi

    return 1
}

scan() {
    for file in "$DIR"/*; do
        # skip anything that isn't a normal file
        if [ ! -f "$file" ]; then
            continue # handle empty dir
        fi

        if is_malicious "$file"; then
            name=$(basename "$file")
            mv "$file" "$MAL_DIR/$name"
            echo "$name is malicious and it is DELETED"
        fi
    done
}

# First run with no *.last file
if [ ! -f directory-info.last ]; then
    scan
    ls -l "$DIR" > directory-info.last
fi

# Main loop
while true; do
    sleep "$INTERVAL"
    ls -l "$DIR" > directory-info.new

    if ! cmp -s directory-info.last directory-info.new; then
        scan
        cp directory-info.new directory-info.last
    fi
done
