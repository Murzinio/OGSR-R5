// The scheduler's list pass (Include/sheduler_due_pass.h) against the erase-per-object loop it
// replaced, on random lists and random updates that register and unregister.
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6, Claude Code), 1 January 2027.
#include "mini_test.h"

#include "../ogsr_engine/Include/sheduler_due_pass.h"

#include <cstdint>
#include <iterator>
#include <random>
#include <string>
#include <utility>
#include <vector>

namespace
{
struct Target // What one object does when the scheduler calls it.
{
    int id = 0;
    bool needed = true;
    bool faultNeeded = false; // shedule_Needed raises: the object is dropped without an update
    bool faultUpdate = false; // shedule_Update raises: the object is not listed again
    std::uint32_t interval = 0;
    std::vector<int> dropInNeeded, dropInUpdate, addInUpdate; // ids
};

struct Item
{
    std::uint32_t timeForExecute, timeOfLastExecute;
    Target* Object; // the scheduler's member name
};

// The parts of CSheduler that ProcessStep touches.
struct Sheduler
{
    std::vector<Item> items;
    std::vector<std::pair<bool, int>> registration; // register or unregister, object id
    std::vector<Target>* objects = nullptr;
    Target* currentStep = nullptr;
    std::string log;

    void unregister(int id) // CSheduler::Unregister during a pass, normal priority.
    {
        Target* object = &(*objects)[static_cast<std::size_t>(id)];
        if (sheduler_list::clearFirst(items, object))
        {
            log += " clear" + std::to_string(id);
            return;
        }
        if (currentStep == object)
        {
            currentStep = nullptr;
            log += " self" + std::to_string(id);
            return;
        }
        registration.push_back({false, id});
        log += " later" + std::to_string(id);
    }
    void add(int id)
    {
        registration.push_back({true, id});
        log += " add" + std::to_string(id);
    }
    void applyRegistration(std::uint32_t time) // Between passes; paired entries cancel.
    {
        for (std::size_t i = 0; i < registration.size(); ++i)
        {
            Target* object = &(*objects)[static_cast<std::size_t>(registration[i].second)];
            if (!registration[i].first)
            {
                sheduler_list::clearFirst(items, object);
                continue;
            }
            bool paired = false;
            for (std::size_t j = i + 1; j < registration.size() && !paired; ++j)
                if (!registration[j].first && registration[j].second == registration[i].second)
                {
                    registration.erase(registration.begin() + static_cast<std::ptrdiff_t>(j));
                    paired = true;
                }
            if (!paired)
                items.push_back({time, time, object});
        }
        registration.clear();
    }

    bool needed(const Item& item, bool& fault)
    {
        Target& o = *item.Object;
        log += " need" + std::to_string(o.id);
        for (const int id : o.dropInNeeded)
            unregister(id);
        fault = o.faultNeeded;
        return o.needed;
    }
    // False: the update raised.
    bool update(const Item& item, std::uint32_t time)
    {
        Target& o = *item.Object;
        log += " up" + std::to_string(o.id) + "/" + std::to_string(time - item.timeOfLastExecute);
        for (const int id : o.dropInUpdate)
            unregister(id);
        for (const int id : o.addInUpdate)
            add(id);
        return !o.faultUpdate;
    }
};

// ProcessStep's loop as OGSR had it. budget: updates before the time is used up.
void oldStep(Sheduler& s, std::uint32_t time, unsigned budget)
{
    std::vector<Item> processed;
    for (std::size_t it{}; it < s.items.size();)
    {
        Item curr = s.items.at(it++);
        bool skip{curr.Object == nullptr}, shedNeed{true};
        if (curr.timeForExecute >= time)
            continue;
        if (!skip)
        {
            bool fault = false;
            shedNeed = s.needed(curr, fault);
            if (fault)
                shedNeed = true, skip = true;
        }
        s.items.erase(s.items.begin() + static_cast<std::ptrdiff_t>(--it));
        if (skip || !shedNeed)
            continue;
        s.currentStep = curr.Object;
        if (!s.update(curr, time))
            continue;
        if (!s.currentStep)
            continue;
        s.currentStep = nullptr;
        processed.push_back({time + curr.Object->interval, time, curr.Object});
        if (budget-- == 0)
            break;
    }
    s.items.insert(s.items.end(), std::make_move_iterator(processed.begin()), std::make_move_iterator(processed.end()));
}

// The same loop as xrSheduler.cpp has it now.
void newStep(Sheduler& s, std::uint32_t time, unsigned budget)
{
    std::vector<Item> processed;
    sheduler_list::DuePass pass{s.items};
    while (!pass.done())
    {
        Item curr = pass.current();
        bool skip{curr.Object == nullptr}, shedNeed{true};
        if (curr.timeForExecute >= time)
        {
            pass.keep();
            continue;
        }
        if (!skip)
        {
            bool fault = false;
            shedNeed = s.needed(curr, fault);
            if (fault)
                shedNeed = true, skip = true;
        }
        pass.take();
        if (skip || !shedNeed)
            continue;
        s.currentStep = curr.Object;
        if (!s.update(curr, time))
            continue;
        if (!s.currentStep)
            continue;
        s.currentStep = nullptr;
        processed.push_back({time + curr.Object->interval, time, curr.Object});
        if (budget-- == 0)
            break;
    }
    pass.finish();
    s.items.insert(s.items.end(), std::make_move_iterator(processed.begin()), std::make_move_iterator(processed.end()));
}

std::string dump(const Sheduler& s) // The list, the current object and the pending registrations.
{
    std::string out = "items";
    for (const Item& i : s.items)
        out += " " + std::to_string(i.Object ? i.Object->id : -1) + "@" + std::to_string(i.timeForExecute) + "," +
            std::to_string(i.timeOfLastExecute);
    out += " current " + std::to_string(s.currentStep ? s.currentStep->id : -1) + " pending";
    for (const auto& r : s.registration)
        out += " " + std::to_string(r.first) + ":" + std::to_string(r.second);
    return out;
}
} // namespace

