#!/bin/bash

# Usage: ./restore.sh dir malicious_dir

if [ $# -ne 2 ]; then
    echo "Usage: $0 dir malicious_dir"
    exit 1
fi

DIR="$1"
MAL_DIR="$2"

# If the quarantine folder is empty or missing, there is nothing to do
if [ -z "$(ls -A "$MAL_DIR" 2>/dev/null)" ]; then
    echo "No malicious files to review."
    exit 0
fi



# Main loop

# If the `antivirusd.sh` is running, stop it first
if pgrep -f antivirusd.sh > /dev/null; then
    echo "antivirusd.sh is running. Stopping it..."
    pkill -f antivirusd.sh
fi

while true; do
    # array of quarantined files
    files=("$MAL_DIR"/*)

    # Stop when quarantine empty
    if [ ! -e "${files[0]}" ]; then
        echo "No files in quarantine"
        break
    fi

    echo
    echo "Files in quarantine:"
    i=1
    for f in "${files[@]}"; do
        echo "$i) $(basename "$f")"
        i=$((i + 1))
    done
    echo "0) Quit"

    read -p "Pick a file number: " choice

    if [ "$choice" = "0" ]; then
        break
    fi

    # Make sure the input is a number in range
    case "$choice" in
        ''|*[!0-9]*)
            echo "Please enter a number."
            continue
            ;;
    esac
    if [ "$choice" -gt "${#files[@]}" ]; then
        echo "No file with that number."
        continue
    fi

    file="${files[$((choice - 1))]}"
    name=$(basename "$file")

    echo "What do you want to do with $name?"
    echo "1) Restore it (false positive)"
    echo "2) Permanently delete it (really malicious)"
    echo "0) Leave it and go back to the list"
    read -p "Your choice: " action

    case "$action" in
        1)
            mv "$file" "$DIR/$name"
            echo "Restored $name to $DIR."
            ;;
        2)
            rm "$file"
            echo "$name permanently deleted."
            ;;
        0)
            ;;
        *)
            echo "Invalid option."
            ;;
    esac
done
