// Member 3: rw_manager
//  M1  forks + execs reader, writer and checker programs; waitpid() reaps all
//  M2  pipe: checker -> manager (graph data); reads FIFO /tmp/g3_m2_m3 (item log from Member 2)
//  M3  SIGCHLD handler: reaps finished readers/writers and updates the active count
//  M4  logger thread created DETACHED (writes /tmp/g3_rw.log)
//  M6  deadlock lab: A wait-for-graph detection vs B Banker's avoidance
//
//  usage: rw_manager [-r readers] [-w writers] [-k records] [-m W|B]
#include "rw_shm.hpp"
#include "lab_algo.hpp"
using namespace lab;
#include <poll.h>
#include <atomic>
#include <sys/prctl.h>
#include <stdarg.h>

static rw_shm_t *S;
static pid_t pgid = 0, checker_pid = 0, lab_pid[LAB_P];
static int nreaders = 3, nwriters = 2, ops_per_worker = 4;
static int cpipe[2], logpipe[2];
static volatile sig_atomic_t got_quit = 0;
static std::atomic<int> active{0};   // lock-free, safe to change in the SIGCHLD handler
static int halted = 0;
static double cycle_seen_at = 0;
static char cycle_str[64] = "";

// ---- M3: SIGCHLD handler. Reaps with waitpid(WNOHANG) and queues the results ----
#define RING 256
static struct { pid_t pid; int st; } ring[RING];
static volatile sig_atomic_t r_head = 0;
static int r_tail = 0;
static void on_chld(int) {
    int saved = errno, st; pid_t p;
    while ((p = waitpid(-1, &st, WNOHANG)) > 0) {
        ring[r_head % RING].pid = p; ring[r_head % RING].st = st;
        r_head = r_head + 1;
        active--;                                 // active reader/writer/lab count
    }
    errno = saved;
}
static void on_quit(int) { got_quit = 1; }

