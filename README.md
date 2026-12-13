# Operating Systems Labs

Term 7 university labs in Bash, C++, and Docker.

Requires Linux, Bash, GNU Make, and a C++17 compiler. Lab 5 requires Docker with the Compose plugin. Commands run from the repository root.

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

## Lab 5 - Containerized 3-tier web app

MySQL database, Node.js API, and React (Vite) frontend, each in its own container.

- Run: `docker compose -f Lab5/docker-compose.yml up -d --build`
- Open the app at http://localhost:5173; the API is at http://localhost:3000/users.
- Stop with `docker compose -f Lab5/docker-compose.yml down` (add `-v` to also delete the database volume).

Settings come from `Lab5/.env.example`; create `Lab5/.env` to override them. "Save Users to CSV" writes to `Lab5/exports/users_dump.csv` on the host. Published images are listed in `Lab5/REPORT.md`.

## Lab 6 - CPU scheduling

Build with `make -C Lab6`. See the Lab 6 README for the input format, an example run, and instructions for all 36 supplied tests. [Lab 6 README](Lab6/README.md#build-and-run)
