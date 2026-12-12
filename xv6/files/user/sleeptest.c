// G3 Member 1 test: getsleepcount(pid)
#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

// xv6-riscv rev5 calls the sleep system call pause(). On older xv6 change this to sleep(n).
#define nap(n) pause(n)

int
main(int argc, char *argv[])
{
  int p[2];
  pipe(p);
  int pid = fork();
  if(pid == 0){
    close(p[1]);
    int before = getsleepcount(getpid());
    for(int i = 0; i < 5; i++)
      nap(1);                         // each sleep() blocks the process
    char c;
    read(p[0], &c, 1);                  // blocks until the parent writes
    printf("child  pid %d: sleepcount before = %d, after 5 x sleep(1) + 1 pipe read = %d\n",
           getpid(), before, getsleepcount(getpid()));
    exit(0);
  }
  close(p[0]);
  nap(10);
  printf("parent: getsleepcount(child %d) while it waits on the pipe = %d\n", pid, getsleepcount(pid));
  write(p[1], "x", 1);
  wait(0);
  printf("parent pid %d: own sleepcount = %d\n", getpid(), getsleepcount(getpid()));
  printf("getsleepcount(9999) for a missing pid = %d (expected -1)\n", getsleepcount(9999));
  exit(0);
}
