// Needs R5 DX12 headers or sources (side.h); empty on a tree without them. Gate by claude-sonnet-5-6.
#include "side.h"
#if R5T_DX12

#include "mini_test.h"
#include "../ogsr_engine/Include/r5_ui_neg.h"

namespace {
// Create fixture draws with distinct names so one can be dropped independently.
std::vector<level_ui::Draw> sample()
{
    std::vector<level_ui::Draw> draws(3);
    draws[0].name = "ui\\ui_common";
    draws[1].name = "ui\\ui_cursor";
    draws[2].name = "ui\\ui_font_letterica18";
    return draws;
}
}

// Without an active negative control, keep all three fixture draws.
TEST(UiNegative, DefaultKeepsEveryDraw)
{
    const wchar_t* argv[]{L"x", L"-level_ui"};
    r5_ui_neg::Options options;
    CHECK(r5_ui_neg::parse(2, argv, options));
    CHECK(!options.any());
    auto draws = sample();
    CHECK_EQ(r5_ui_neg::apply(options, draws), size_t(0));
    CHECK_EQ(draws.size(), size_t(3));
}

// Filter out only the widget named by the drop option.
TEST(UiNegative, DropRemovesOnlyTheNamedWidget)
{
    const wchar_t* argv[]{L"x", L"-r5_ui_drop", L"UI_Cursor"};
    r5_ui_neg::Options options;
    CHECK(r5_ui_neg::parse(3, argv, options));
    auto draws = sample();
    CHECK_EQ(r5_ui_neg::apply(options, draws), size_t(1));
    CHECK_EQ(draws.size(), size_t(2));
}

// Parse blank, freeze and no-loading controls together; blanking removes all fixture draws.
TEST(UiNegative, BlankAndSwitches)
{
    const wchar_t* argv[]{L"x", L"-r5_ui_blank", L"-r5_ui_freeze", L"-r5_ui_noload"};
    r5_ui_neg::Options options;
    CHECK(r5_ui_neg::parse(4, argv, options));
    CHECK(options.blank && options.freeze && options.noLoading);
    auto draws = sample();
    CHECK_EQ(r5_ui_neg::apply(options, draws), size_t(3));
}

// Reject drop without its required value.
TEST(UiNegative, DropNeedsAValue)
{
    const wchar_t* argv[]{L"x", L"-r5_ui_drop", L"-level_ui"};
    r5_ui_neg::Options options;
    CHECK(!r5_ui_neg::parse(3, argv, options));
    CHECK(!r5_ui_neg::parse(2, argv, options));
}
#endif
