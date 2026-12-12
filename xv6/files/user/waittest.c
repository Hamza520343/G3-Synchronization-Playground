// G3 Member 3 test: getwaittime(pid) = ticks spent RUNNABLE, reset on exit.
#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

// xv6-riscv rev5 calls the sleep system call pause(). On older xv6 change this to sleep(n).
#define nap(n) pause(n)

#define N 6

int
main(int argc, char *argv[])
{
  int pids[N];
  int sync[2];
  pipe(sync);
  for(int i = 0; i < N; i++){
    int pid = fork();
    if(pid == 0){
      close(sync[1]);
      char c;
      read(sync[0], &c, 1);             // block until the parent says exit
      volatile unsigned long x = 0;
      for(unsigned long k = 0; k < 1500000000UL; k++) x += k;   // compete for CPUs
      printf("child %d: my wait time = %d ticks\n", getpid(), getwaittime(getpid()));
      exit(0);
    }
    pids[i] = pid;
  }
  printf("before running: getwaittime(%d) = %d\n", pids[0], getwaittime(pids[0]));
  close(sync[1]);                        // all children become RUNNABLE together
  nap(5);
  for(int i = 0; i < N; i++)
    printf("while running: getwaittime(%d) = %d\n", pids[i], getwaittime(pids[i]));
  for(int i = 0; i < N; i++) wait(0);
  printf("after exit: getwaittime(%d) = %d (expected -1, the process is gone)\n", pids[0], getwaittime(pids[0]));
  printf("getwaittime(9999) = %d (expected -1)\n", getwaittime(9999));
  exit(0);
}
