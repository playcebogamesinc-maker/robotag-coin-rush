#include "core/artifacts.hpp"

#include <utility>

namespace coin_rush {

std::string_view rarity_id(Rarity rarity) {
    switch (rarity) {
        case Rarity::Common:
            return "common";
        case Rarity::Uncommon:
            return "uncommon";
        case Rarity::Rare:
            return "rare";
        case Rarity::Legendary:
            return "legendary";
    }
    return "common";
}

int rarity_points(Rarity rarity) {
    return 1 << static_cast<int>(rarity);
}

std::array<float, 3> rarity_color(Rarity rarity) {
    switch (rarity) {
        case Rarity::Common:
            return {0.9f, 0.88f, 0.82f};
        case Rarity::Uncommon:
            return {0.25f, 0.95f, 0.35f};
        case Rarity::Rare:
            return {0.25f, 0.55f, 1.0f};
        case Rarity::Legendary:
            return {1.0f, 0.72f, 0.15f};
    }
    return {1.0f, 1.0f, 1.0f};
}

const std::array<ArtifactInfo, 5>& artifacts() {
    static const std::array<ArtifactInfo, 5> table = {{
        {"vase", "Ancient Vase", Rarity::Common},
        {"scarab", "Golden Scarab", Rarity::Common},
        {"mask", "Golden Mask", Rarity::Uncommon},
        {"crown", "Pharaoh's Crown", Rarity::Rare},
        {"anubis", "Anubis Relic", Rarity::Legendary},
    }};
    return table;
}

std::optional<Item> item_info(std::string_view item) {
    for (const ArtifactInfo& a : artifacts()) {
        if (a.id == item) return Item{&a, a.rarity, false};
    }
    constexpr std::string_view kFake = "fake_";
    if (item.substr(0, kFake.size()) != kFake) return std::nullopt;
    const std::string_view rarity = item.substr(kFake.size());
    // A fake looks like the real artifact of its rarity (Common: the scarab, the vase sits
    // just inside the entrance and is known at once).
    for (const ArtifactInfo& a : artifacts()) {
        if (rarity_id(a.rarity) == rarity && a.id != "vase") return Item{&a, a.rarity, true};
    }
    return std::nullopt;
}

Pedestals::Pedestals(std::vector<Pedestal> pedestals) : pedestals_(std::move(pedestals)) {
    load_states();
}

void Pedestals::load_states() {
    states_.assign(pedestals_.size(), State{});
    for (size_t i = 0; i < pedestals_.size(); ++i) {
        if (const std::optional<Item> item = item_info(pedestals_[i].item)) {
            states_[i].item = *item;
            states_[i].known = true;
        }
    }
    carried_ = nullptr;
    carried_id_.clear();
    vacated_ = -1;
}

void Pedestals::reset() {
    // The empty pedestal gets what was carried at the end; the swaps already moved the rest.
    if (carried_ && vacated_ >= 0) pedestals_[static_cast<size_t>(vacated_)].item = carried_id_;
    load_states();
}

int Pedestals::find(const std::string& node) const {
    for (size_t i = 0; i < pedestals_.size(); ++i) {
        if (pedestals_[i].node == node && states_[i].known) return static_cast<int>(i);
    }
    return -1;
}

Pedestals::Stop Pedestals::stop(const std::string& node, bool parked) {
    Stop out;
    if (!parked) return out;
    out.pedestal = find(node);
    if (out.pedestal < 0) return out;
    State& s = states_[static_cast<size_t>(out.pedestal)];
    if (s.item.fake) {
        out.revealed = !s.revealed;
        s.revealed = true;
    } else if (!s.taken) {
        out.offer = !carried_;
        out.swap = carried_ != nullptr;
    }
    return out;
}

bool Pedestals::take(const std::string& node, bool parked) {
    if (!parked || carried_) return false;
    const int i = find(node);
    if (i < 0) return false;
    State& s = states_[static_cast<size_t>(i)];
    if (s.item.fake || s.taken) return false;
    s.taken = true;
    carried_value_ = s.item;
    carried_ = &carried_value_;
    carried_id_ = pedestals_[static_cast<size_t>(i)].item;
    vacated_ = i;
    return true;
}

bool Pedestals::swap(const std::string& node, bool parked) {
    if (!parked || !carried_) return false;
    const int i = find(node);
    if (i < 0) return false;
    State& s = states_[static_cast<size_t>(i)];
    if (s.item.fake || s.taken) return false;
    std::swap(s.item, carried_value_);
    std::swap(pedestals_[static_cast<size_t>(i)].item, carried_id_);
    return true;
}

}  // namespace coin_rush
