// Member 2: pc_manager
//  M1  forks + execs producer and consumer programs, waitpid() reaps all
//  M2  pipe: consumers -> manager (items done); FIFO /tmp/g3_m2_m3 -> Member 3 (item log)
//      reads FIFO /tmp/g3_m1_m2 (meal events from Member 1) and gives them to producers
//  M3  SIGUSR1 handler: toggle pause / resume of the producers
//  M6  FCFS vs Round Robin choice of which producer/consumer runs next
//
//  usage: pc_manager [-b size] [-p producers] [-c consumers] [-a F|R] [-s speed] [-i max_items]
//         pc_manager --bench size F|R seconds   (experiment: prints RESULT items_per_sec)
#include "pc_shm.hpp"
#include <poll.h>
#include <sys/prctl.h>

static pc_shm_t *S;
static pid_t ppid_[PC_MAXW], cpid_[PC_MAXW], pgid = 0;
static int pfd[2], bench = 0;
static FifoWriter fw23{FIFO_M2_M3};
static volatile sig_atomic_t got_quit = 0, got_usr1 = 0, got_pipe = 0;
static long done_total = 0, dup_items = 0;
static std::vector<unsigned char> seen;
static double tput = 0; static long tput_base = 0; static double tput_t = 0;

// M3: SIGUSR1 toggles pause/resume of the producers (just flips a flag in shared memory)
static void on_usr1(int) { S->producers_paused = !S->producers_paused; got_usr1 = 1; }
static void on_quit(int) { got_quit = 1; }
static void on_pipe(int) { got_pipe = 1; }   // write() then returns EPIPE
static void on_done(char *line) {
    int c, id, pr, ph, meal; double t;
    if (sscanf(line, "DONE %d %d %d %d %d %lf", &c, &id, &pr, &ph, &meal, &t) != 6) return;
    done_total++;
    if (!seen.empty() && id >= 0 && id < S->max_items) { if (seen[id]) dup_items++; seen[id] = 1; }
    if (bench) return;
    out("ITEM %d %d %d %d %d", c, id, pr, ph, meal);
    char msg[160];
    snprintf(msg, sizeof msg, "ITEM id=%d producer=%d phil=%d meal=%d time=%.0f\n", id, pr, ph, meal, t);
    long before = fw23.epipe;
    fw23.write(msg);
    if (fw23.epipe != before || got_pipe) {
        got_pipe = 0;
        out("EVENT SIGPIPE/EPIPE on %s: reader went away, writer closed cleanly (will reconnect)", FIFO_M2_M3);
    }
}

static void on_meal(char *line) {
    int ph, meal; double t;
    if (sscanf(line, "MEAL phil=%d meal=%d time=%lf", &ph, &meal, &t) != 3) return;
    robust_lock(&S->mutex);
    if (S->ib_count < PC_INBOX) {
        S->inbox[S->ib_in] = item_t{ -1, -1, ph, meal, t };
        S->ib_in = (S->ib_in + 1) % PC_INBOX; S->ib_count++;
    }
    pthread_mutex_unlock(&S->mutex);
}

static int reap() {
    int st, n = 0; pid_t p;
    while ((p = waitpid(-1, &st, WNOHANG)) > 0) {
        n++;
        for (int i = 0; i < S->nprod; i++) if (ppid_[i] == p) {
            ppid_[i] = 0; S->alive[PROD][i] = 0; S->pstate[i] = W_DEAD;
            if (!bench) out("REAPED producer %d %d", i, p);
        }
        for (int i = 0; i < S->ncons; i++) if (cpid_[i] == p) {
            cpid_[i] = 0; S->alive[CONS][i] = 0; S->cstate[i] = W_DEAD;
            if (!bench) out("REAPED consumer %d %d", i, p);
        }
        pthread_cond_broadcast(&S->sched_cv);
    }
    return n;
}
static int live() {
    int c = 0;
    for (int i = 0; i < S->nprod; i++) if (ppid_[i]) c++;
    for (int i = 0; i < S->ncons; i++) if (cpid_[i]) c++;
    return c;
}