// ---- M4: detached logger thread ----
static void log_line(char *line, FILE *f) {
    fprintf(f, "[%.0f] %s\n", now_ms(), line); fflush(f);
    out("LOG %s", line);
}
static void *logger(void *) {
    FILE *f = fopen("/tmp/g3_rw.log", "w");
    if (!f) f = stderr;
    LineBuffer lb;
    for (;;) {
        pollfd p = { logpipe[0], POLLIN, 0 };
        if (poll(&p, 1, 500) > 0 && lb.read(logpipe[0], [f](char *l) { log_line(l, f); }) == 0) break;
    }
    return nullptr;
}
static void logf_(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void logf_(const char *fmt, ...) {
    char b[512]; va_list ap; va_start(ap, fmt); int n = vsnprintf(b, sizeof b - 1, fmt, ap); va_end(ap);
    if (n > (int)sizeof b - 2) n = sizeof b - 2;
    b[n++] = '\n';
    if (write(logpipe[1], b, n) < 0) {}
}

static void block_chld(int block) {
    sigset_t s; sigemptyset(&s); sigaddset(&s, SIGCHLD);
    sigprocmask(block ? SIG_BLOCK : SIG_UNBLOCK, &s, nullptr);
}

static int live_workers() {
    int c = checker_pid ? 1 : 0;
    for (int i = 0; i < RW_MAXW; i++) if (S->w[i].pid) c++;
    for (int i = 0; i < LAB_P; i++) if (lab_pid[i]) c++;
    return c;
}

static void spawn_rw(int slot, char role) {
    if (live_workers() == 0) pgid = 0;           // old group is gone: start a new one
    const char *prog = role == 'R' ? "reader" : "writer";
    block_chld(1);
    S->w[slot] = rwworker_t{ 0, role, 'I', 0, -1 };
    S->w[slot].pid = spawn_worker(pgid, prog, { std::to_string(slot), std::to_string(ops_per_worker) });
    active++;
    block_chld(0);
    logf_("started %s in slot %d, pid %d", prog, slot, S->w[slot].pid);
}

static void spawn_checker() {
    if (live_workers() == 0) pgid = 0;
    block_chld(1);
    checker_pid = spawn_worker(pgid, "checker", { std::to_string(cpipe[1]) });
    block_chld(0);
    logf_("started checker pid %d", checker_pid);
}

// handle children reaped by the SIGCHLD handler
static void drain_reaped() {
    block_chld(1);
    while (r_tail != r_head) {
        pid_t p = ring[r_tail % RING].pid; int st = ring[r_tail % RING].st;
        r_tail++;
        block_chld(0);
        int sig = WIFSIGNALED(st) ? WTERMSIG(st) : 0, code = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
        if (p == checker_pid) {
            checker_pid = 0; active++;           // the checker is not counted as active
            logf_("checker %d ended (%s %d)", p, sig ? "signal" : "exit", sig ? sig : code);
            if (!sig && !S->stop && !halted) spawn_checker();
        }
        for (int i = 0; i < RW_MAXW; i++) if (S->w[i].pid == p) {
            char role = S->w[i].role;
            S->w[i].pid = 0; S->w[i].state = 'F';
            out("REAPED %s %d %d %s", role == 'R' ? "reader" : "writer", i, p, sig ? "signal" : "exit");
            logf_("reaped %s slot %d pid %d after %d ops (%s %d)", role == 'R' ? "reader" : "writer", i, p,
                  S->w[i].ops, sig ? "signal" : "exit", sig ? sig : code);
            // a finished worker is replaced; one killed by a signal (group kill) is not
            if (!sig && !S->stop && !halted) spawn_rw(i, role);
            if (sig) halted = 1;
        }
        for (int i = 0; i < LAB_P; i++) if (lab_pid[i] == p) {
            lab_pid[i] = 0;
            logf_("lab process P%d (pid %d) %s", i, p, code == 2 ? "aborted by deadlock recovery" : sig ? "killed" : "finished");
        }
        block_chld(1);
    }
    block_chld(0);
}

// ---- deadlock lab ----
static void lab_stop() {
    robust_lock(&S->lab_m);
    for (int i = 0; i < LAB_P; i++) S->abort_flag[i] = 1;
    pthread_cond_broadcast(&S->lab_cv);
    pthread_mutex_unlock(&S->lab_m);
    double t = now_ms();
    int any = 1;
    while (any && now_ms() - t < 2000) {
        drain_reaped(); any = 0;
        for (int i = 0; i < LAB_P; i++) if (lab_pid[i]) any = 1;
        sleep_ms(20);
    }
    for (int i = 0; i < LAB_P; i++) if (lab_pid[i]) kill(lab_pid[i], SIGKILL);
    robust_lock(&S->lab_m);
    S->np = S->nr = 0;
    memset(S->alloc, 0, sizeof S->alloc); memset(S->req, 0, sizeof S->req); memset(S->maxc, 0, sizeof S->maxc);
    memset(S->pstate, 0, sizeof S->pstate);
    for (int i = 0; i < LAB_P; i++) S->abort_flag[i] = 0;
    pthread_mutex_unlock(&S->lab_m);
    cycle_seen_at = 0; cycle_str[0] = 0;
}

static void lab_start(const char *scenario) {
    lab_stop();
    if (halted) { out("EVENT workers were killed - restart the module first"); return; }
    robust_lock(&S->lab_m);
    S->granted = S->unsafe_denied = 0;
    if (!strcmp(scenario, "circular")) {
        // 3 processes, 3 single-instance resources: Pi holds Ri then asks for R(i+1)
        S->np = 3; S->nr = 3; S->hold_ms = 1200;
        for (int r = 0; r < 3; r++) S->total[r] = S->avail[r] = 1;
        for (int p = 0; p < 3; p++) {
            S->plan_n[p] = 2;
            S->plan_res[p][0] = p;           S->plan_cnt[p][0] = 1;
            S->plan_res[p][1] = (p + 1) % 3; S->plan_cnt[p][1] = 1;
            S->maxc[p][p] = 1; S->maxc[p][(p + 1) % 3] = 1;
        }
    } else {
        // random: 5 processes, 3 resource types with 2-3 instances
        S->np = 5; S->nr = 3; S->hold_ms = 900;
        for (int r = 0; r < 3; r++) S->total[r] = S->avail[r] = 2 + rand() % 2;
        for (int p = 0; p < S->np; p++) {
            int steps = 2 + rand() % 2;
            S->plan_n[p] = steps;
            for (int s = 0; s < steps; s++) {
                int r = rand() % 3, k = 1;
                if (S->maxc[p][r] + k > S->total[r]) k = 0;
                if (!k) { s--; steps--; S->plan_n[p] = steps; continue; }
                S->plan_res[p][s] = r; S->plan_cnt[p][s] = k; S->maxc[p][r] += k;
            }
        }
    }
    pthread_mutex_unlock(&S->lab_m);
    for (int p = 0; p < S->np; p++) {
        if (live_workers() == 0) pgid = 0;
        block_chld(1);
        lab_pid[p] = spawn_worker(pgid, "lab_proc", { std::to_string(p) });
        active++;
        block_chld(0);
    }
    logf_("deadlock lab started: %s scenario, %d processes, %d resources, mode %s", scenario, S->np, S->nr,
          S->lab_mode == LAB_WFG ? "wait-for graph" : "Banker");
}

// graph data from the checker (pipe)
static void on_graph(char *line) {
    out("CHECK %s", line + 6);
    char *c = strstr(line, "cycle=");
    if (!c) return;
    char cyc[64]; sscanf(c + 6, "%63s", cyc);
    if (strcmp(cyc, "-")) {
        if (strcmp(cyc, cycle_str)) {
            strcpy(cycle_str, cyc); cycle_seen_at = now_ms();
            out("DEADLOCK cycle %s", cyc);
            logf_("DEADLOCK detected, cycle P%s - alert sent to Member 1", cyc);
        } else if (now_ms() - cycle_seen_at > 2500) {
            // recovery: abort the highest-numbered process in the cycle
            int victim = -1, v; char tmp[64]; strcpy(tmp, cyc);
            for (char *t = strtok(tmp, ","); t; t = strtok(nullptr, ",")) if ((v = atoi(t)) > victim) victim = v;
            if (victim >= 0) {
                robust_lock(&S->lab_m);
                S->abort_flag[victim] = 1;
                pthread_cond_broadcast(&S->lab_cv);
                pthread_mutex_unlock(&S->lab_m);
                out("RECOVER abort P%d", victim);
                logf_("recovery: aborted P%d to break the cycle", victim);
                cycle_seen_at = now_ms();
            }
        }
    } else if (cycle_str[0]) { cycle_str[0] = 0; out("DEADLOCK none"); }
}

static void on_item(char *line) {
    int id, pr, ph, meal; double t;
    if (sscanf(line, "ITEM id=%d producer=%d phil=%d meal=%d time=%lf", &id, &pr, &ph, &meal, &t) != 5) return;
    robust_lock(&S->inbox_m);
    if (S->ib_count < RW_INBOX) {
        S->inbox[S->ib_in].id = id; S->inbox[S->ib_in].producer = pr;
        S->inbox[S->ib_in].phil = ph; S->inbox[S->ib_in].meal = meal;
        S->ib_in = (S->ib_in + 1) % RW_INBOX; S->ib_count++;
    }
    pthread_mutex_unlock(&S->inbox_m);
}

static void print_state() {
    char b[160], ws[1024] = "", rs[1024] = "";
    int rc = S->reader_count, reading = 0;
    for (int i = 0; i < RW_MAXW; i++) if (S->w[i].pid && S->w[i].state == 'R') reading++;
    for (int i = 0; i < nreaders + nwriters; i++) {
        rwworker_t w = S->w[i];
        snprintf(b, sizeof b, "%s%d:%d:%c:%c:%d:%d", i ? ";" : "", i, w.pid, w.role, w.pid ? w.state : 'F', w.ops, w.rec);
        strcat(ws, b);
    }
    for (int i = 0; i < S->nrec; i++) {
        record_t r = S->rec[i];
        snprintf(b, sizeof b, "%s%d:%d:%d:%d:%d:%d", i ? ";" : "", i, r.item_id, r.producer, r.phil, r.meal, r.version);
        strcat(rs, b);
    }
    out("STATE rc=%d reading=%d writing=%d active=%d reads=%ld writes=%ld corrupt=%ld inbox=%d", rc, reading, S->writing, active.load(),
        S->reads, S->writes, S->corrupt, S->ib_count);
    out("WORKERS %s", ws);
    out("RECS %s", rs);
    // lab matrices: rows separated by '/', values by ','
    char lab[2048], al[512] = "", rq[512] = "", mx[512] = "", av[64] = "", tot[64] = "", ps[64] = "";
    robust_lock(&S->lab_m);
    int np = S->np, nr = S->nr;
    for (int p = 0; p < np; p++) {
        for (int r = 0; r < nr; r++) {
            snprintf(b, sizeof b, "%s%d", r ? "," : (p ? "/" : ""), S->alloc[p][r]); strcat(al, b);
            snprintf(b, sizeof b, "%s%d", r ? "," : (p ? "/" : ""), S->req[p][r]); strcat(rq, b);
            snprintf(b, sizeof b, "%s%d", r ? "," : (p ? "/" : ""), S->maxc[p][r]); strcat(mx, b);
        }
        snprintf(b, sizeof b, "%c", "-RWDAU"[S->pstate[p]]); strcat(ps, b);
    }
    for (int r = 0; r < nr; r++) {
        snprintf(b, sizeof b, "%s%d", r ? "," : "", S->avail[r]); strcat(av, b);
        snprintf(b, sizeof b, "%s%d", r ? "," : "", S->total[r]); strcat(tot, b);
    }
    snprintf(lab, sizeof lab, "LAB mode=%c np=%d nr=%d total=%s avail=%s alloc=%s req=%s max=%s ps=%s granted=%ld unsafe=%ld",
             S->lab_mode == LAB_WFG ? 'W' : 'B', np, nr, tot[0] ? tot : "-", av[0] ? av : "-", al[0] ? al : "-",
             rq[0] ? rq : "-", mx[0] ? mx : "-", ps[0] ? ps : "-", S->granted, S->unsafe_denied);
    pthread_mutex_unlock(&S->lab_m);
    out("%s", lab);
}

static void handle_cmd(char *line) {
    if (!strncmp(line, "lab ", 4)) {
        if (!strcmp(line + 4, "clear")) { lab_stop(); logf_("deadlock lab cleared"); }
        else lab_start(line + 4);
    } else if (!strncmp(line, "mode ", 5)) {
        robust_lock(&S->lab_m);
        S->lab_mode = (line[5] == 'B' || line[5] == 'b') ? LAB_BANKER : LAB_WFG;
        pthread_cond_broadcast(&S->lab_cv);
        pthread_mutex_unlock(&S->lab_m);
        logf_("algorithm switched to %s", S->lab_mode == LAB_WFG ? "A: wait-for graph detection" : "B: Banker's avoidance");
    } else if (!strcmp(line, "quit")) got_quit = 1;
}

static void shutdown_all() {
    S->stop = 1;
    lab_stop();
    double t = now_ms();
    while (live_workers() && now_ms() - t < 2000) { drain_reaped(); sleep_ms(20); }
    if (live_workers() && pgid) { killpg(pgid, SIGCONT); killpg(pgid, SIGTERM); }
    t = now_ms();
    while (live_workers() && now_ms() - t < 2000) { drain_reaped(); sleep_ms(10); }
    shm_unlink(RW_SHM);
    unlink(FIFO_M2_M3);
    out("BYE");
}

int main(int argc, char **argv) {
    int nrec = 4, mode = LAB_WFG;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-r") && i + 1 < argc) nreaders = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-w") && i + 1 < argc) nwriters = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-k") && i + 1 < argc) nrec = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-o") && i + 1 < argc) ops_per_worker = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-m") && i + 1 < argc) mode = (argv[++i][0] == 'B' || argv[i][0] == 'b') ? LAB_BANKER : LAB_WFG;
    }
    if (nreaders < 0) nreaders = 0;
    if (nwriters < 0) nwriters = 0;
    if (nreaders + nwriters > RW_MAXW) { nreaders = RW_MAXW / 2; nwriters = RW_MAXW / 2; }
    if (nrec < 1) nrec = 1;
    if (nrec > RW_MAXREC) nrec = RW_MAXREC;
    srand(getpid());

    if (!isatty(STDIN_FILENO)) setpgid(0, 0);
    prctl(PR_SET_PDEATHSIG, SIGTERM);
    signal(SIGPIPE, SIG_IGN);
    set_handler(SIGINT, on_quit, 0);
    set_handler(SIGTERM, on_quit, 0);

    S = shm_create<rw_shm_t>(RW_SHM);
    S->nrec = nrec; S->read_ms = 700; S->write_ms = 900; S->lab_mode = mode;
    init_pshared_mutex(&S->rc_mutex, 1);
    init_pshared_mutex(&S->inbox_m, 1);
    init_pshared_mutex(&S->lab_m, 1);
    init_pshared_cond(&S->lab_cv);
    sem_init(&S->wrt, 1, 1);

    if (pipe(cpipe) < 0 || pipe(logpipe) < 0) die("pipe");
    // the logger thread must not take SIGCHLD: create it with SIGCHLD blocked
    block_chld(1);
    pthread_attr_t at; pthread_attr_init(&at);
    pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
    pthread_t lt; pthread_create(&lt, &at, logger, nullptr);
    pthread_attr_destroy(&at);
    block_chld(0);
    set_handler(SIGCHLD, on_chld, SA_RESTART | SA_NOCLDSTOP);

    int item_fd = fifo_reader_open(FIFO_M2_M3);
    spawn_checker();
    for (int i = 0; i < nreaders; i++) spawn_rw(i, 'R');
    for (int i = 0; i < nwriters; i++) spawn_rw(nreaders + i, 'W');
    out("INFO readers=%d writers=%d records=%d mode=%c pgid=%d manager=%d", nreaders, nwriters, nrec,
        mode == LAB_WFG ? 'W' : 'B', pgid, getpid());
    out("PGID %d", pgid);

    LineBuffer lb_cmd, lb_graph, lb_item;
    set_nonblock(STDIN_FILENO); set_nonblock(cpipe[0]);
    int stdin_open = 1;
    double last = 0;
    pid_t last_pgid = pgid;
    while (!got_quit) {
        pollfd p[3] = { { stdin_open ? STDIN_FILENO : -1, POLLIN, 0 }, { cpipe[0], POLLIN, 0 }, { item_fd, POLLIN, 0 } };
        if (poll(p, 3, 100) > 0) {
            if (p[0].revents & (POLLIN | POLLHUP)) if (lb_cmd.read(STDIN_FILENO, handle_cmd) == 0) stdin_open = 0;
            if (p[1].revents & POLLIN) lb_graph.read(cpipe[0], on_graph);
            if (p[2].revents & POLLIN) lb_item.read(item_fd, on_item);
        }
        drain_reaped();
        if (pgid != last_pgid) { last_pgid = pgid; out("PGID %d", pgid); }
        if (now_ms() - last > 150) { last = now_ms(); print_state(); }
    }
    shutdown_all();
    return 0;
}
