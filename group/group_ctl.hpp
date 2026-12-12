// Group feature (Member 3 part): group controller used by the GUI and by the CLI tool.
#pragma once
#include <sys/types.h>
#include <vector>

class GroupController {
public:
    // send sig to every process group in pgids with killpg(); returns elapsed ms
    static double signalGroups(const std::vector<pid_t> &pgids, int sig);
    static double pause(const std::vector<pid_t> &g);    // SIGSTOP
    static double resume(const std::vector<pid_t> &g);   // SIGCONT
    static double kill(const std::vector<pid_t> &g);     // SIGTERM (+ SIGCONT so stopped workers can die)
};
