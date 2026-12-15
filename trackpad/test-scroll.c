#define main scroll_main
#include "scroll.c"
#undef main
#include <assert.h>
int main(void)
{
    unsigned char report[HEADER + 2 * CONTACT_SIZE] = {2};
    report[30] = 2;
    report[HEADER + 18] = 1;
    report[HEADER + CONTACT_SIZE + 18] = 1;
    report[HEADER + 6] = 20;
    report[HEADER + CONTACT_SIZE + 6] = 60;
    int y;
    assert(centroid(report, sizeof(report), &y) == 1 && y == 40);
    report[HEADER + CONTACT_SIZE + 18] = 0;
    assert(centroid(report, sizeof(report), &y) == 0);
    assert(centroid(report, sizeof(report) - 1, &y) == -1);
    puts("Trackpad report checks passed");
}
