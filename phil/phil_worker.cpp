// Member 1: phil_worker - one process per philosopher.
// The philosopher itself runs as a POSIX thread (M4: one thread per philosopher);
// the main thread just waits for it. Meal counts go to the manager through a pipe (M2).
#include "phil_shm.hpp"
#include <utility>

static phil_shm_t *S;
static int id, pipe_fd;

static int rnd(int a, int b) { return b <= a ? a : a + rand() % (b - a + 1); }

// lock a fork, giving up if the table is reset (deadlock alert) or we are stopping
static int take_fork(int f, int gen) {
    for (;;) {
        if (robust_timedlock(&S->fork[f], 50) == 0) { S->fork_owner[f] = id; return 0; }
        if (S->reset_gen != gen || S->stop) return -1;
    }
}
static void put_fork(int f) { S->fork_owner[f] = -1; pthread_mutex_unlock(&S->fork[f]); }

// one attempt to eat. Returns early (dropping what it holds) if the table is reset or we stop.
static void try_to_eat(int left, int right) {
    double t0 = now_ms();
    S->hungry_since[id] = t0;
    int gen = S->reset_gen;

    if (S->algo == ALGO_WAITER) {                    // B: only N-1 may sit at the table
        while (sem_wait_ms(&S->seats, 50) != 0)
            if (S->stop || S->reset_gen != gen) return;
        S->seated[id] = 1;
    }
    auto leave_seat = [] { if (S->seated[id]) { S->seated[id] = 0; sem_post(&S->seats); } };

    int first = left, second = right;
    if (S->algo == ALGO_ORDER && second < first) std::swap(first, second);   // A: lower fork first
    if (take_fork(first, gen) != 0) { leave_seat(); return; }
    if (S->algo == ALGO_NAIVE) sleep_ms(S->eat_ms / 2);   // widen the race window for the demo
    if (take_fork(second, gen) != 0) { put_fork(first); leave_seat(); return; }

    // eating
    double t1 = now_ms();
    S->wait_total[id] += t1 - t0;
    S->meals[id]++;
    S->last_meal[id] = t1;
    S->state[id] = PH_EAT;
    char msg[96];
    int len = snprintf(msg, sizeof msg, "MEAL %d %d %.0f %.1f\n", id, S->meals[id], t1, t1 - t0);
    if (write(pipe_fd, msg, len) < 0) {}             // atomic (< PIPE_BUF)
    sleep_ms(S->eat_ms);

    put_fork(second);
    put_fork(first);
    leave_seat();
}

// M4: the philosopher thread
static void *philosopher(void *) {
    int n = S->n, left = id, right = (id + 1) % n;
    while (!S->stop) {
        S->state[id] = PH_THINK;
        sleep_ms(rnd(S->think_min, S->think_max));
        if (S->stop) break;
        S->state[id] = PH_HUNGRY;
        try_to_eat(left, right);
    }
    return nullptr;
}

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: phil_worker id pipe_fd\n"); return 1; }
    id = atoi(argv[1]); pipe_fd = atoi(argv[2]);
    signal(SIGPIPE, SIG_IGN);
    srand(getpid() ^ (unsigned)now_ms());
    S = shm_attach<phil_shm_t>(PHIL_SHM);
    pthread_t th;
    pthread_create(&th, nullptr, philosopher, nullptr);
    pthread_join(th, nullptr);
    return 0;
}
