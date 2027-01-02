// Moving casters recorded once per frame (level_caster_once.h): what is taken again gives the same draws as
// building every record, and every change of what a record was made from makes a new one.
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6).

#include <array>
#include <cstdint>
#include <cstring>
#include <memory>
#include <random>
#include <string_view>
#include <vector>

#include "level_caster_once.h"
#include "level_model_assets.h"
#include "side.h"

namespace
{
using level_caster_once::Cache;
using level_caster_once::Key;
using level_caster_once::Pose;
using level_caster_once::Source;
using level_shadow_model::Draw;

// The live side of one caster, as the engine holds it: its object matrix and its bones.
struct Caster
{
    float lod = 0.5f;
    float matrix[16]{};
    std::vector<level_skin::Bone> bones;
};

Source sourceOf(const Caster& caster, std::uint32_t object)
{
    Source s;
    s.lod = caster.lod;
    s.object = object;
    std::memcpy(s.objectWorld, caster.matrix, sizeof(s.objectWorld));
    return s;
}

// The old path: everything from the live side, every time. map stands for the light matrix.
Draw build(const Caster& caster, std::uint32_t object, std::uint32_t ordinal, float map)
{
    Draw d;
    d.ordinal = ordinal;
    d.type = 5;
    d.object = object;
    d.model = 100 + object;
    d.lod = caster.lod;
    d.count = 3;
    d.vertices = 3;
    std::memcpy(d.objectWorld, caster.matrix, sizeof(d.objectWorld));
    std::memcpy(d.world, caster.matrix, sizeof(d.world));
    for (int i = 0; i < 16; ++i)
        d.wvp[i] = d.world[i] * map;
    d.palette = caster.bones;
    return d;
}

bool sameBones(const Cache::Entry& entry, const Caster& caster)
{
    return level_caster_once::samePalette(entry.record.palette,
        [&](std::size_t i, float(&rows)[12]) { std::memcpy(rows, caster.bones[i].rows, sizeof(rows)); });
}

std::vector<Caster> casters(std::size_t count)
{
    std::vector<Caster> out(count);
    for (std::size_t c = 0; c < count; ++c)
    {
        out[c].matrix[0] = out[c].matrix[5] = out[c].matrix[10] = out[c].matrix[15] = 1.f;
        out[c].matrix[12] = static_cast<float>(c);
        out[c].bones.resize(2 + c);
        for (std::size_t b = 0; b < out[c].bones.size(); ++b)
            out[c].bones[b].rows[0] = static_cast<float>(c * 10 + b);
    }
    return out;
}
} // namespace

TEST(CasterOnce, ASharedPaletteIsOneBlockUntilWritten)
{
    level_shadow_model::Palette a;
    a.share();
    CHECK(a.empty() && a.block() == nullptr && a.vector().empty());
    a = std::vector<level_skin::Bone>(3);
    const level_shadow_model::Palette copy = a;
    CHECK(copy.block() != a.block() && copy.size() == 3u); // its own bones until shared
    const void* shared = a.block();
    a.share();
    CHECK(a.block() == shared); // moved, not copied
    level_shadow_model::Palette b = a;
    CHECK(a.block() == b.block() && b.size() == 3u);
    b.own()[1].rows[2] = 5.f;
    CHECK(a.block() != b.block());
    CHECK(a[1].rows[2] == 0.f && b[1].rows[2] == 5.f);
    const void* own = b.block();
    b.own()[0].rows[0] = 1.f; // already its own: no new copy
    CHECK(b.block() == own);
    b.clear();
    CHECK(b.empty() && a.size() == 3u);
    a = std::vector<level_skin::Bone>{};
    CHECK(a.block() == nullptr);
}

