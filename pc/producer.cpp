// Member 2: producer program - runs one producer THREAD (M4).
// Takes meal events from Member 1 as items when available, otherwise makes its own.
#include "pc_shm.hpp"

static pc_shm_t *S;
static int id;

static void *producer_thread(void *) {
    sigset_t old;
    while (!S->stop) {
        if (S->producers_paused) { S->pstate[id] = W_PAUSED; sleep_ms(50); continue; }
        S->pstate[id] = W_WORK;
        sleep_ms(jitter(S->prod_ms));                       // "produce"
        item_t it{ 0, id, -1, -1, now_ms() };   // id, producer, phil, meal, time
        robust_lock(&S->mutex);
        if (S->max_items && S->next_item_id >= S->max_items) { pthread_mutex_unlock(&S->mutex); break; }
        it.id = S->next_item_id++;
        if (S->ib_count > 0) {                              // a meal event from Member 1
            item_t m = S->inbox[S->ib_out];
            S->ib_out = (S->ib_out + 1) % PC_INBOX; S->ib_count--;
            it.phil = m.phil; it.meal = m.meal;
        }
        pthread_mutex_unlock(&S->mutex);

        S->pstate[id] = W_TURN;
        gate_enter(S, PROD, id);                            // M6: FCFS or RR decides who is next
        S->pstate[id] = W_SLOT;
        while (sem_wait_ms(&S->empty, 100) != 0) if (S->stop) { gate_leave(S, PROD, id); return nullptr; }

        cs_block(&old);                                     // SIGUSR1/SIGINT blocked in CS
        robust_lock(&S->mutex);
        S->pstate[id] = W_CS;
        S->buf[S->in] = it;
        S->in = (S->in + 1) % S->size;
        S->count++;
        if (S->count > S->size || S->count < 0) S->violations++;
        pthread_mutex_unlock(&S->mutex);
        cs_unblock(&old);

        sem_post(&S->full);
        S->produced[id]++;
        gate_leave(S, PROD, id);
    }
    S->pstate[id] = W_DONE;
    return nullptr;
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: producer id\n"); return 1; }
    id = atoi(argv[1]);
    srand(getpid());
    S = shm_attach<pc_shm_t>(PC_SHM);
    pthread_t th;
    pthread_create(&th, nullptr, producer_thread, nullptr);
    pthread_join(th, nullptr);
    return 0;
}
