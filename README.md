# Synchronization Playground (Project G3)

Operating Systems Lab (CS-325L) · BSCSev-V-A

**Language: everything is C++ (C++17).** The OS back end (managers and workers) and the Qt GUI are both C++.
They use the POSIX system calls directly (fork, exec, pipe, mkfifo, shm_open, sigaction, killpg, pthreads), which is what the course asks for.
The only C code is the `xv6/` part, because the xv6 kernel itself is written in C and cannot be compiled as C++.

This is a Qt desktop app where you can watch the classic synchronization problems run live:

| Tab | Module | Owner |
|---|---|---|
| Dining Philosophers | `phil_manager` + `phil_worker` | Member 1: M. Hamza Khan |
| Producer-Consumer | `pc_manager` + `producer` + `consumer` | Member 2: Humayun Khalid |
| Reader-Writer & Deadlock Lab | `rw_manager` + `reader` + `writer` + `checker` + `lab_proc` | Member 3: M. Hassaan Nazir |
| Group Control & Integration | `group_ctl` + GUI controller | Whole group |

Each module is its own process group. The modules send data to each other through three FIFOs,
and all of them show up in one Qt window with one tab each. The xv6 kernel part is in `xv6/`.

![Dining Philosophers](docs/screenshots/1_dining_philosophers.png)

---

## 1. Requirements

The project uses `fork`, `exec`, pipes, FIFOs, POSIX shared memory, signals and process groups,
so it **runs only on Linux**.

* **Windows:** use **WSL 2 with Ubuntu** (Windows 10 21H2+ or Windows 11; the GUI window opens through WSLg).
  Open PowerShell as admin and run `wsl --install -d Ubuntu`, restart, then open "Ubuntu".
* **Ubuntu 20.04** (Qt 5.12, GCC 9). Install the tools:

```bash
sudo apt update
sudo apt install -y build-essential cmake qtbase5-dev qtbase5-dev-tools
```

* **Ubuntu 22.04 / 24.04** (or WSL Ubuntu). Install the tools:

```bash
sudo apt update
sudo apt install -y build-essential cmake qt6-base-dev     # or qtbase5-dev
```

* For the xv6 part only, on any version: `sudo apt install -y gcc-riscv64-linux-gnu qemu-system-misc`

The code is C++17. It builds with GCC 9 or newer and Qt 5.12 or newer (Qt 5 or Qt 6), and CMake picks Qt 6 if it finds it.
If an earlier build failed, delete the old build folder first: `rm -rf build && ./build.sh`.

## 2. Build and run

```bash
cd sync_playground          # the project folder
./build.sh                  # builds everything into build/bin/
./build/bin/sync_playground # opens the GUI
```

Tip for WSL: copy the folder into your Linux home first (`cp -r /mnt/c/Users/<you>/Downloads/sync_playground ~`),
because building on the Windows drive (`/mnt/c`) is slow.

Press **▶ Start all** at the top. The app starts the three managers, and each manager forks and execs its workers.

Optional start flags: `--autostart` (press Start all for you) and `--tab N` (open tab N first, 0 to 3).

## 3. Using the GUI

**Top bar (always visible)**: Start all, Pause, Resume, Kill (group signals SIGSTOP / SIGCONT / SIGTERM sent with `killpg`), Stop all.

**Dining Philosophers tab**
* Round table: one circle per philosopher, coloured by state (blue = thinking, amber = waiting, green = eating,
  grey = gone). A red ring marks a starving philosopher. Forks move next to whoever holds them.
* Choose N (2 to 16), algorithm **A: resource ordering** or **B: waiter / N-1 seats**, and speed, then Start.
* *Naive left-then-right* is an extra demo mode that can deadlock. When it does, a red banner appears; press
  **Reset forks**, or start a circular wait in the Deadlock Lab, and the alert from Member 3 resets the forks.
* **kill -9** kills one worker. You will see it reaped by `waitpid` and its forks released.
* **📈 Graph** runs the experiment: average waiting time (ms) against N, for A and B.

