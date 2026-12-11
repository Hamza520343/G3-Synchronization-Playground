// Member 1: phil_manager
//  M1  forks + execs one phil_worker per philosopher, waitpid() reaps all
//  M2  pipe: workers -> manager (meal counts); FIFO /tmp/g3_m1_m2 -> Member 2 (meal events)
//  M3  SIGALRM every second: take a state snapshot and flag starving philosophers
//  M4  monitor thread (created DETACHED) reads the pipe and forwards events
//  Group feature: all workers are put in ONE process group with setpgid()
//  Integration: reads FIFO /tmp/g3_m3_m1 (deadlock alert) and resets the forks
//
//  usage: phil_manager [-n N] [-a A|B|N] [-s speed]
//         phil_manager --bench N A|B seconds     (experiment: prints RESULT avg_wait_ms)
#include "phil_shm.hpp"
#include <poll.h>
#include <sys/time.h>
#include <sys/prctl.h>

static phil_shm_t *S;
static pid_t pids[PHIL_MAX];
static pid_t pgid = 0;
static int pfd[2];
static int bench = 0;
static FifoWriter fw12{FIFO_M1_M2};
static volatile sig_atomic_t got_alarm = 0, got_quit = 0;
static int starving_seconds = 4;

static void on_alarm(int) { got_alarm = 1; }
static void on_quit(int)  { got_quit = 1; }

static int algo_from(const char *s) {
    if (s[0] == 'B' || s[0] == 'b') return ALGO_WAITER;
    if (s[0] == 'N' || s[0] == 'n') return ALGO_NAIVE;
    return ALGO_ORDER;
}

// ---------- M4: detached monitor thread ----------
static void on_meal_line(char *line) {
    int id, meal; double t, waited;
    if (sscanf(line, "MEAL %d %d %lf %lf", &id, &meal, &t, &waited) != 4) return;
    if (bench) return;
    out("MEAL %d %d %.1f", id, meal, waited);
    char msg[128];
    snprintf(msg, sizeof msg, "MEAL phil=%d meal=%d time=%.0f\n", id, meal, t);
    fw12.write(msg);                 // to Member 2 (producers use these as items)
}
static void *monitor(void *) {
    LineBuffer lb;
    for (;;) {
        pollfd p = { pfd[0], POLLIN, 0 };
        if (poll(&p, 1, 200) > 0) {
            if (lb.read(pfd[0], on_meal_line) == 0) break;
        }
    }
    return nullptr;
}

// ---------- M3: once-per-second snapshot (driven by SIGALRM) ----------
static void snapshot() {
    char st[PHIL_MAX + 1], starving[256] = "";
    double t = now_ms();
    int total = 0;
    for (int i = 0; i < S->n; i++) {
        st[i] = "THED"[S->state[i]];
        total += S->meals[i];
        double since = S->state[i] == PH_HUNGRY ? t - S->hungry_since[i] : 0;
        if (S->state[i] == PH_HUNGRY && since > starving_seconds * 1000.0) {
            char b[16]; snprintf(b, sizeof b, "%s%d", starving[0] ? "," : "", i); strcat(starving, b);
        }
    }
    st[S->n] = 0;
    out("SNAP %s meals=%d", st, total);
    if (starving[0]) out("STARVE %s", starving); else out("STARVE -");
    // full deadlock: every live philosopher hungry and holding exactly its left fork
    int all = 1, live = 0;
    for (int i = 0; i < S->n; i++) {
        if (S->state[i] == PH_DEAD) continue;
        live++;
        if (!(S->state[i] == PH_HUNGRY && S->fork_owner[i] == i && t - S->hungry_since[i] > 1500)) all = 0;
    }
    if (live > 1 && all) out("DEADLOCK all philosophers hold their left fork and wait for the right one");
}

static void print_state() {
    char st[PHIL_MAX + 1], f[256] = "", m[256] = "", w[512] = "";
    for (int i = 0; i < S->n; i++) {
        st[i] = "THED"[S->state[i]];
        char b[32];
        snprintf(b, sizeof b, "%s%d", i ? "," : "", S->fork_owner[i]); strcat(f, b);
        snprintf(b, sizeof b, "%s%d", i ? "," : "", S->meals[i]); strcat(m, b);
        double avg = S->meals[i] ? S->wait_total[i] / S->meals[i] : 0;
        snprintf(b, sizeof b, "%s%.0f", i ? "," : "", avg); strcat(w, b);
    }
    st[S->n] = 0;
    out("STATE %s %s %s %s", st, f, m, w);
}

// reset all forks: philosophers drop what they hold and go back to thinking
static void reset_forks(const char *why) {
    S->reset_gen = S->reset_gen + 1;
    out("EVENT forks reset (%s)", why);
}

static void on_alert_line(char *line) {
    if (!strncmp(line, "ALERT", 5)) { out("ALERT %s", line + 5); reset_forks("deadlock alert from Member 3"); }
    else if (!strncmp(line, "EDGE", 4)) out("EDGE%s", line + 4);
}

static void reap() {
    int st; pid_t p;
    while ((p = waitpid(-1, &st, WNOHANG)) > 0) {
        for (int i = 0; i < S->n; i++) if (pids[i] == p) {
            pids[i] = 0;
            S->state[i] = PH_DEAD;
            // forks are robust mutexes: the next owner gets EOWNERDEAD and recovers them.
            // Mark them free for the display and give back its seat.
            for (int f = 0; f < S->n; f++) if (S->fork_owner[f] == i) S->fork_owner[f] = -1;
            if (S->seated[i]) { S->seated[i] = 0; sem_post(&S->seats); }
            if (!bench) {
                if (WIFSIGNALED(st)) out("REAPED %d %d signal %d", i, p, WTERMSIG(st));
                else out("REAPED %d %d exit %d", i, p, WEXITSTATUS(st));
            }
        }
    }
}

