# Lab 6 — CPU Scheduling

## Build and run

From the `Lab6` directory, build the combined program with `make` once the Makefile and driver are in place. The executable reads valid input from standard input and writes its output to standard output.

```sh
make
./lab6 < testcases/07a-input.txt
diff -u testcases/07a-output.txt <(./lab6 < testcases/07a-input.txt)
```

The `diff` command uses Bash process substitution. An empty diff means the output matches the sample exactly.

Run the whole supplied suite from Bash after building the combined program.

```bash
(
    set -o pipefail
    for input in testcases/*-input.txt; do
        ./lab6 < "$input" | diff -u "${input%-input.txt}-output.txt" - || exit 1
    done
)
```

## Scheduler interface

`scheduler.hpp` is the proposed interface for both halves. The driver passes processes in input order, with service time in the third field for policies 1–7 or initial priority for Aging. It passes the parsed horizon and Aging quantum to the scheduler, then passes the returned `Schedule` to `printTrace` or `printStats`. The Makefile should compile and link `feedback.cpp` and `output.cpp` with the driver and policies 1–5. The Person 2 sources were tested with C++17.

Each run gets its own `Schedule`. `running[t]` holds the process index for the tick starting at `t`, and `finish[i]` is the instant after process `i`'s last tick. For example, a process that runs during ticks 0, 1, and 2 finishes at 3. The trace shows ticks 0 through `horizon - 1` and prints `horizon` as the final time marker.

## Policies 6–8

- **FB-1** uses a one-tick quantum at every queue level. **FB-2i** uses 1, 2, 4, and so on. Both admit new arrivals to level 0 and pick the highest-priority nonempty queue. At the end of a slice, an unfinished process moves down one level if another process is ready.
- **Aging** uses the quantum from the policy list. At each scheduling decision, waiting processes gain one priority point, the last runner resets to its starting priority, and the oldest ready process wins ties for highest priority. Aging input gives priorities, so Aging produces trace output and runs through the horizon.
- **Stats** computes turnaround as `finish - arrival` and normalized turnaround as `turnaround / service`. The means use unrounded values.
