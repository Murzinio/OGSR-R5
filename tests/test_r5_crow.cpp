
#include "mini_test.h"

#include "../ogsr_engine/Include/pip_dlssg_math.h"

using pipdlssg::PipHasCommandToken;

// Accept the whole switch at a command boundary and reject lookalikes with extra characters.
TEST(R5Crow, SwitchIsAWholeWord)
{
    CHECK(PipHasCommandToken("-r4 -r5_crow -r5_sfresh", "-r5_crow"));
    CHECK(PipHasCommandToken("-r5_crow", "-r5_crow"));
    CHECK(PipHasCommandToken("-r4\t-r5_sfresh", "-r5_sfresh"));
    CHECK(!PipHasCommandToken("-r4 -r5_crows", "-r5_crow"));
    CHECK(!PipHasCommandToken("-r4 x-r5_crow", "-r5_crow"));
    CHECK(!PipHasCommandToken("-r5_cro", "-r5_crow"));
    CHECK(!PipHasCommandToken("", "-r5_crow"));
}
