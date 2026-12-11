#include "g3common.hpp"
#include <cstdarg>
#include <climits>
#include <mutex>
#include <sys/prctl.h>

namespace g3 {

static std::mutex out_lock;

double now_ms() {
    timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

void sleep_ms(double ms) {
    if (ms <= 0) return;
    timespec ts{ static_cast<time_t>(ms / 1000), static_cast<long>((ms - static_cast<long>(ms / 1000) * 1000) * 1e6) };
    while (nanosleep(&ts, &ts) == -1 && errno == EINTR) {}
}

void out(const char *fmt, ...) {
    char buf[4096];
    va_list ap; va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof buf - 2, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if (n > static_cast<int>(sizeof buf) - 2) n = sizeof buf - 2;
    buf[n++] = '\n';
    std::lock_guard<std::mutex> g(out_lock);
    ssize_t off = 0;
    while (off < n) {
        ssize_t w = ::write(STDOUT_FILENO, buf + off, n - off);
        if (w < 0) { if (errno == EINTR) continue; break; }
        off += w;
    }
}

void die(const char *what) { perror(what); exit(1); }

void *shm_create_raw(const std::string &name, size_t size) {
    shm_unlink(name.c_str());
    int fd = shm_open(name.c_str(), O_CREAT | O_RDWR, 0600);
    if (fd < 0) die("shm_open");
    if (ftruncate(fd, size) < 0) die("ftruncate");
    void *p = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (p == MAP_FAILED) die("mmap");
    ::close(fd);
    memset(p, 0, size);
    return p;
}

void *shm_attach_raw(const std::string &name, size_t size) {
    int fd = shm_open(name.c_str(), O_RDWR, 0600);
    if (fd < 0) die("shm_open(attach)");
    void *p = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (p == MAP_FAILED) die("mmap(attach)");
    ::close(fd);
    return p;
}

void init_pshared_mutex(pthread_mutex_t *m, bool robust) {
    pthread_mutexattr_t a; pthread_mutexattr_init(&a);
    pthread_mutexattr_setpshared(&a, PTHREAD_PROCESS_SHARED);
    if (robust) pthread_mutexattr_setrobust(&a, PTHREAD_MUTEX_ROBUST);
    pthread_mutex_init(m, &a);
    pthread_mutexattr_destroy(&a);
}

void init_pshared_cond(pthread_cond_t *c) {
    pthread_condattr_t a; pthread_condattr_init(&a);
    pthread_condattr_setpshared(&a, PTHREAD_PROCESS_SHARED);
    pthread_condattr_setclock(&a, CLOCK_MONOTONIC);
    pthread_cond_init(c, &a);
    pthread_condattr_destroy(&a);
}

static timespec abs_after(int ms, clockid_t clk) {
    timespec ts; clock_gettime(clk, &ts);
    ts.tv_sec += ms / 1000;
    ts.tv_nsec += (ms % 1000) * 1000000L;
    if (ts.tv_nsec >= 1000000000L) { ts.tv_sec++; ts.tv_nsec -= 1000000000L; }
    return ts;
}

int robust_lock(pthread_mutex_t *m) {
    int r = pthread_mutex_lock(m);
    if (r == EOWNERDEAD) { pthread_mutex_consistent(m); r = 0; }   // previous owner died: recover
    return r;
}

int robust_timedlock(pthread_mutex_t *m, int ms) {
    timespec ts = abs_after(ms, CLOCK_REALTIME);
    int r = pthread_mutex_timedlock(m, &ts);
    if (r == EOWNERDEAD) { pthread_mutex_consistent(m); r = 0; }
    return r;
}

int sem_wait_ms(sem_t *s, int ms) {
    timespec ts = abs_after(ms, CLOCK_REALTIME);
    while (sem_timedwait(s, &ts) == -1) {
        if (errno == EINTR) continue;
        return -1;
    }
    return 0;
}

void cond_wait_ms(pthread_cond_t *c, pthread_mutex_t *m, int ms) {
    timespec ts = abs_after(ms, CLOCK_MONOTONIC);
    if (pthread_cond_timedwait(c, m, &ts) == EOWNERDEAD) pthread_mutex_consistent(m);
}

void set_handler(int sig, void (*h)(int), int flags) {
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = h; sigemptyset(&sa.sa_mask); sa.sa_flags = flags;
    sigaction(sig, &sa, nullptr);
}

void child_common_setup(pid_t pgid) {
    setpgid(0, pgid);                    // join the module's worker process group
    prctl(PR_SET_PDEATHSIG, SIGTERM);    // never outlive the manager
    sigset_t s; sigemptyset(&s); sigprocmask(SIG_SETMASK, &s, nullptr);
    for (int i = 1; i < 32; i++) if (i != SIGKILL && i != SIGSTOP) signal(i, SIG_DFL);
}

pid_t spawn_worker(pid_t &pgid, const std::string &prog, const std::vector<std::string> &args) {
    std::string path = self_dir() + "/" + prog;
    std::vector<char *> argv;
    argv.push_back(const_cast<char *>(prog.c_str()));
    for (auto &a : args) argv.push_back(const_cast<char *>(a.c_str()));
    argv.push_back(nullptr);
    pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid == 0) {
        child_common_setup(pgid);
        execv(path.c_str(), argv.data());
        perror("execv"); _exit(127);
    }
    setpgid(pid, pgid);                  // also in the parent, so there is no race with killpg()
    if (pgid == 0) pgid = pid;
    return pid;
}

int fifo_reader_open(const char *path) {
    if (mkfifo(path, 0600) < 0 && errno != EEXIST) die("mkfifo");
    int fd = open(path, O_RDWR | O_NONBLOCK);
    if (fd < 0) die("open fifo");
    return fd;
}

bool FifoWriter::write(const std::string &line) {
    if (fd_ < 0) {
        double t = now_ms();
        if (t - last_try_ < 300) { dropped++; return false; }
        last_try_ = t;
        fd_ = open(path_.c_str(), O_WRONLY | O_NONBLOCK);   // ENXIO/ENOENT if no reader yet
        if (fd_ < 0) { dropped++; return false; }
    }
    ssize_t r = ::write(fd_, line.data(), line.size());    // < PIPE_BUF so the write is atomic
    if (r < 0) {
        if (errno == EPIPE) { epipe++; close(); }           // reader closed (SIGPIPE handled)
        dropped++;
        return false;
    }
    sent++;
    return true;
}

void FifoWriter::close() { if (fd_ >= 0) ::close(fd_); fd_ = -1; }

int LineBuffer::read(int fd, const std::function<void(char *)> &cb) {
    ssize_t r = ::read(fd, buf_ + len_, sizeof buf_ - 1 - len_);
    if (r == 0) return 0;
    if (r < 0) return -1;
    len_ += r;
    int start = 0;
    for (int i = 0; i < len_; i++) {
        if (buf_[i] == '\n') {
            buf_[i] = 0;
            if (i > start) cb(buf_ + start);
            start = i + 1;
        }
    }
    memmove(buf_, buf_ + start, len_ - start);
    len_ -= start;
    if (len_ >= static_cast<int>(sizeof buf_) - 1) len_ = 0;   // overlong garbage
    return static_cast<int>(r);
}

void set_nonblock(int fd) { fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK); }

const std::string &self_dir() {
    static std::string dir;
    if (dir.empty()) {
        char p[PATH_MAX];
        ssize_t n = readlink("/proc/self/exe", p, sizeof p - 1);
        if (n < 0) dir = ".";
        else { p[n] = 0; dir = p; dir = dir.substr(0, dir.rfind('/')); if (dir.empty()) dir = "/"; }
    }
    return dir;
}

} // namespace g3
