// Member 3: checker - watches the deadlock lab.
//   A (WFG mode):    builds the wait-for graph and looks for a cycle
//   B (Banker mode): runs the Banker's safety algorithm on the current state
// Graph data goes to rw_manager through a PIPE (M2). When a cycle is found an alert with the
// wait-for edges is written to FIFO /tmp/g3_m3_m1 for Member 1.
//
// usage: checker pipe_fd
//        checker --bench [max_n]      (experiment: RESULT n wfg_ms banker_ms)
#include "rw_shm.hpp"
#include "lab_algo.hpp"
using namespace lab;

static double bench_one_wfg(int n, int reps) {
    std::vector<unsigned char> adj((size_t)n * n);
    std::vector<int> cyc(n);
    double total = 0;
    for (int k = 0; k < reps; k++) {
        std::fill(adj.begin(), adj.end(), 0);
        // each process waits on up to 2 random others; half the runs contain a big ring
        for (int i = 0; i < n; i++) for (int e = 0; e < 2; e++) { int j = rand() % n; if (j > i) adj[i * n + j] = 1; }
        if (k % 2) for (int i = 0; i < n; i++) adj[i * n + (i + 1) % n] = 1;
        double t = now_ms();
        wfg_find_cycle(n, adj.data(), cyc.data());
        total += now_ms() - t;
    }
    return total / reps;
}

static double bench_one_banker(int n, int reps) {
    int nr = n;
    std::vector<int> av(nr), mx((size_t)n * nr), al((size_t)n * nr), seq(n);
    double total = 0;
    for (int k = 0; k < reps; k++) {
        // a safe state whose only safe order is n-1, n-2, ..., 0 : the worst case for the scan,
        // so the Banker's check really does n passes over n processes x n resources
        for (int r = 0; r < nr; r++) av[r] = 1 + rand() % 2;
        for (int i = 0; i < n; i++) for (int r = 0; r < nr; r++) {
            al[i * nr + r] = 1;
            mx[i * nr + r] = 1 + (n - 1 - i);
        }
        double t = now_ms();
        banker_safe(n, nr, av.data(), mx.data(), al.data(), seq.data());
        total += now_ms() - t;
    }
    return total / reps;
}

int main(int argc, char **argv) {
    if (argc >= 2 && !strcmp(argv[1], "--bench")) {
        int maxn = argc >= 3 ? atoi(argv[2]) : 200;
        srand(42);
        for (int n = 10; n <= maxn; n += (maxn / 10 > 0 ? maxn / 10 : 1)) {
            int reps = n < 100 ? 40 : 10;
            printf("RESULT %d %.4f %.4f\n", n, bench_one_wfg(n, reps), bench_one_banker(n, reps));
            fflush(stdout);
        }
        return 0;
    }
    if (argc < 2) { fprintf(stderr, "usage: checker pipe_fd | --bench\n"); return 1; }
    int pfd = atoi(argv[1]);
    signal(SIGPIPE, SIG_IGN);
    rw_shm_t *S = shm_attach<rw_shm_t>(RW_SHM);
    FifoWriter fw(FIFO_M3_M1);
    char last_cycle[128] = "";

    while (!S->stop) {
        sleep_ms(300);
        int np, nr, mode, alloc[LAB_P * LAB_R], req[LAB_P * LAB_R], mx[LAB_P * LAB_R], av[LAB_R], st[LAB_P];
        robust_lock(&S->lab_m);
        np = S->np; nr = S->nr; mode = S->lab_mode;
        for (int i = 0; i < np; i++) {
            st[i] = S->pstate[i];
            for (int j = 0; j < nr; j++) { alloc[i * nr + j] = S->alloc[i][j]; req[i * nr + j] = S->req[i][j]; mx[i * nr + j] = S->maxc[i][j]; }
        }
        for (int j = 0; j < nr; j++) av[j] = S->avail[j];
        pthread_mutex_unlock(&S->lab_m);
        if (np == 0) { last_cycle[0] = 0; continue; }

        // wait-for graph: p -> q if p is blocked on resource r and q holds some of r
        double t0 = now_ms();
        unsigned char adj[LAB_P * LAB_P] = {};
        for (int p = 0; p < np; p++) {
            if (st[p] != LP_WAIT) continue;
            for (int r = 0; r < nr; r++) {
                if (req[p * nr + r] <= 0 || req[p * nr + r] <= av[r]) continue;
                for (int q = 0; q < np; q++) if (q != p && alloc[q * nr + r] > 0) adj[p * np + q] = 1;
            }
        }
        int cyc[LAB_P], clen = wfg_find_cycle(np, adj, cyc);
        double t_wfg = now_ms() - t0;
        t0 = now_ms();
        int seq[LAB_P]; int safe = banker_safe(np, nr, av, mx, alloc, seq);
        double t_bank = now_ms() - t0;

        char edges[256] = "", cs[128] = "", ss[64] = "", b[16];
        for (int p = 0; p < np; p++) for (int q = 0; q < np; q++) if (adj[p * np + q]) {
            snprintf(b, sizeof b, "%s%d>%d", edges[0] ? "," : "", p, q); strcat(edges, b);
        }
        for (int i = 0; i < clen; i++) { snprintf(b, sizeof b, "%s%d", i ? "," : "", cyc[i]); strcat(cs, b); }
        if (safe) for (int i = 0; i < np; i++) { snprintf(b, sizeof b, "%s%d", i ? "," : "", seq[i]); strcat(ss, b); }

        char line[768];
        int n = snprintf(line, sizeof line, "GRAPH mode=%c edges=%s cycle=%s safe=%d seq=%s wfg_us=%.1f banker_us=%.1f\n",
                         mode == LAB_WFG ? 'W' : 'B', edges[0] ? edges : "-", cs[0] ? cs : "-", safe,
                         ss[0] ? ss : "-", t_wfg * 1000, t_bank * 1000);
        if (write(pfd, line, n) < 0 && errno == EPIPE) break;

        if (clen && strcmp(cs, last_cycle)) {         // new deadlock -> alert Member 1
            char msg[512];
            snprintf(msg, sizeof msg, "ALERT deadlock cycle=%s detect_us=%.1f\n", cs, t_wfg * 1000);
            fw.write(msg);
            for (int i = 0; i < clen; i++) {
                snprintf(msg, sizeof msg, "EDGE P%d -> P%d\n", cyc[i], cyc[(i + 1) % clen]);
                fw.write(msg);
            }
        }
        strcpy(last_cycle, cs);
    }
    fw.close();
    return 0;
}
