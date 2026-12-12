// Member 3: writer program - one writer THREAD; stores the item log from Member 2 into
// the record store (exclusive access through the wrt semaphore).
#include "rw_shm.hpp"
static rw_shm_t *S; static int slot, ops;

static void *writer_thread(void *) {
    for (int k = 0; k < ops && !S->stop; k++) {
        S->w[slot].state = 'I';
        sleep_ms(600 + rand() % 900);
        int id = -1, prod = -1, phil = -1, meal = -1;
        robust_lock(&S->inbox_m);
        if (S->ib_count) {
            id = S->inbox[S->ib_out].id; prod = S->inbox[S->ib_out].producer;
            phil = S->inbox[S->ib_out].phil; meal = S->inbox[S->ib_out].meal;
            S->ib_out = (S->ib_out + 1) % RW_INBOX; S->ib_count--;
        }
        pthread_mutex_unlock(&S->inbox_m);
        int r = rand() % S->nrec;
        S->w[slot].rec = r;
        S->w[slot].state = 'Q';
        while (sem_wait_ms(&S->wrt, 100) != 0) if (S->stop) return nullptr;
        S->writing = 1;
        S->w[slot].state = 'X';
        record_t *R = &S->rec[r];             // write slowly, so a missing lock would show corruption
        R->item_id = id; R->producer = prod;
        sleep_ms(S->write_ms / 2);
        R->phil = phil; R->meal = meal; R->writer = getpid() % 100000; R->version++;
        if (id >= 0) snprintf(R->text, sizeof R->text, "item %d from P%d (phil %d meal %d)", id, prod, phil, meal);
        else snprintf(R->text, sizeof R->text, "local note v%d", R->version);
        sleep_ms(S->write_ms / 2);
        R->checksum = rec_sum(R);
        __atomic_add_fetch(&S->writes, 1, __ATOMIC_SEQ_CST);
        S->writing = 0;
        sem_post(&S->wrt);
        S->w[slot].ops++;
    }
    S->w[slot].state = 'F';
    return nullptr;
}

int main(int argc, char **argv) {
    if (argc < 3) return 1;
    slot = atoi(argv[1]); ops = atoi(argv[2]);
    srand(getpid());
    S = shm_attach<rw_shm_t>(RW_SHM);
    pthread_t t; pthread_create(&t, nullptr, writer_thread, nullptr); pthread_join(t, nullptr);
    return 0;
}
