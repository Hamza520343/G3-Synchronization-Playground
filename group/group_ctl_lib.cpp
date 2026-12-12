#include "group_ctl.hpp"
#include <csignal>
#include <chrono>

double GroupController::signalGroups(const std::vector<pid_t> &pgids, int sig) {
    auto t0 = std::chrono::steady_clock::now();
    for (pid_t g : pgids) if (g > 1) killpg(g, sig);
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}
double GroupController::pause(const std::vector<pid_t> &g) { return signalGroups(g, SIGSTOP); }
double GroupController::resume(const std::vector<pid_t> &g) { return signalGroups(g, SIGCONT); }
double GroupController::kill(const std::vector<pid_t> &g) {
    double ms = signalGroups(g, SIGTERM);
    signalGroups(g, SIGCONT);            // a stopped process must run to handle SIGTERM
    return ms;
}
