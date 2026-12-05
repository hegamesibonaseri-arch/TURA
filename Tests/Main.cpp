#include "TestRunner.h"

// Entry point for the Tura unit tests (built when TURA_BUILD_TESTS=ON).
// Returns 0 when everything passes, 1 otherwise, so `ctest` fails the build.
int main()
{
    return tura_test::Registry::get().runAll();
}
