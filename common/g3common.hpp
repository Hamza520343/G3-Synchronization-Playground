// Synchronization Playground (G3) - shared C++ helpers for all modules
#pragma once
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cerrno>
#include <csignal>
#include <ctime>
#include <string>
#include <vector>
#include <functional>
#include <unistd.h>
#include <fcntl.h>
#include <pthread.h>
#include <semaphore.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <sys/wait.h>

#define FIFO_M1_M2 "/tmp/g3_m1_m2"   // phil_manager -> pc_manager : meal events
#define FIFO_M2_M3 "/tmp/g3_m2_m3"   // pc_manager   -> rw_manager : consumed items
#define FIFO_M3_M1 "/tmp/g3_m3_m1"   // checker      -> phil_manager : deadlock alert

namespace g3 {

double now_ms();                        // monotonic clock in milliseconds
void   sleep_ms(double ms);
void   out(const char *fmt, ...) __attribute__((format(printf, 1, 2)));   // thread-safe line to stdout (GUI)
[[noreturn]] void die(const char *what);

// ---------- POSIX shared memory ----------
void *shm_create_raw(const std::string &name, size_t size);
void *shm_attach_raw(const std::string &name, size_t size);
template <class T> T *shm_create(const std::string &name) { return static_cast<T *>(shm_create_raw(name, sizeof(T))); }
template <class T> T *shm_attach(const std::string &name) { return static_cast<T *>(shm_attach_raw(name, sizeof(T))); }

// ---------- process-shared sync objects ----------
void init_pshared_mutex(pthread_mutex_t *m, bool robust);
void init_pshared_cond(pthread_cond_t *c);
int  robust_lock(pthread_mutex_t *m);              // handles EOWNERDEAD
int  robust_timedlock(pthread_mutex_t *m, int ms); // 0 ok, ETIMEDOUT
int  sem_wait_ms(sem_t *s, int ms);                // 0 ok, -1 timeout
void cond_wait_ms(pthread_cond_t *c, pthread_mutex_t *m, int ms);

// RAII lock guard for a robust process-shared mutex
class ShmLock {
public:
    explicit ShmLock(pthread_mutex_t *m) : m_(m) { robust_lock(m_); }
    ~ShmLock() { pthread_mutex_unlock(m_); }
    ShmLock(const ShmLock &) = delete;
    ShmLock &operator=(const ShmLock &) = delete;
private:
    pthread_mutex_t *m_;
};

// ---------- signals ----------
void set_handler(int sig, void (*h)(int), int flags);

// ---------- child processes ----------
void  child_common_setup(pid_t pgid);   // setpgid + die with parent + default signals
// fork + exec one worker program into the worker process group pgid (0 = start a new group)
pid_t spawn_worker(pid_t &pgid, const std::string &prog, const std::vector<std::string> &args);

// ---------- FIFOs ----------
int fifo_reader_open(const char *path);   // mkfifo + open O_RDWR (never blocks, never sees EOF)

// FIFO writer that survives the reader going away (EPIPE) and coming back
class FifoWriter {
public:
    explicit FifoWriter(std::string path) : path_(std::move(path)) {}
    ~FifoWriter() { close(); }
    bool write(const std::string &line);   // true = sent, false = dropped
    void close();
    long sent = 0, dropped = 0, epipe = 0;
private:
    std::string path_;
    int fd_ = -1;
    double last_try_ = -1e9;
};

// splits non-blocking input into lines
class LineBuffer {
public:
    // reads what is available, calls cb for each full line.
    // returns 0 on EOF, -1 if nothing to read, >0 bytes read
    int read(int fd, const std::function<void(char *)> &cb);
private:
    char buf_[8192];
    int len_ = 0;
};

void set_nonblock(int fd);
const std::string &self_dir();      // directory of the running executable

} // namespace g3
