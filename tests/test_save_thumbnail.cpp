#include "mini_test.h"

#include "../ogsr_engine/Include/pip_dlssg_math.h"

// A save before the first present after vid_restart keeps going without a
// thumbnail.

// Save capture can omit a missing image while ordinary screenshots and unrelated failures keep their error handling.
TEST(SaveThumbnail, OnlyAMissingImageDuringASaveIsSkipped) {
    const long noImage = static_cast<long>(0x8000FFFFu); // E_UNEXPECTED
    CHECK(pipdlssg::SkipSaveThumbnail(true, noImage));
    CHECK(!pipdlssg::SkipSaveThumbnail(false, noImage));
    CHECK(!pipdlssg::SkipSaveThumbnail(true, 0));
    CHECK(!pipdlssg::SkipSaveThumbnail(true, static_cast<long>(0x887A0005u)));
    // A captured image with no world frame since the reset is not used.
    CHECK(pipdlssg::SkipSaveThumbnail(true, 0, false));
    CHECK(!pipdlssg::SkipSaveThumbnail(false, 0, false));
    CHECK(!pipdlssg::SkipSaveThumbnail(true, static_cast<long>(0x887A0005u), false));
}

// Only a missing image on the first present allows the armed F12 path to skip capture.
TEST(SaveThumbnail, F12SkipsOnlyTheMissingFirstPresent) {
    constexpr long noImage = static_cast<long>(0x8000FFFFu);
    CHECK(pipdlssg::SkipNormalScreenshot(true, noImage, true));
    CHECK(!pipdlssg::SkipNormalScreenshot(true, noImage, false));
    CHECK(!pipdlssg::SkipNormalScreenshot(false, noImage, true));
    CHECK(!pipdlssg::SkipNormalScreenshot(true, 0, true));
    CHECK(!pipdlssg::SkipNormalScreenshot(true, static_cast<long>(0x887A0005u), true));
}

// A reset discards the previous exposure token until a new exposure is recorded.
TEST(SaveThumbnail, OldExposureDoesNotCountAfterReset) {
    CHECK(!pipdlssg::ExposureAfterReset(true, 395u, 398u));
    CHECK(!pipdlssg::ExposureAfterReset(false, 398u, 398u));
    CHECK(pipdlssg::ExposureAfterReset(true, 398u, 398u));
}
