// Member 2: Producer-Consumer - shared state between pc_manager, producer and consumer
#pragma once
#include "../common/g3common.hpp"
using namespace g3;

#define PC_SHM (getenv("G3_PC_SHM") ? getenv("G3_PC_SHM") : "/g3_pc")
#define PC_MAXBUF 64
#define PC_MAXW 8
#define PC_INBOX 128

enum { PROD = 0, CONS = 1 };
enum { PC_FCFS = 0, PC_RR = 1 };
// worker states, shown in the GUI
enum { W_WORK = 'W', W_TURN = 'T', W_SLOT = 'S', W_CS = 'X', W_PAUSED = 'Z', W_DEAD = 'D', W_DONE = 'F' };

typedef struct {
    int id;          // global item number
    int producer;    // producer that made it
    int phil, meal;  // meal event from Member 1 (-1 if synthetic)
    double t;
} item_t;

typedef struct {
    int size, algo, nprod, ncons;
    int prod_ms, cons_ms;
    int max_items;                     // 0 = run forever
    // M5: the bounded buffer, semaphores empty/full, mutex on buffer + in/out
    item_t buf[PC_MAXBUF];
    int in, out, count;
    sem_t empty, full;
    pthread_mutex_t mutex;
    int next_item_id;
    long violations;                   // count < 0 or > size ever seen (must stay 0)
    // meal events from Member 1 waiting to become items (protected by mutex)
    item_t inbox[PC_INBOX];
    int ib_in, ib_out, ib_count;

    // M6: scheduler gate - FCFS (ticket queue) or Round Robin (rotating turn)
    pthread_mutex_t sched_m;
    pthread_cond_t sched_cv;
    unsigned long next_ticket[2], serving[2];
    int ticket_owner[2][64];
    int turn[2];
    int alive[2][PC_MAXW];

    volatile int producers_paused;     // toggled by SIGUSR1 in pc_manager
    volatile int stop;
    long produced[PC_MAXW], consumed[PC_MAXW];
    char pstate[PC_MAXW], cstate[PC_MAXW];
} pc_shm_t;

// ---- scheduler gate: decides which producer (or consumer) goes next ----
static inline int next_alive(pc_shm_t *S, int role, int from) {
    int n = role == PROD ? S->nprod : S->ncons;
    for (int k = 1; k <= n; k++) {
        int c = (from + k) % n;
        if (S->alive[role][c]) return c;
    }
    return from;
}

static inline void gate_enter(pc_shm_t *S, int role, int id) {
    robust_lock(&S->sched_m);
    if (S->algo == PC_FCFS) {
        unsigned long t = S->next_ticket[role]++;
        S->ticket_owner[role][t % 64] = id;
        while (S->serving[role] != t && !S->stop) {
            // skip tickets whose owner died
            int o = S->ticket_owner[role][S->serving[role] % 64];
            if (!S->alive[role][o]) { S->serving[role]++; pthread_cond_broadcast(&S->sched_cv); continue; }
            cond_wait_ms(&S->sched_cv, &S->sched_m, 100);
        }
    } else {
        while (S->turn[role] != id && !S->stop) {
            if (!S->alive[role][S->turn[role]]) { S->turn[role] = next_alive(S, role, S->turn[role]); continue; }
            cond_wait_ms(&S->sched_cv, &S->sched_m, 100);
        }
    }
    pthread_mutex_unlock(&S->sched_m);
}

static inline void gate_leave(pc_shm_t *S, int role, int id) {
    robust_lock(&S->sched_m);
    if (S->algo == PC_FCFS) S->serving[role]++;
    else S->turn[role] = next_alive(S, role, id);
    pthread_cond_broadcast(&S->sched_cv);
    pthread_mutex_unlock(&S->sched_m);
}

// Member 2 part of the group feature: block SIGUSR1 / SIGINT inside the buffer critical section
static inline void cs_block(sigset_t *old) {
    sigset_t s; sigemptyset(&s); sigaddset(&s, SIGUSR1); sigaddset(&s, SIGINT);
    pthread_sigmask(SIG_BLOCK, &s, old);
}
static inline void cs_unblock(sigset_t *old) { pthread_sigmask(SIG_SETMASK, old, NULL); }

static inline int jitter(int ms) { return ms <= 0 ? 0 : ms / 2 + rand() % (ms + 1); }
