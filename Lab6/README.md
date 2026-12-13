# Lab 6 — CPU Scheduling

## Build and run

Run these commands from the parent of `9299-9284-lab6/`. You need GNU Make and `g++` with C++17 support.

```bash
make -C 9299-9284-lab6/
./9299-9284-lab6/lab6 < 9299-9284-lab6/input.txt
```

The program reads from standard input and prints the result to standard output. Save the example below as `9299-9284-lab6/input.txt` before running it.

```text
trace
1,2-2
8
2
A,0,3
B,1,2
```

The first four lines give the output mode (`trace` or `stats`), a comma-separated list of policy IDs, the simulation horizon in ticks, and the number of processes. `2-2` selects Round Robin with a two-tick quantum. Round Robin (`2`) and Aging (`8`) require a positive quantum after the hyphen.

Each process line contains a single-character name, arrival time, and service time. List processes in nondecreasing arrival order. For Aging, use `trace` mode and provide the starting priority in the third field.

## Test the final version

Run these commands in Bash from the parent of `9299-9284-lab6/`. They use `diff` and the supplied test files. If `testcases/` is alongside `9299-9284-lab6/`, set `test_dir=testcases/` instead.

```bash
test_dir=9299-9284-lab6/testcases
```

### Check one test case

```bash
(
    set -o pipefail
    make -C 9299-9284-lab6/ || exit 1
    ./9299-9284-lab6/lab6 < "$test_dir/07d-input.txt" | diff -u "$test_dir/07d-output.txt" -
)
```

Case `07d` checks statistics for several scheduling policies, including SRT. If the command exits successfully and `diff` prints nothing, the output matches exactly.

### Run all supplied tests

```bash
(
    set -o pipefail
    make -C 9299-9284-lab6/ || exit 1
    count=0
    for input in "$test_dir"/*-input.txt; do
        if ! ./9299-9284-lab6/lab6 < "$input" | diff -u "${input%-input.txt}-output.txt" -; then
            printf 'FAIL %s\n' "$input" >&2
            exit 1
        fi
        count=$((count + 1))
    done
    printf 'PASS: %d test cases\n' "$count"
)
```

The suite checks trace and statistics output against the expected files. A successful run ends with `PASS: 36 test cases`. On failure, the loop reports the input file and exits with a nonzero status.

## Scheduler interface

`scheduler.hpp` defines the shared interface. The driver passes processes in input order, with service time in the third field for policies 1–7 or initial priority for Aging. It passes the parsed horizon and Aging quantum to the scheduler, then passes the returned `Schedule` to `printTrace` or `printStats`.

Each run gets its own `Schedule`. `running[t]` holds the process index for the tick starting at `t`, and `finish[i]` is the instant after process `i`'s last tick. For example, a process that runs during ticks 0, 1, and 2 finishes at 3. The trace shows ticks 0 through `horizon - 1` and prints `horizon` as the final time marker.

## Policies 6–8

- **FB-1** uses a one-tick quantum at every queue level. **FB-2i** uses 1, 2, 4, and so on. Both admit new arrivals to level 0 and pick the highest-priority nonempty queue. At the end of a slice, an unfinished process moves down one level if another process is ready.
- **Aging** uses the quantum from the policy list. At each scheduling decision, waiting processes gain one priority point, the last runner resets to its starting priority, and the oldest ready process wins ties for highest priority. Aging input gives priorities, so Aging produces trace output and runs through the horizon.
- **Stats** computes turnaround as `finish - arrival` and normalized turnaround as `turnaround / service`. The means use unrounded values.