TEST(CasterOnce, EveryChangeOfTheSourceMissesAndANewFrameForgets)
{
    const std::vector<Caster> live = casters(1);
    int visual = 0, pass = 0, otherPass = 0;
    Cache cache;
    cache.begin(7, false);
    const Key key{&visual, &pass};
    const Source source = sourceOf(live[0], 3);
    const auto posed = [&](const Cache::Entry& e) { return sameBones(e, live[0]); };
    CHECK(cache.find(key, source, posed) == nullptr);
    Draw first = build(live[0], 3, 0, 1.f);
    cache.put(key, source, Pose{}, first);
    CHECK(cache.find(key, source, posed) != nullptr);
    CHECK(cache.find(key, source, posed)->record.palette.block() == first.palette.block());
    CHECK(cache.find(Key{&visual, &otherPass}, source, posed) == nullptr);
    Source changed = source;
    changed.lod = 0.4f;
    CHECK(cache.find(key, changed, posed) == nullptr);
    changed = source;
    changed.object = 4;
    CHECK(cache.find(key, changed, posed) == nullptr);
    changed = source;
    changed.alphaRef = 0.25f;
    CHECK(cache.find(key, changed, posed) == nullptr);
    changed = source;
    changed.objectWorld[13] = 2.f;
    CHECK(cache.find(key, changed, posed) == nullptr);
    CHECK(cache.find(key, source, [](const Cache::Entry&) { return false; }) == nullptr);
    cache.begin(7, false);
    CHECK(cache.find(key, source, posed) != nullptr); // the same view of the same frame
    cache.begin(7, true);
    CHECK(cache.find(key, source, posed) == nullptr); // the scope's view
    cache.put(key, source, Pose{}, first);
    cache.begin(8, true);
    CHECK(cache.size() == 0u);
}

// Faces in a row, casters in every face, poses that change between faces: taking the kept record and adding the
// ordinal and the map matrix gives the draw that building it would give.
TEST(CasterOnce, ReusedRecordsEqualBuiltOnes)
{
    std::vector<Caster> live = casters(6);
    std::array<int, 6> visual{};
    int pass = 0;
    std::mt19937 random(11);
    Cache cache;
    cache.begin(1, false);
    unsigned made = 0, again = 0, changes = 0;
    for (std::uint32_t face = 0; face < 200; ++face)
    {
        const std::uint32_t victim = random() % live.size();
        const std::uint32_t what = random() % 8;
        if (what == 0)
            live[victim].bones[random() % live[victim].bones.size()].rows[random() % 12] += 1.f;
        else if (what == 1)
            live[victim].matrix[12] += 1.f;
        else if (what == 2)
            live[victim].lod = live[victim].lod == 0.5f ? 0.25f : 0.5f;
        changes += what < 3 ? 1u : 0u;
        const float map = 1.f + static_cast<float>(face);
        for (std::uint32_t c = 0; c < live.size(); ++c)
        {
            const Draw old = build(live[c], c, c, map);
            const Key key{&visual[c], &pass};
            const Source source = sourceOf(live[c], c);
            Draw drawn;
            if (const auto* kept = cache.find(key, source, [&](const Cache::Entry& e) { return sameBones(e, live[c]); }))
            {
                drawn = kept->record;
                drawn.ordinal = c;
                for (int i = 0; i < 16; ++i)
                    drawn.wvp[i] = drawn.world[i] * map;
                ++again;
            }
            else
            {
                drawn = build(live[c], c, c, map);
                cache.put(key, source, Pose{}, drawn);
                ++made;
            }
            CHECK(level_caster_once::difference(old, drawn) == nullptr);
        }
    }
    CHECK(made + again == 200u * 6u);
    CHECK(made <= 6u + changes);
    CHECK(made > 6u && again > made);
}

