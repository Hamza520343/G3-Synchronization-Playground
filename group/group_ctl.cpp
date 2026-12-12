// Group Control (extra feature)
//   group_ctl pause|resume|kill PGID...   SIGSTOP / SIGCONT / SIGTERM to whole process groups (killpg)
//   group_ctl --bench [maxN]              experiment: time to pause N workers,
//                                         one killpg() vs N separate kill() calls
// Workers of the experiment wait with sigsuspend() and a signal set built with sigprocmask().
#include "../common/g3common.hpp"
#include "group_ctl.hpp"
using namespace g3;

static void worker() {
    sigset_t block, wait_mask;
    sigemptyset(&block); sigaddset(&block, SIGUSR1); sigaddset(&block, SIGINT);
    sigprocmask(SIG_BLOCK, &block, &wait_mask);     // keep SIGUSR1/SIGINT blocked normally
    signal(SIGUSR1, SIG_IGN);
    for (;;) sigsuspend(&wait_mask);                 // sleep atomically until any signal
}

// time from sending SIGSTOP until waitpid(WUNTRACED) saw every worker stopped
static double pause_time(pid_t pg, pid_t *pids, int n, int use_group) {
    double t = now_ms();
    if (use_group) killpg(pg, SIGSTOP);
    else for (int i = 0; i < n; i++) kill(pids[i], SIGSTOP);
    int stopped = 0, st;
    while (stopped < n) if (waitpid(-pg, &st, WUNTRACED) > 0 && WIFSTOPPED(st)) stopped++;
    double dt = now_ms() - t;
    killpg(pg, SIGCONT);
    while (stopped > 0) if (waitpid(-pg, &st, WCONTINUED) > 0 && WIFCONTINUED(st)) stopped--;
    return dt;
}

static void bench(int maxn) {
    for (int n = 2; n <= maxn; n += 2) {
        std::vector<pid_t> pids(n);
        pid_t pg = 0;
        for (int i = 0; i < n; i++) {
            pid_t p = fork();
            if (p == 0) { setpgid(0, pg); worker(); _exit(0); }
            setpgid(p, pg);                          // Member 1 part: one process group
            if (!pg) pg = p;
            pids[i] = p;
        }
        sleep_ms(30);
        double g = 0, s = 0; int reps = 15;
        for (int r = 0; r < reps; r++) { g += pause_time(pg, pids.data(), n, 1); s += pause_time(pg, pids.data(), n, 0); }
        killpg(pg, SIGKILL);
        for (int i = 0; i < n; i++) waitpid(pids[i], nullptr, 0);
        printf("RESULT %d %.4f %.4f\n", n, g / reps, s / reps);
        fflush(stdout);
    }
}

int main(int argc, char **argv) {
    if (argc >= 2 && !strcmp(argv[1], "--bench")) { bench(argc >= 3 ? atoi(argv[2]) : 40); return 0; }
    if (argc < 3) { fprintf(stderr, "usage: group_ctl pause|resume|kill PGID... | --bench [maxN]\n"); return 1; }
    std::string cmd = argv[1];
    std::vector<pid_t> groups;
    for (int i = 2; i < argc; i++) groups.push_back(atoi(argv[i]));
    double ms = cmd == "pause" ? GroupController::pause(groups)
              : cmd == "resume" ? GroupController::resume(groups) : GroupController::kill(groups);
    printf("sent %s to %zu group(s) in %.3f ms\n", cmd.c_str(), groups.size(), ms);
    return 0;
}