static void print_state() {
    char slots[PC_MAXBUF * 8] = "", pc[128] = "", cc[128] = "", b[32];
    robust_lock(&S->mutex);
    for (int k = 0; k < S->size; k++) {
        // slot k holds an item iff it lies between out and out+count
        int off = (k - S->out + S->size) % S->size;
        int v = off < S->count ? S->buf[k].id : -1;
        snprintf(b, sizeof b, "%s%d", k ? "," : "", v); strcat(slots, b);
    }
    int count = S->count, ib = S->ib_count, in = S->in, outi = S->out;
    pthread_mutex_unlock(&S->mutex);
    long prod = 0, cons = 0;
    for (int i = 0; i < S->nprod; i++) { prod += S->produced[i]; snprintf(b, sizeof b, "%s%ld", i ? "," : "", S->produced[i]); strcat(pc, b); }
    for (int i = 0; i < S->ncons; i++) { cons += S->consumed[i]; snprintf(b, sizeof b, "%s%ld", i ? "," : "", S->consumed[i]); strcat(cc, b); }
    char ps[PC_MAXW + 1], cs[PC_MAXW + 1];
    memcpy(ps, S->pstate, S->nprod); ps[S->nprod] = 0;
    memcpy(cs, S->cstate, S->ncons); cs[S->ncons] = 0;
    double t = now_ms();
    if (t - tput_t >= 1000) { tput = (cons - tput_base) * 1000.0 / (t - tput_t); tput_base = cons; tput_t = t; }
    out("STATE in=%d out=%d count=%d size=%d paused=%d produced=%ld consumed=%ld tput=%.2f viol=%ld inbox=%d slots=%s ps=%s cs=%s pc=%s cc=%s epipe=%ld",
        in, outi, count, S->size, S->producers_paused, prod, cons, tput, S->violations, ib, slots, ps, cs, pc, cc, fw23.epipe);
}

static void shutdown_all() {
    S->stop = 1;
    pthread_cond_broadcast(&S->sched_cv);
    double t = now_ms();
    while (live() && now_ms() - t < 1500) { reap(); sleep_ms(20); }
    if (live()) { killpg(pgid, SIGCONT); killpg(pgid, SIGTERM); }
    while (live()) { reap(); sleep_ms(10); }
    shm_unlink(PC_SHM);
    if (!bench) { unlink(FIFO_M1_M2); fw23.close(); out("BYE"); }
}

static void handle_cmd(char *line) {
    if (!strcmp(line, "pause")) kill(getpid(), SIGUSR1);   // same path as the GUI button
    else if (!strcmp(line, "quit")) got_quit = 1;
}

