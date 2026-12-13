#include <stdio.h>

#include "test.h"

unsigned test_checks = 0u;
unsigned test_failures = 0u;

void test_record(int ok, const char *file, int line, const char *expr)
{
    test_checks++;
    if (!ok) {
        test_failures++;
        printf("FAIL %s:%d: %s\n", file, line, expr);
    }
}

int main(void)
{
    printf("can-bus-lab host tests\n");
    printf("----------------------\n");

    printf("codecs from dbc/vehicle.dbc\n");
    test_codecs();

    printf("bus, arbitration, filters, error counters\n");
    test_bus();

    printf("dashboard: decode, stale signal fault, recovery\n");
    test_dashboard();

    printf("----------------------\n");
    printf("%u checks, %u failed\n", test_checks, test_failures);
    return (test_failures == 0u) ? 0 : 1;
}
