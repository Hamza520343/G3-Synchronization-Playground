// Member 1: Dining Philosophers - shared state between phil_manager and phil_worker
#pragma once
#include "../common/g3common.hpp"
using namespace g3;

#define PHIL_SHM (getenv("G3_PHIL_SHM") ? getenv("G3_PHIL_SHM") : "/g3_phil")
#define PHIL_MAX 16

enum { PH_THINK = 0, PH_HUNGRY = 1, PH_EAT = 2, PH_DEAD = 3 };
enum { ALGO_ORDER = 0,   // A: resource ordering (lower fork first)
       ALGO_WAITER = 1,  // B: waiter / N-1 seat limit (semaphore)
       ALGO_NAIVE = 2 }; // demo only: left then right -> can deadlock
typedef struct {
    int n, algo;
    int think_min, think_max, eat_ms;     // timing in ms
    pthread_mutex_t fork[PHIL_MAX];       // M5: one mutex per fork (robust, process-shared)
    int fork_owner[PHIL_MAX];             // -1 = on table
    sem_t seats;                          // M5: N-1 seats semaphore (algorithm B)
    int seated[PHIL_MAX];
    int state[PHIL_MAX];
    int meals[PHIL_MAX];
    double wait_total[PHIL_MAX];          // total ms spent hungry before eating
    double hungry_since[PHIL_MAX];
    double last_meal[PHIL_MAX];
    volatile int reset_gen;               // bumped on deadlock alert -> drop forks
    volatile int stop;
} phil_shm_t;