// A sun cascade records a cutout caster with image X. Later in the frame a sequence of X fails to load and the
// image cache refuses the name from then on. A lamp face is then refused the same with the record kept (switch on)
// as with a record built anew (switch off).
TEST(CasterOnce, AKeptCutoutIsRefusedLikeANewOne)
{
    const auto image = std::make_shared<level_model_surface::Image>();
    image->name = "act\\x";
    image->width = image->height = 4;
    image->levels = 1;
    image->format = level_texture::Format::RGBA8;
    image->bytes.assign(64, 0xAB);
    image->hash = level_model_surface::hashBytes(image->bytes.data(), image->bytes.size());
    level_model_surface::FailedNames failed;
    const auto resolve = [&](const char* name) -> std::shared_ptr<const level_model_surface::Image> {
        return failed.known(name) ? nullptr : image;
    };
    const std::vector<Caster> live = casters(1);
    int visual = 0, pass = 0;
    const Key key{&visual, &pass};
    const Source source = sourceOf(live[0], 3);
    const auto posed = [&](const Cache::Entry& e) { return sameBones(e, live[0]); };
    Cache cache;
    cache.begin(1, false);

    Draw sun = build(live[0], 3, 0, 1.f);
    CHECK(level_caster_once::cutoutImage(sun, "act\\x", 0.3f, resolve) == nullptr);
    cache.put(key, source, Pose{}, sun);

    const auto* kept = cache.find(key, source, posed);
    CHECK(kept != nullptr);
    Draw again = kept->record;
    CHECK(level_caster_once::cutoutImage(again, "act\\x", 0.3f, resolve) == nullptr);
    CHECK(again.alpha == sun.alpha && again.alphaRef == sun.alphaRef);

    failed.remember("act\\x");
    Draw built = build(live[0], 3, 1, 2.f); // switch off
    CHECK(std::string_view(level_caster_once::cutoutImage(built, "act\\x", 0.3f, resolve)) == "cutout_image_missing");
    again = cache.find(key, source, posed)->record; // switch on
    CHECK(std::string_view(level_caster_once::cutoutImage(again, "act\\x", 0.3f, resolve)) == "cutout_image_missing");
}

TEST(CasterOnce, DifferenceNamesEveryField)
{
    const std::vector<Caster> live = casters(1);
    const Draw a = build(live[0], 3, 1, 2.f);
    CHECK(level_caster_once::difference(a, a) == nullptr);
    const auto differs = [&](std::string_view field, auto change) {
        Draw b = a;
        change(b);
        const char* found = level_caster_once::difference(a, b);
        return found != nullptr && field == found;
    };
    CHECK(differs("ordinal", [](Draw& d) { ++d.ordinal; }));
    CHECK(differs("type", [](Draw& d) { ++d.type; }));
    CHECK(differs("object", [](Draw& d) { ++d.object; }));
    CHECK(differs("child", [](Draw& d) { ++d.child; }));
    CHECK(differs("model", [](Draw& d) { ++d.model; }));
    CHECK(differs("lod", [](Draw& d) { d.lod += 0.1f; }));
    CHECK(differs("window", [](Draw& d) { d.first += 3; }));
    CHECK(differs("window", [](Draw& d) { d.count += 3; }));
    CHECK(differs("window", [](Draw& d) { ++d.vertices; }));
    CHECK(differs("objectWorld", [](Draw& d) { d.objectWorld[14] += 1.f; }));
    CHECK(differs("world", [](Draw& d) { d.world[12] += 1.f; }));
    CHECK(differs("wvp", [](Draw& d) { d.wvp[3] += 1.f; }));
    CHECK(differs("mesh", [](Draw& d) { d.mesh = std::make_shared<level_shadow_model::Mesh>(); }));
    CHECK(differs("palette", [](Draw& d) { d.palette.own()[1].rows[11] += 1.f; }));
    CHECK(differs("palette", [](Draw& d) { d.palette.resize(3); }));
    CHECK(differs("alpha", [](Draw& d) { d.alpha = std::make_shared<level_model_surface::Image>(); }));
    CHECK(differs("alphaRef", [](Draw& d) { d.alphaRef = 0.5f; }));
}

TEST(CasterOnce, TallyRows)
{
    level_caster_once::Tally tally;
    CHECK(tally.due(5)); // at once, also when nothing was compared
    CHECK(!tally.due(6) && !tally.due(604));
    CHECK(tally.due(605));
    CHECK(!tally.add(nullptr));
    unsigned rows = 0;
    for (int i = 0; i < 30; ++i)
        rows += tally.add("world") ? 1u : 0u;
    CHECK(rows == level_caster_once::Tally::kDifferenceRows);
    CHECK(tally.checked == 31u && tally.differences == 30u);
    CHECK(std::string_view(tally.last) == "world");
}
