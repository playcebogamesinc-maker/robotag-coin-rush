#pragma once

// The collection (milestone E5, docs/expedition.md "Collection"): the artifacts recovered by
// escaping with them, kept forever (losing a run never removes one), their points (Common 1,
// Uncommon 2, Rare 4, Legendary 8) and what the points unlock ("Location 2" at 4). Pure rules;
// the Run system (coin_rush.cpp) keeps one for the app's lifetime. It saves as text
// (`to_text` / `from_text`) so engine request #6 (save data) only has to store one string.

#include <string>
#include <vector>

namespace coin_rush {

// Points needed to unlock "Location 2" (docs/expedition.md "Unlocks").
inline constexpr int kLocation2Points = 4;

class Collection {
public:
    // Adds a real artifact ("vase", ...). true = new in the collection; false = already there or
    // not an artifact (fakes and unknown ids are never collected).
    bool add(const std::string& id);
    bool has(const std::string& id) const;
    int size() const { return static_cast<int>(ids_.size()); }
    // Its artifacts in table order (artifacts(): Common to Legendary).
    std::vector<std::string> ids() const;
    // The sum of the collected artifacts' rarity points.
    int points() const;
    bool location2_unlocked() const { return points() >= kLocation2Points; }

    // Saved form: the ids in table order, space-separated ("vase mask"). from_text skips
    // unknown ids, so an old save never breaks a newer game.
    std::string to_text() const;
    static Collection from_text(const std::string& text);

private:
    std::vector<std::string> ids_;
};

}  // namespace coin_rush