**Producer-Consumer tab**
* The progress bar shows the buffer level, the boxes show each slot (with `in` / `out` markers), and you get
  counters for produced, consumed, throughput and bound violations (this should always be 0).
* Set the buffer size, producers, consumers and scheduling (**A: FCFS** or **B: Round Robin**).
* **Pause producers** sends `SIGUSR1` to `pc_manager`. Its handler toggles pause and resume.
* Items are made from the meal events that arrive from Member 1 (shown as "meal P3#2").
* **📈 Graph**: throughput (items/sec) against buffer size, for FCFS and RR.

**Reader-Writer & Deadlock Lab tab**
* A live list of readers and writers, the shared record store (filled with the item log from Member 2),
  readers reading now, the writer, and the corrupted-read counter (always 0).
* Readers and writers do a few operations and then exit. The `SIGCHLD` handler reaps them and updates the
  active count, and the manager starts new ones.
* **Deadlock Lab**: pick **A: wait-for graph detection** or **B: Banker's avoidance**, then
  * **Create circular wait**: in mode A, the checker finds the cycle P0 → P1 → P2 → P0, shows a red warning,
    and sends an alert to Member 1. After about 2.5 s the manager aborts one victim, so nothing hangs.
    In mode B, the Banker refuses the unsafe request (purple dashed edge), so the deadlock never happens.
  * **Random workload**: 5 processes and 3 resource types with several instances.