static int live_workers() { int c = 0; for (int i = 0; i < S->n; i++) if (pids[i]) c++; return c; }

static void shutdown_all() {
    S->stop = 1;
    double t = now_ms();
    while (live_workers() && now_ms() - t < 1500) { reap(); sleep_ms(20); }
    if (live_workers()) { killpg(pgid, SIGCONT); killpg(pgid, SIGTERM); }
    while (live_workers()) { reap(); sleep_ms(10); }
    shm_unlink(PHIL_SHM);
    if (!bench) { unlink(FIFO_M3_M1); fw12.close(); out("BYE"); }
}

static void handle_cmd(char *line) {
    int id;
    if (!strcmp(line, "reset")) reset_forks("user");
    else if (sscanf(line, "kill %d", &id) == 1 && id >= 0 && id < S->n && pids[id]) {
        out("EVENT kill -9 philosopher %d (pid %d)", id, pids[id]);
        kill(pids[id], SIGKILL);
    } else if (!strcmp(line, "quit")) got_quit = 1;
}

int main(int argc, char **argv) {
    int n = 5, algo = ALGO_ORDER; double speed = 1.0, bench_secs = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-n") && i + 1 < argc) n = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-a") && i + 1 < argc) algo = algo_from(argv[++i]);
        else if (!strcmp(argv[i], "-s") && i + 1 < argc) speed = atof(argv[++i]);
        else if (!strcmp(argv[i], "--bench") && i + 3 < argc) {
            bench = 1; n = atoi(argv[++i]); algo = algo_from(argv[++i]); bench_secs = atof(argv[++i]);
        }
    }
    if (n < 2) n = 2;
    if (bench) { char nm[64]; snprintf(nm, sizeof nm, "/g3_phil_bench_%d", (int)getpid()); setenv("G3_PHIL_SHM", nm, 1); }
    if (n > PHIL_MAX) n = PHIL_MAX;
    if (speed <= 0) speed = 1;

    if (!isatty(STDIN_FILENO)) setpgid(0, 0);   // the module is its own process group
    prctl(PR_SET_PDEATHSIG, SIGTERM);
    signal(SIGPIPE, SIG_IGN);                    // EPIPE is handled by the FIFO writer
    set_handler(SIGINT, on_quit, 0);
    set_handler(SIGTERM, on_quit, 0);
    set_handler(SIGALRM, on_alarm, SA_RESTART);

    S = shm_create<phil_shm_t>(PHIL_SHM);
    S->n = n; S->algo = algo;
    if (bench) { S->think_min = 5; S->think_max = 25; S->eat_ms = 10; }
    else { S->think_min = 600 / speed; S->think_max = 1800 / speed; S->eat_ms = 1000 / speed; }
    for (int i = 0; i < n; i++) { init_pshared_mutex(&S->fork[i], 1); S->fork_owner[i] = -1; }
    sem_init(&S->seats, 1, n - 1);

    if (pipe(pfd) < 0) die("pipe");
    int alert_fd = bench ? -1 : fifo_reader_open(FIFO_M3_M1);

    // M1: fork + exec one worker per philosopher, all in one process group
    for (int i = 0; i < n; i++) {
        pids[i] = spawn_worker(pgid, "phil_worker", { std::to_string(i), std::to_string(pfd[1]) });
        if (!bench) out("WORKER %d %d", i, pids[i]);
    }
    close(pfd[1]);
    if (!bench) out("INFO n=%d algo=%c pgid=%d manager=%d", n, "ABN"[algo], pgid, getpid());
    if (!bench) out("PGID %d", pgid);

    // M4: monitor thread, created detached
    pthread_attr_t at; pthread_attr_init(&at);
    pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
    pthread_t mt; pthread_create(&mt, &at, monitor, nullptr);
    pthread_attr_destroy(&at);

    if (bench) {
        sleep_ms(bench_secs * 1000);
        S->stop = 1;
        double tw = 0; long meals = 0;
        for (int i = 0; i < n; i++) { tw += S->wait_total[i]; meals += S->meals[i]; }
        shutdown_all();
        printf("RESULT %.3f %ld\n", meals ? tw / meals : 0.0, meals);
        return 0;
    }

    // M3: SIGALRM every second
    struct itimerval it = { {1, 0}, {1, 0} };
    setitimer(ITIMER_REAL, &it, nullptr);

    LineBuffer cmd, alert;
    set_nonblock(STDIN_FILENO);
    int stdin_open = 1;
    double last = 0;
    while (!got_quit) {
        pollfd p[2] = { { stdin_open ? STDIN_FILENO : -1, POLLIN, 0 }, { alert_fd, POLLIN, 0 } };
        int r = poll(p, 2, 100);
        if (r > 0) {
            if (p[0].revents & (POLLIN | POLLHUP)) if (cmd.read(STDIN_FILENO, handle_cmd) == 0) stdin_open = 0;
            if (p[1].revents & POLLIN) alert.read(alert_fd, on_alert_line);
        }
        reap();
        if (got_alarm) { got_alarm = 0; snapshot(); }
        if (now_ms() - last > 120) { last = now_ms(); print_state(); }
    }
    shutdown_all();
    return 0;
}
