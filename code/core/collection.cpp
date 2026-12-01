#include "core/collection.hpp"

#include <algorithm>
#include <sstream>

#include "core/artifacts.hpp"

namespace coin_rush {

namespace {

const ArtifactInfo* find_artifact(const std::string& id) {
    for (const ArtifactInfo& a : artifacts()) {
        if (a.id == id) return &a;
    }
    return nullptr;
}

}  // namespace

bool Collection::add(const std::string& id) {
    if (!find_artifact(id) || has(id)) return false;
    ids_.push_back(id);
    return true;
}

bool Collection::has(const std::string& id) const {
    return std::find(ids_.begin(), ids_.end(), id) != ids_.end();
}

std::vector<std::string> Collection::ids() const {
    std::vector<std::string> out;
    for (const ArtifactInfo& a : artifacts()) {
        if (has(std::string(a.id))) out.emplace_back(a.id);
    }
    return out;
}

int Collection::points() const {
    int sum = 0;
    for (const std::string& id : ids_) {
        if (const ArtifactInfo* a = find_artifact(id)) sum += rarity_points(a->rarity);
    }
    return sum;
}

std::string Collection::to_text() const {
    std::string out;
    for (const std::string& id : ids()) {
        if (!out.empty()) out += ' ';
        out += id;
    }
    return out;
}

Collection Collection::from_text(const std::string& text) {
    Collection c;
    std::istringstream in(text);
    for (std::string id; in >> id;) c.add(id);
    return c;
}

}  // namespace coin_rush
