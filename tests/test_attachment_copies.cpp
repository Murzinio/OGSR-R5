// Which attachments move to copy source (r5_attachment_copies.h). Claude Sonnet 5.6 (claude-sonnet-5-6).
#include "mini_test.h"

#include "../ogsr_engine/Include/r5_attachment_copies.h"

TEST(AttachmentCopies, OnlyForWhoCopiesThem)
{
    using namespace r5_attachments;
    const unsigned all = kId | kColor | kDepth;
    CHECK(copied(false, true, true, false) == all);
    CHECK(copied(true, false, true, true) == all);
    CHECK(copied(false, false, true, false) == 0u);
    CHECK(copied(false, false, false, false) == kColor);
    CHECK(copied(false, false, false, true) == 0u);
}
