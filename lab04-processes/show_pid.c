#include <stdio.h>
#include <unistd.h>

/* Маленька програма для перевірки PID після exec() */
int main(void)
{
    printf("New program PID=%d\n", getpid());
    return 0;
}
