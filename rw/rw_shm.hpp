// Member 3: Reader-Writer & Deadlock Lab - shared state
#pragma once
#include "../common/g3common.hpp"
using namespace g3;

#define RW_SHM "/g3_rw"
#define RW_MAXREC 8
#define RW_MAXW 16
#define RW_INBOX 128
#define LAB_P 8
#define LAB_R 6
#define LAB_STEPS 6

typedef struct {
    int item_id, producer, phil, meal;  // the consumed item from Member 2
    int version, writer;
    char text[48];
    unsigned checksum;                  // readers verify this: mismatch = corrupted record
} record_t;

typedef struct { pid_t pid; char role, state; int ops, rec; } rwworker_t;
// state: I idle, Q waiting, R reading, X writing, F finished
enum { LP_NONE = 0, LP_RUN, LP_WAIT, LP_DONE, LP_ABORT, LP_UNSAFE };
enum { LAB_WFG = 0, LAB_BANKER = 1 };

typedef struct {
    int nrec, read_ms, write_ms;
    record_t rec[RW_MAXREC];
    // M5: mutex on reader_count, semaphore for writer access
    pthread_mutex_t rc_mutex;
    int reader_count;
    sem_t wrt;
    int writing;

    pthread_mutex_t inbox_m;
    struct { int id, producer, phil, meal; } inbox[RW_INBOX];
    int ib_in, ib_out, ib_count;

    rwworker_t w[RW_MAXW];
    long reads, writes, corrupt;
    volatile int stop;

    // ---- deadlock lab: a small resource manager in shared memory ----
    pthread_mutex_t lab_m;
    pthread_cond_t lab_cv;
    int lab_mode, np, nr;
    int total[LAB_R], avail[LAB_R];
    int maxc[LAB_P][LAB_R], alloc[LAB_P][LAB_R], req[LAB_P][LAB_R];
    int plan_n[LAB_P], plan_res[LAB_P][LAB_STEPS], plan_cnt[LAB_P][LAB_STEPS];
    int hold_ms;
    int pstate[LAB_P];
    volatile int abort_flag[LAB_P];
    long granted, unsafe_denied;
} rw_shm_t;

static inline unsigned rec_sum(const record_t *r) {
    unsigned s = r->item_id * 31u + r->producer * 7u + r->phil * 13u + r->meal * 17u + r->version * 101u + r->writer;
    for (const char *c = r->text; *c; c++) s = s * 33u + (unsigned char)*c;
    return s;
}
