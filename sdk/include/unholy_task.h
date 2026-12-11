// Task states, shared by the kernel scheduler and programs (schedulerAt).
#ifndef UNHOLY_TASK_H
#define UNHOLY_TASK_H

#define TASK_READY     0
#define TASK_RUNNING   1
#define TASK_SLEEPING  2
#define TASK_DEAD      3   // finished, waiting to be reaped

#endif
