#pragma once

// The expedition's artifacts (milestone E2, docs/artifacts.md): the table of the five real ones
// and the four fakes, and the pedestal rules of a run: stop on a pedestal's node to see what is
// there, a fake is revealed when you stop on it, a real one can be taken, only one per run, and
// it stays taken (no swapping). Pure rules: the Run system (coin_rush.cpp) moves the meshes.

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/maze.hpp"

namespace coin_rush {

enum class Rarity { Common, Uncommon, Rare, Legendary };

// "common", "uncommon", "rare", "legendary" (the UI's names and the fakes' suffixes).
std::string_view rarity_id(Rarity rarity);
// Points toward unlocks (docs/expedition.md): 1, 2, 4, 8.
int rarity_points(Rarity rarity);
// The glow colour (linear RGB): Common white, Uncommon green, Rare blue, Legendary gold.
std::array<float, 3> rarity_color(Rarity rarity);

struct ArtifactInfo {
    std::string_view id;    // MazeSpot.item: "vase", "scarab", "mask", "crown", "anubis".
    std::string_view name;  // "Ancient Vase", ...
    Rarity rarity;
};

// The five real artifacts, Common to Legendary.
const std::array<ArtifactInfo, 5>& artifacts();

// What a pedestal holds (MazeSpot.item): a real artifact, or a fake ("fake_<rarity>") that looks
// like the real artifact of its rarity (`looks`) and glows like it. nullopt for an unknown item.
struct Item {
    const ArtifactInfo* looks = nullptr;  // The artifact it is, or looks like.
    Rarity rarity = Rarity::Common;
    bool fake = false;
};
std::optional<Item> item_info(std::string_view item);

// The pedestals of one run, and where each artifact stands between runs. Swapping (Vlad's
// playtest, Dec 1 2026): parked at another real artifact while carrying one, Swap puts the
// carried one on that pedestal and carries the other instead. The places stick: the next run
// starts with every artifact where the last run left it, and the pedestal the run's first
// artifact came from gets the one carried at the end (escaped or caught).
class Pedestals {
public:
    explicit Pedestals(std::vector<Pedestal> pedestals);

    // A new run: the last run's swaps become the layout (see above), every artifact back on its
    // pedestal, no fake revealed, nothing carried.
    void reset();

    // What happens this tick with the player parked on `node` (`parked` false = driving, which
    // never counts). Stopping on a fake reveals it (`revealed` true on that tick only). Stopping
    // on a real artifact that is still there offers it, or a swap when one is carried.
    struct Stop {
        int pedestal = -1;      // The pedestal stopped on, -1 = none.
        bool revealed = false;  // A fake was revealed by this stop.
        bool offer = false;     // Its artifact can be taken now (the Take button).
        bool swap = false;      // A real artifact while one is carried: the Swap button.
    };
    Stop stop(const std::string& node, bool parked);

    // Take the artifact on `node`: only while parked there, only a real one still on its
    // pedestal, only when none is carried. true = taken (carried from now on).
    bool take(const std::string& node, bool parked);
    // Swap the carried artifact for the real one on `node` (parked there): the carried one now
    // stands on that pedestal. true = swapped.
    bool swap(const std::string& node, bool parked);

    bool carrying() const { return carried_ != nullptr; }
    const Item& carried_item() const { return *carried_; }
    const std::string& carried_id() const { return carried_id_; }  // MazeSpot.item, "" = none.
    bool taken(int i) const { return state(i).taken; }  // Its pedestal is empty.
    bool revealed(int i) const { return state(i).revealed; }
    const Pedestal& pedestal(int i) const { return pedestals_[static_cast<size_t>(i)]; }
    // What pedestal i holds now (after swaps): its item ("vase", "fake_rare") and what it is.
    const std::string& item_id(int i) const { return pedestals_[static_cast<size_t>(i)].item; }
    const Item& item(int i) const { return state(i).item; }
    int size() const { return static_cast<int>(pedestals_.size()); }
    int find(const std::string& node) const;  // Pedestal on `node`, -1 = none.
    // The layout now: what each pedestal holds (pedestal order; `pedestals[i].item`).
    const std::vector<Pedestal>& layout() const { return pedestals_; }

private:
    struct State {
        Item item;
        bool known = false;  // A known item (unknown items are ignored).
        bool taken = false;
        bool revealed = false;
    };
    const State& state(int i) const { return states_[static_cast<size_t>(i)]; }
    void load_states();

    std::vector<Pedestal> pedestals_;  // Their items change with swaps.
    std::vector<State> states_;
    const Item* carried_ = nullptr;
    Item carried_value_;
    std::string carried_id_;
    int vacated_ = -1;  // The pedestal the run's first artifact came from.
};

}  // namespace coin_rush
