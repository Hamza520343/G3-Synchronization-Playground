// Member 3: lab_proc - one process of the deadlock lab. Follows its plan of resource
// requests. In WFG mode requests are granted whenever resources are free (deadlock can
// happen and is detected by the checker). In Banker mode a request is granted only if the
// resulting state is safe (deadlock is avoided).
#include "rw_shm.hpp"
#include "lab_algo.hpp"
using namespace lab;
static rw_shm_t *S; static int p;

static void release_all() {
    for (int r = 0; r < S->nr; r++) { S->avail[r] += S->alloc[p][r]; S->alloc[p][r] = 0; S->req[p][r] = 0; }
    pthread_cond_broadcast(&S->lab_cv);
}

static int safe_if_granted(int r, int k) {
    int np = S->np, nr = S->nr, av[LAB_R] = {}, mx[LAB_P * LAB_R] = {}, al[LAB_P * LAB_R] = {};
    for (int j = 0; j < nr; j++) av[j] = S->avail[j];
    for (int i = 0; i < np; i++) for (int j = 0; j < nr; j++) { mx[i * nr + j] = S->maxc[i][j]; al[i * nr + j] = S->alloc[i][j]; }
    av[r] -= k; al[p * nr + r] += k;
    return banker_safe(np, nr, av, mx, al, nullptr);
}

// returns 0 when granted, -1 when aborted by the deadlock recovery
static int request(int r, int k) {
    robust_lock(&S->lab_m);
    S->req[p][r] = k;
    S->pstate[p] = LP_WAIT;
    int counted = 0;
    for (;;) {
        if (S->abort_flag[p]) { release_all(); S->pstate[p] = LP_ABORT; pthread_mutex_unlock(&S->lab_m); return -1; }
        if (k <= S->avail[r]) {
            if (S->lab_mode == LAB_WFG || safe_if_granted(r, k)) break;
            S->pstate[p] = LP_UNSAFE;
            if (!counted) { S->unsafe_denied++; counted = 1; }
        } else S->pstate[p] = LP_WAIT;
        cond_wait_ms(&S->lab_cv, &S->lab_m, 150);
    }
    S->avail[r] -= k; S->alloc[p][r] += k; S->req[p][r] = 0;
    S->granted++;
    S->pstate[p] = LP_RUN;
    pthread_mutex_unlock(&S->lab_m);
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2) return 1;
    p = atoi(argv[1]);
    S = shm_attach<rw_shm_t>(RW_SHM);
    S->pstate[p] = LP_RUN;
    for (int s = 0; s < S->plan_n[p]; s++) {
        if (request(S->plan_res[p][s], S->plan_cnt[p][s]) != 0) return 2;
        sleep_ms(S->hold_ms);
        if (S->abort_flag[p]) break;
    }
    robust_lock(&S->lab_m);
    release_all();
    S->pstate[p] = S->abort_flag[p] ? LP_ABORT : LP_DONE;
    pthread_mutex_unlock(&S->lab_m);
    return S->abort_flag[p] ? 2 : 0;
}