TEST(ShedulerDuePass, MatchesTheErasePerObjectLoopOnRandomCases)
{
    std::mt19937 random(20270101u);
    const auto below = [&](unsigned n) { return static_cast<unsigned>(random() % n); };
    const auto chance = [&](unsigned percent) { return below(100) < percent; };
    unsigned early = 0, selfRemovals = 0, cleared = 0;
    for (unsigned round = 0; round < 5000; ++round)
    {
        const unsigned count = below(14);
        std::vector<Target> objects(count);
        for (unsigned i = 0; i < count; ++i)
        {
            Target& o = objects[i];
            o.id = static_cast<int>(i);
            o.needed = !chance(10);
            o.faultNeeded = chance(5);
            o.faultUpdate = chance(5);
            o.interval = below(4);
            const auto pick = [&](std::vector<int>& out, unsigned percent) {
                while (chance(percent))
                    out.push_back(chance(25) ? o.id : static_cast<int>(below(count)));
            };
            pick(o.dropInNeeded, 10);
            pick(o.dropInUpdate, 30);
            pick(o.addInUpdate, 10);
        }
        Sheduler old, now;
        old.objects = now.objects = &objects;
        const unsigned listed = count ? below(20) : 0;
        for (unsigned i = 0; i < listed; ++i)
        {
            const Item item{below(6), 0, chance(10) ? nullptr : &objects[below(count)]}; // duplicates too
            old.items.push_back(item);
            now.items.push_back(item);
        }
        for (std::uint32_t time = 3; time < 11; ++time)
        {
            const unsigned budget = chance(50) ? 1000u : below(5);
            oldStep(old, time, budget);
            newStep(now, time, budget);
            early += budget < 5;
            CHECK_EQ(now.log, old.log);
            CHECK_EQ(dump(now), dump(old));
            if (now.log != old.log || dump(now) != dump(old))
                return; // one case is enough to read
            selfRemovals += old.log.find(" self") != std::string::npos;
            cleared += old.log.find(" clear") != std::string::npos;
            old.applyRegistration(time);
            now.applyRegistration(time);
        }
    }
    // The random cases reach the paths that matter.
    CHECK(early > 1000);
    CHECK(selfRemovals > 100);
    CHECK(cleared > 100);
}

TEST(ShedulerDuePass, AListClearedDuringAPassIsNotErasedPastItsEnd)
{
    Target object;
    std::vector<Item> items(4, Item{0, 0, &object});
    sheduler_list::DuePass pass{items};
    pass.keep();
    pass.take();
    items.clear();
    CHECK(pass.done());
    pass.finish();
    CHECK(items.empty());
}