* **📈 Graph**: time to detect (wait-for graph) or decide (Banker's) against the number of processes/resources.

**Group Control & Integration tab**
* A table of modules with the manager PID and the **worker process group id**, plus Pause / Resume / Kill.
* A live diagram of the three FIFOs with message counts, and the last messages on each FIFO.
* **📈 Graph**: time to pause N workers using one `killpg()` compared with N separate `kill()` calls.

Every experiment window has **Save CSV** and **Save graph PNG** buttons for your report.

## 4. Where each requirement is implemented

| Spec item | Member 1: Dining Philosophers | Member 2: Producer-Consumer | Member 3: Reader-Writer & Deadlock |
|---|---|---|---|
| **M1 Processes** | `phil/phil_manager.cpp`: `spawn_worker()` = fork + execv of `phil_worker`, one per philosopher; `reap()` with `waitpid` | `pc/pc_manager.cpp`: forks/execs `producer`, `consumer`; `reap()` | `rw/rw_manager.cpp`: forks/execs `reader`, `writer`, `checker` (+ `lab_proc`); reaped in the SIGCHLD handler |
| **M2 IPC** | pipe worker→manager (`MEAL` lines); FIFO `/tmp/g3_m1_m2` to Member 2 (monitor thread) | pipe consumer→manager (`DONE` lines); FIFO `/tmp/g3_m2_m3` to Member 3 | pipe checker→manager (`GRAPH` lines); FIFO `/tmp/g3_m3_m1` from the checker to Member 1 |
| **M3 Signals** | `SIGALRM` every 1 s (`setitimer`) → `snapshot()` flags philosophers hungry for more than 4 s | `SIGUSR1` handler `on_usr1()` toggles pause/resume of producers | `SIGCHLD` handler `on_chld()` reaps with `waitpid(WNOHANG)` and updates `active` |
| **M4 Threads** | the philosopher is a thread inside each `phil_worker`; the monitor thread is created **detached** | `producer_thread`; `consumer_thread` with `pthread_attr_setstacksize(1 MB)` | `reader_thread` / `writer_thread`; the logger thread is created **detached** (writes `/tmp/g3_rw.log`) |
| **M5 Sync** | one robust process-shared mutex per fork; `sem_t seats = N-1` | `sem_t empty, full`; mutex on the buffer + `in`/`out` | mutex on `reader_count`; `sem_t wrt` for writers; on the shared record store |
| **M6 Algorithms** | A: lower fork first, B: waiter (N-1 seats) | A: FCFS ticket queue, B: Round Robin turn (`gate_enter/leave` in `pc_shm.hpp`) | A: wait-for graph DFS, B: Banker's safety (`rw/lab_algo.hpp`) |
| **M6 Experiment** | `phil_manager --bench N A\|B secs` | `pc_manager --bench size F\|R secs` | `checker --bench maxN` |
| **M7 GUI panel** | `gui/philtab.cpp` | `gui/pctab.cpp` | `gui/rwtab.cpp` |
| **xv6** | `getsleepcount(pid)`, counter in `sleep()` | `setpriority(pid, prio)`, priority scheduler | `getwaittime(pid)`, ticks RUNNABLE, reset on exit |

**Extra feature: Group Control** (`group/`, `gui/grouptab.cpp`)
* Member 1 part: all workers of a module are put in one process group with `setpgid()` (`spawn_worker()` in `common/g3common.cpp`).
* Member 2 part: signal sets. `cs_block()` / `cs_unblock()` in `pc/pc_shm.hpp` block SIGUSR1 and SIGINT inside the buffer critical section (`sigprocmask` / `pthread_sigmask`).
* Member 3 part: the group controller `gc_signal_groups()` uses `killpg()` for pause / resume / kill; `group_ctl --bench` measures the pause time. Its workers sleep with `sigsuspend()`.

**Integration**
* M1 → M2: `MEAL phil=.. meal=.. time=..`. `pc_manager` puts these in an inbox and producers turn them into items.
* M2 → M3: `ITEM id=.. producer=.. phil=.. meal=.. time=..`. Writers store them in the record store.
* M3 → M1: `ALERT deadlock cycle=..` + `EDGE Pa -> Pb`. `phil_manager` resets all forks.

The process that reads a FIFO creates it (`mkfifo`) and removes it on exit. Writers open with `O_NONBLOCK`,
handle `EPIPE` (SIGPIPE), and reconnect when the reader comes back, so modules can be started in any order.

## 5. Test cases (spec section 6)

Run all of them automatically:

```bash
./run_tests.sh
```

Or run them by hand from `build/bin/`:

| Test | Command | Expected |
|---|---|---|
| 5 philosophers, 60 s, ordering | `(sleep 60; echo quit) \| ./phil_manager -n 5 -a A \| grep -E "DEADLOCK\|SNAP"` | no DEADLOCK line, every philosopher has meals |
| kill -9 one worker | GUI **kill -9** button, or type `kill 2` into a running `./phil_manager` | `REAPED 2 <pid> signal 9`, no zombie, forks freed |
| 1P/1C, size 5, 100 items | `./pc_manager -p 1 -c 1 -b 5 -i 100 -s 50 < /dev/null \| grep TEST` | `consumed=100 duplicates=0 violations=0 -> PASS` |
| close FIFO reader | start `rw_manager` and `pc_manager`, then quit `rw_manager` | `EVENT SIGPIPE/EPIPE ...`, `/tmp/g3_m2_m3` removed |
| 3 readers + 1 writer, same record | `./rw_manager -r 3 -w 1 -k 1` | `reading=3` happens, never `reading>0 writing=1`, `corrupt=0` |
| circular wait of 3 | type `lab circular` into `./rw_manager` (or the GUI button) | `DEADLOCK cycle 0,1,2`, then `RECOVER abort P2` |
| Ctrl+C | run `./sync_playground` in a terminal, press Ctrl+C | "Clean shutdown done.", no processes or FIFOs left |
| Pause then Kill, 10 workers | GUI with 10 philosophers: Pause, then Kill | all stop together, all reaped, GUI stays responsive |

Every manager also runs on its own in a terminal and prints its status lines. Commands are typed on stdin:
`phil_manager` takes `reset`, `kill <id>`, `quit`; `pc_manager` takes `pause`, `quit`; `rw_manager` takes
`lab circular|random|clear`, `mode W|B`, `quit`. `group_ctl pause|resume|kill <pgid>` signals a whole group.

## 6. xv6 part (`xv6/`)

Made and tested on **xv6-riscv tag `xv6-riscv-rev5`** in QEMU.

```bash
git clone https://github.com/mit-pdos/xv6-riscv.git && cd xv6-riscv
git checkout xv6-riscv-rev5
git apply ../sync_playground/xv6/g3_xv6.patch      # or copy xv6/files/* over the tree
make qemu CPUS=3
$ sleeptest
$ priotest
$ waittest
```

What changed:
* `kernel/proc.h`: new fields `sleepcount`, `priority`, `waittime` in `struct proc`.
* `kernel/proc.cpp`:
  * `sleep()` does `p->sleepcount++` every time a process blocks.
  * `scheduler()` first finds the highest priority among RUNNABLE processes, then runs one with that
    priority. It scans round robin among equals, so no lock ordering problem and no starvation inside a level.
  * `update_waittime()` adds 1 tick to every RUNNABLE process. `exit()` resets `waittime`.
  * `fork()` copies the parent's priority. The default is 10 and the range is 0 to 20 (higher runs first).
* `kernel/trap.cpp`: `clockintr()` calls `update_waittime()` on each tick.
* `kernel/sysproc.c`, `syscall.c`, `syscall.h`, `defs.h`, `user/user.h`, `user/usys.pl`: the three system calls
  (numbers 22, 23, 24).
* User tests `sleeptest`, `priotest`, `waittest` were added to `Makefile` UPROGS.

Output we got:
```
$ sleeptest
child  pid 4: sleepcount before = 0, after 5 x sleep(1) + 1 pipe read = 6
getsleepcount(9999) for a missing pid = -1 (expected -1)
$ priotest
finish order (priority): 18 18 18 10 10 10 2 2 2
PASS: higher priority finished first
$ waittest
while running: getwaittime(4) = 4 ...
child 5: my wait time = 35 ticks
after exit: getwaittime(4) = -1 (expected -1, the process is gone)
```
On an older xv6 that still calls the user function `sleep()` instead of `pause()`, change the one line
`#define nap(n) pause(n)` in `sleeptest.cpp` / `waittest.cpp` to `sleep(n)`. The kernel changes are the same.

## 7. Folder layout

```
common/   g3common.cpp/.hpp   namespace g3: shm templates, ShmLock (RAII), FifoWriter and LineBuffer classes, spawn_worker (setpgid)
phil/     phil_manager.cpp  phil_worker.cpp  phil_shm.hpp                    Member 1
pc/       pc_manager.cpp  producer.cpp  consumer.cpp  pc_shm.hpp         Member 2
rw/       rw_manager.cpp  reader.cpp  writer.cpp  checker.cpp  lab_proc.cpp  lab_algo.hpp  rw_shm.hpp   Member 3
group/    group_ctl.cpp   group_ctl_lib.cpp  group_ctl.hpp                 group feature
gui/      Qt front end: mainwindow, philtab, pctab, rwtab, grouptab, chartwidget, experimentdialog, moduleprocess
xv6/      g3_xv6.patch + files/ (changed xv6 files)
docs/screenshots/
build.sh  run_tests.sh  CMakeLists.txt
```

## 8. How the GUI talks to the modules

The GUI starts each manager with `QProcess`. A manager prints one line per update on stdout
(`STATE ...`, `MEAL ...`, `REAPED ...`, `DEADLOCK ...`) and the GUI draws it. Buttons send commands on stdin,
or signals: `SIGUSR1` to `pc_manager`, and `killpg()` to the worker groups. Managers use
`prctl(PR_SET_PDEATHSIG)`, so no worker is left behind if anything crashes. On Ctrl+C the GUI catches SIGINT
(self-pipe + `QSocketNotifier`), asks every manager to quit, the managers reap all children and remove their
FIFOs and shared memory, and then the GUI exits.
