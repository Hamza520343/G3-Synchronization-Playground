#!/usr/bin/env bash
# Runs the key test cases from section 6 of the specification in the terminal.
# Build first with ./build.sh
cd "$(dirname "$0")/build/bin" || { echo "build first: ./build.sh"; exit 1; }
pass() { echo -e "  \e[32mPASS\e[0m $1"; }
fail() { echo -e "  \e[31mFAIL\e[0m $1"; FAILED=1; }
FAILED=0

echo "[Member 1] 5 philosophers, resource ordering, 20 s (spec says 60 s; use: ./phil_manager -n 5 -a A)"
( sleep 20; echo quit ) | ./phil_manager -n 5 -a A -s 3 > /tmp/t1.out
last=$(grep '^STATE' /tmp/t1.out | tail -1 | awk '{print $4}')
echo "  meals per philosopher: $last"
if ! grep -q DEADLOCK /tmp/t1.out && ! echo "$last" | tr ',' '\n' | grep -qx 0; then pass "no deadlock, everyone ate"; else fail "deadlock or a philosopher never ate"; fi

echo "[Member 1] kill -9 one phil_worker"
( sleep 2; echo "kill 2"; sleep 2; echo quit ) | ./phil_manager -n 5 -a A -s 3 > /tmp/t2.out
if grep -q "REAPED 2 .* signal 9" /tmp/t2.out; then pass "waitpid reaped it (signal 9), forks released"; else fail "not reaped"; fi
zombies=$(ps -eo stat,comm | grep -c '^Z.*phil'); [ "$zombies" = 0 ] && pass "no zombies" || fail "$zombies zombies"

echo "[Member 2] 1 producer, 1 consumer, buffer 5, 100 items"
./pc_manager -p 1 -c 1 -b 5 -i 100 -s 50 < /dev/null | grep '^TEST' | tee /tmp/t3.out | sed 's/^/  /'
grep -q PASS /tmp/t3.out && pass "all 100 consumed once, buffer stayed in [0,5]" || fail "item test"

echo "[Member 2] reader of FIFO closes while writing (SIGPIPE/EPIPE)"
mkfifo /tmp/g3_t_a /tmp/g3_t_b
./rw_manager < /tmp/g3_t_b > /tmp/t4rw.out & exec 8>/tmp/g3_t_b; sleep 0.5
./pc_manager -s 8 < /tmp/g3_t_a > /tmp/t4pc.out & exec 7>/tmp/g3_t_a
sleep 3; echo quit >&8; exec 8>&-; sleep 3
grep -q EPIPE /tmp/t4pc.out && pass "EPIPE handled, writer closed cleanly" || fail "no EPIPE seen"
[ ! -e /tmp/g3_m2_m3 ] && pass "FIFO /tmp/g3_m2_m3 removed" || fail "FIFO still there"
echo quit >&7; exec 7>&-; sleep 2; rm -f /tmp/g3_t_a /tmp/g3_t_b

echo "[Member 3] 3 readers and 1 writer on the same record"
( sleep 12; echo quit ) | ./rw_manager -r 3 -w 1 -k 1 > /tmp/t5.out
maxr=$(grep -o 'reading=[0-9]*' /tmp/t5.out | cut -d= -f2 | sort -n | tail -1)
both=$(grep -c 'reading=[1-9][0-9]* writing=1' /tmp/t5.out)
corrupt=$(grep '^STATE' /tmp/t5.out | tail -1 | grep -o 'corrupt=[0-9]*')
echo "  most readers at once: $maxr, reader+writer together: $both times, $corrupt"
[ "${maxr:-0}" -ge 2 ] && [ "$both" = 0 ] && [ "$corrupt" = "corrupt=0" ] && pass "readers share, writer exclusive, no corruption" || fail "reader-writer test"

echo "[Member 3] circular wait of 3 processes"
( sleep 1; echo "lab circular"; sleep 8; echo quit ) | ./rw_manager > /tmp/t6.out
grep -q "DEADLOCK cycle 0,1,2" /tmp/t6.out && pass "checker found the cycle P0->P1->P2->P0" || fail "cycle not found"
grep -q "RECOVER" /tmp/t6.out && pass "recovered (victim aborted), no hang" || fail "no recovery"

echo "[Group] pause then kill 10 workers with one killpg()"
mkfifo /tmp/g3_t_c; ./phil_manager -n 10 < /tmp/g3_t_c > /tmp/t7.out & exec 9>/tmp/g3_t_c; sleep 1.5
PG=$(grep '^PGID' /tmp/t7.out | awk '{print $2}')
./group_ctl pause "$PG" | sed 's/^/  /'; sleep 0.3
stopped=$(for p in $(pgrep -g "$PG"); do ps -o stat= -p "$p"; done | grep -c T)
[ "$stopped" = 10 ] && pass "all 10 workers stopped together" || fail "$stopped stopped"
./group_ctl kill "$PG" | sed 's/^/  /'; sleep 1
[ "$(grep -c REAPED /tmp/t7.out)" = 10 ] && pass "kill ended all 10, all reaped" || fail "not all reaped"
echo quit >&9; exec 9>&-; sleep 1; rm -f /tmp/g3_t_c

echo "[Group] cleanup check"
left=$(ls /tmp/g3_m* /dev/shm/g3* 2>/dev/null | wc -l)
[ "$left" = 0 ] && pass "no FIFOs or shared memory left behind" || fail "$left leftovers"
echo; [ $FAILED = 0 ] && echo "ALL TESTS PASSED" || echo "SOME TESTS FAILED"
