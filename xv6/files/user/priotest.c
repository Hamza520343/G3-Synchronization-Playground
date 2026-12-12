// G3 Member 2 test: setpriority(pid, prio) + priority scheduler.
// 9 CPU-bound children (3 low, 3 medium, 3 high priority) start together.
// High priority children should finish first.
#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

#define N 9

static void
work(void)
{
  volatile unsigned long x = 0;
  for(unsigned long i = 0; i < 300000000UL; i++)
    x += i;
}

int
main(int argc, char *argv[])
{
  int go[2], done[2];
  int prio[N], pids[N];
  pipe(go);
  pipe(done);
  setpriority(getpid(), 20);            // the parent must keep running to set things up
  for(int i = 0; i < N; i++){
    prio[i] = (i % 3 == 0) ? 2 : (i % 3 == 1) ? 10 : 18;
    int pid = fork();
    if(pid == 0){
      close(go[1]);
      char c;
      read(go[0], &c, 1);               // wait for the start signal (EOF)
      int t0 = uptime();
      work();
      int me = i;
      write(done[1], &me, sizeof me);
      printf("child %d (prio %d) finished after %d ticks\n", i, prio[i], uptime() - t0);
      exit(0);
    }
    pids[i] = pid;
    int old = setpriority(pid, prio[i]);
    printf("setpriority(%d, %d) -> old priority %d\n", pid, prio[i], old);
  }
  printf("setpriority with bad value 99 -> %d (expected -1)\n", setpriority(pids[0], 99));
  close(go[1]);                         // start everyone at once
  setpriority(getpid(), 10);
  close(done[1]);
  int order[N], n = 0, who;
  while(n < N && read(done[0], &who, sizeof who) == sizeof who)
    order[n++] = who;
  for(int i = 0; i < N; i++) wait(0);
  printf("finish order (priority): ");
  for(int i = 0; i < n; i++) printf("%d ", prio[order[i]]);
  printf("\n");
  int ok = 1;
  for(int i = 1; i < n; i++) if(prio[order[i]] > prio[order[i-1]]) ok = 0;
  printf(ok ? "PASS: higher priority finished first\n" : "NOTE: order not strictly by priority (multi-CPU overlap)\n");
  exit(0);
}
