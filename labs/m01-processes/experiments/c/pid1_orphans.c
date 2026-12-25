// Runs as PID 1 in a new PID namespace. It starts one child that starts a grandchild and exits,
// leaving the grandchild orphaned. PID 1 waits only for its own child, so the orphan it adopts
// becomes a zombie when it ends. Only when PID 1 waits for any child does the zombie go away.
// A pipe keeps the orphan alive until PID 1 lets it end, so the order never depends on timing.
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

static void show(const char *when) {
    printf("-- %s\n", when);
    fflush(stdout);
    system("ps -o pid,ppid,stat,comm --no-headers");
}

int main(void) {
    printf("pid1: my pid is %d\n", getpid());
    int gate[2];
    pipe(gate);                                    // a pipe: gate[0] is the read end, gate[1] the write end
    pid_t child = fork();                          // child and grandchild each inherit both ends
    if (child == 0) {
        if (fork() == 0) {                         // grandchild: lives until PID 1 closes the pipe
            char byte;
            close(gate[1]);                        // drop our write end, or the read would never end
            read(gate[0], &byte, 1);               // nothing is sent: sleeps until all write ends are closed
            _exit(0);
        }
        _exit(0);                                  // child exits at once, orphaning the grandchild
    }
    close(gate[0]);                                // PID 1 never reads from the pipe
    waitpid(child, NULL, 0);                       // wait for our own child only
    show("orphan adopted (its parent is now 1)");
    close(gate[1]);                                // last write end closed: the orphan's read returns, it exits
    siginfo_t info;                                // waitid stores here which child ended (we don't use it)
    waitid(P_ALL, 0, &info, WEXITED | WNOWAIT);    // sleep until a child has ended; WNOWAIT = leave it a zombie
    show("orphan has exited, but PID 1 has not waited for it");
    int collected = 0;
    while (waitpid(-1, NULL, WNOHANG) > 0) collected++;   // collect any finished child
    printf("PID 1 collected %d finished child(ren)\n", collected);
    show("after PID 1 waited for any child");
    return 0;
}