int main(int argc, char **argv) {
    int size = 8, np = 2, nc = 2, algo = PC_FCFS, maxi = 0; double speed = 1, bench_secs = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-b") && i + 1 < argc) size = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-p") && i + 1 < argc) np = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-c") && i + 1 < argc) nc = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-a") && i + 1 < argc) algo = (argv[++i][0] == 'R' || argv[i][0] == 'r') ? PC_RR : PC_FCFS;
        else if (!strcmp(argv[i], "-s") && i + 1 < argc) speed = atof(argv[++i]);
        else if (!strcmp(argv[i], "-i") && i + 1 < argc) maxi = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--bench") && i + 3 < argc) {
            bench = 1; size = atoi(argv[++i]);
            algo = (argv[++i][0] == 'R' || argv[i][0] == 'r') ? PC_RR : PC_FCFS;
            bench_secs = atof(argv[++i]); np = 3; nc = 3;
        }
    }
    if (size < 1) size = 1;
    if (bench) { char nm[64]; snprintf(nm, sizeof nm, "/g3_pc_bench_%d", (int)getpid()); setenv("G3_PC_SHM", nm, 1); }
    if (size > PC_MAXBUF) size = PC_MAXBUF;
    if (np < 1) np = 1;
    if (np > PC_MAXW) np = PC_MAXW;
    if (nc < 1) nc = 1;
    if (nc > PC_MAXW) nc = PC_MAXW;
    if (speed <= 0) speed = 1;

    if (!isatty(STDIN_FILENO)) setpgid(0, 0);
    prctl(PR_SET_PDEATHSIG, SIGTERM);
    set_handler(SIGPIPE, on_pipe, 0);
    set_handler(SIGINT, on_quit, 0);
    set_handler(SIGTERM, on_quit, 0);

    S = shm_create<pc_shm_t>(PC_SHM);
    S->size = size; S->algo = algo; S->nprod = np; S->ncons = nc; S->max_items = maxi;
    if (bench) { S->prod_ms = 2; S->cons_ms = 2; }
    else { S->prod_ms = 700 / speed; S->cons_ms = 650 / speed; }
    sem_init(&S->empty, 1, size);
    sem_init(&S->full, 1, 0);
    init_pshared_mutex(&S->mutex, 1);
    init_pshared_mutex(&S->sched_m, 1);
    init_pshared_cond(&S->sched_cv);
    for (int k = 0; k < PC_MAXBUF; k++) S->buf[k].id = -1;
    if (maxi > 0) seen.assign(maxi, 0);
    set_handler(SIGUSR1, on_usr1, SA_RESTART);

    if (pipe(pfd) < 0) die("pipe");
    int meal_fd = bench ? -1 : fifo_reader_open(FIFO_M1_M2);

    for (int i = 0; i < np; i++) { S->alive[PROD][i] = 1; S->pstate[i] = W_WORK; }
    for (int i = 0; i < nc; i++) { S->alive[CONS][i] = 1; S->cstate[i] = W_TURN; }
    for (int i = 0; i < np; i++) {
        ppid_[i] = spawn_worker(pgid, "producer", { std::to_string(i) });
        if (!bench) out("WORKER producer %d %d", i, ppid_[i]);
    }
    for (int i = 0; i < nc; i++) {
        cpid_[i] = spawn_worker(pgid, "consumer", { std::to_string(i), std::to_string(pfd[1]) });
        if (!bench) out("WORKER consumer %d %d", i, cpid_[i]);
    }
    close(pfd[1]);
    set_nonblock(pfd[0]);
    if (!bench) {
        out("INFO size=%d producers=%d consumers=%d algo=%s pgid=%d manager=%d consumer_stack=1MB",
            size, np, nc, algo == PC_RR ? "RR" : "FCFS", pgid, getpid());
        out("PGID %d", pgid);
    }

    LineBuffer lb_done, lb_cmd, lb_meal;
    int stdin_open = !bench;
    if (stdin_open) set_nonblock(STDIN_FILENO);
    double start = now_ms(), last = 0;
    tput_t = start;
    int pipe_open = 1;
    while (!got_quit) {
        pollfd p[3] = { { pipe_open ? pfd[0] : -1, POLLIN, 0 },
                               { stdin_open ? STDIN_FILENO : -1, POLLIN, 0 },
                               { meal_fd, POLLIN, 0 } };
        if (poll(p, 3, 100) > 0) {
            if (p[0].revents & (POLLIN | POLLHUP)) if (lb_done.read(pfd[0], on_done) == 0) pipe_open = 0;
            if (p[1].revents & (POLLIN | POLLHUP)) if (lb_cmd.read(STDIN_FILENO, handle_cmd) == 0) stdin_open = 0;
            if (p[2].revents & POLLIN) lb_meal.read(meal_fd, on_meal);
        }
        reap();
        if (got_usr1) { got_usr1 = 0; if (!bench) out("EVENT SIGUSR1: producers %s", S->producers_paused ? "PAUSED" : "RESUMED"); }
        if (bench && now_ms() - start >= bench_secs * 1000) break;
        if (!bench && now_ms() - last > 120) { last = now_ms(); print_state(); }
        if (maxi && done_total >= maxi) {
            print_state();
            out("TEST items=%d consumed=%ld duplicates=%ld violations=%ld -> %s", maxi, done_total, dup_items,
                S->violations, (done_total == maxi && !dup_items && !S->violations) ? "PASS" : "FAIL");
            break;
        }
    }
    double secs = (now_ms() - start) / 1000.0;
    shutdown_all();
    if (bench) printf("RESULT %.2f %ld\n", done_total / secs, done_total);
    return 0;
}
