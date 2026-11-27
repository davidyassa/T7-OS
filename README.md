# Operating Systems Labs

Term 7 university labs in Bash and C++.

Requires Linux, Bash, GNU Make, and a C++17 compiler. Commands run from the repository root.

## Lab 2 - Directory monitoring and file quarantine

Bash scripts; no build step. Replace the paths with your directories.

```bash
bash Lab2/antivirusd.sh /path/to/watch /path/to/quarantine 5
```

To restore quarantined files:

```bash
bash Lab2/restore.sh /path/to/watch /path/to/quarantine
```

## Lab 3 - Mini shell

- Build: `make -C Lab3`
- Run: `./Lab3/myshell`

## Lab 4 - Producer/consumer with POSIX IPC

- Build: `make -C Lab4`
- Run the following in separate terminals, using the same buffer size:

```bash
./Lab4/consumer 40
./Lab4/producer GOLD 1800 10 200 40
```

Stop Lab 4 processes with Ctrl+C.
