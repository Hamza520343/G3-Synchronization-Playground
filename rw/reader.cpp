// Member 3: reader program - one reader THREAD, does a few reads then exits
// (rw_manager's SIGCHLD handler reaps it and starts a new one).
#include "rw_shm.hpp"
static rw_shm_t *S; static int slot, ops;

static void *reader_thread(void *) {
    for (int k = 0; k < ops && !S->stop; k++) {
        S->w[slot].state = 'I';
        sleep_ms(300 + rand() % 500);
        int r = rand() % S->nrec;
        S->w[slot].rec = r;
        S->w[slot].state = 'Q';
        // entry section (readers-preference)
        robust_lock(&S->rc_mutex);
        if (++S->reader_count == 1) while (sem_wait_ms(&S->wrt, 100) != 0) if (S->stop) { pthread_mutex_unlock(&S->rc_mutex); return nullptr; }
        pthread_mutex_unlock(&S->rc_mutex);

        S->w[slot].state = 'R';
        record_t copy;                         // read the record slowly, field by field
        copy.item_id = S->rec[r].item_id; copy.producer = S->rec[r].producer;
        sleep_ms(S->read_ms / 2);
        copy.phil = S->rec[r].phil; copy.meal = S->rec[r].meal;
        copy.version = S->rec[r].version; copy.writer = S->rec[r].writer;
        memcpy(copy.text, S->rec[r].text, sizeof copy.text);
        sleep_ms(S->read_ms / 2);
        copy.checksum = S->rec[r].checksum;
        if (copy.version > 0 && rec_sum(&copy) != copy.checksum) __atomic_add_fetch(&S->corrupt, 1, __ATOMIC_SEQ_CST);
        __atomic_add_fetch(&S->reads, 1, __ATOMIC_SEQ_CST);

        // exit section
        robust_lock(&S->rc_mutex);
        if (--S->reader_count == 0) sem_post(&S->wrt);
        pthread_mutex_unlock(&S->rc_mutex);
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
    pthread_t t; pthread_create(&t, nullptr, reader_thread, nullptr); pthread_join(t, nullptr);
    return 0;
}
