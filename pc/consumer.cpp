// Member 2: consumer program - runs one consumer THREAD with a 1 MB custom stack (M4).
// Every consumed item is reported to pc_manager through a pipe (M2).
#include "pc_shm.hpp"

static pc_shm_t *S;
static int id, pipe_fd;

static void *consumer_thread(void *) {
    sigset_t old;
    char msg[160];
    while (!S->stop) {
        S->cstate[id] = W_TURN;
        gate_enter(S, CONS, id);
        S->cstate[id] = W_SLOT;
        int got = 0;
        while (!S->stop) {
            if (sem_wait_ms(&S->full, 100) == 0) { got = 1; break; }
            if (S->max_items && S->next_item_id >= S->max_items && S->count == 0) break;
        }
        if (!got) { gate_leave(S, CONS, id); break; }

        cs_block(&old);
        robust_lock(&S->mutex);
        S->cstate[id] = W_CS;
        item_t it = S->buf[S->out];
        S->buf[S->out].id = -1;
        S->out = (S->out + 1) % S->size;
        S->count--;
        if (S->count > S->size || S->count < 0) S->violations++;
        pthread_mutex_unlock(&S->mutex);
        cs_unblock(&old);

        sem_post(&S->empty);
        S->consumed[id]++;
        gate_leave(S, CONS, id);

        int len = snprintf(msg, sizeof msg, "DONE %d %d %d %d %d %.0f\n",
                           id, it.id, it.producer, it.phil, it.meal, now_ms());
        if (write(pipe_fd, msg, len) < 0 && errno == EPIPE) break;
        S->cstate[id] = W_WORK;
        sleep_ms(jitter(S->cons_ms));                       // "consume"
    }
    S->cstate[id] = W_DONE;
    return nullptr;
}

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: consumer id pipe_fd\n"); return 1; }
    id = atoi(argv[1]); pipe_fd = atoi(argv[2]);
    signal(SIGPIPE, SIG_IGN);
    srand(getpid());
    S = shm_attach<pc_shm_t>(PC_SHM);

    pthread_attr_t at; pthread_attr_init(&at);
    pthread_attr_setstacksize(&at, 1024 * 1024);           // 1 MB custom stack
    size_t ss; pthread_attr_getstacksize(&at, &ss);
    pthread_t th;
    if (pthread_create(&th, &at, consumer_thread, nullptr) != 0) die("pthread_create");
    pthread_attr_destroy(&at);
    pthread_join(th, nullptr);
    return 0;
}
