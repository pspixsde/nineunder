#include "vestiges.hpp"

#include "skill_tree.hpp"

#include "nu/platform/filesystem.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <utility>

namespace nine {
namespace {

using Json = nlohmann::json;

constexpr std::array<const char*, kVestigeCount> kIds{"stopped_count", "undertow",     "empty_husk",   "sunk_pan",
                                                      "toll_link",     "endless_hunt", "held_breath",  "fifth_stroke",
                                                      "rivers_crust",  "unfinished_sentence", "sinners_thirst", "collectors_grip"};
constexpr std::array<const char*, kVestigeRanks> kRankKeys{"faded", "restless", "unbroken"};

[[nodiscard]] std::string textOf(const Json& node, const char* key) {
    const auto it = node.find(key);
    return it != node.end() && it->is_string() ? it->get<std::string>() : std::string{};
}

[[nodiscard]] std::vector<std::vector<nu::Vec2>> runeOf(const Json& node) {
    std::vector<std::vector<nu::Vec2>> strokes;
    const auto it = node.find("rune");
    if (it == node.end() || !it->is_array()) {
        return strokes;
    }
    for (const Json& stroke : *it) {
        std::vector<nu::Vec2> points;
        for (size_t i = 0; stroke.is_array() && i + 1 < stroke.size(); i += 2) {
            if (stroke[i].is_number() && stroke[i + 1].is_number()) {
                points.push_back({stroke[i].get<float>(), stroke[i + 1].get<float>()});
            }
        }
        if (points.size() > 1) {
            strokes.push_back(std::move(points));
        }
    }
    return strokes;
}

/// One of `pool` by weight; its size if every weight is 0.
[[nodiscard]] size_t pick(std::mt19937& rng, const std::vector<float>& weights) {
    float total = 0.0f;
    for (const float w : weights) {
        total += w;
    }
    if (total <= 0.0f) {
        return weights.size();
    }
    float at = std::uniform_real_distribution<float>(0.0f, total)(rng);
    size_t last = weights.size();
    for (size_t i = 0; i < weights.size(); ++i) {
        if (weights[i] <= 0.0f) {
            continue;
        }
        last = i;
        at -= weights[i];
        if (at < 0.0f) {
            return i;
        }
    }
    return last;
}

} // namespace

const char* vestigeId(Vestige v) {
    return kIds[static_cast<size_t>(v)];
}

std::optional<Vestige> vestigeFromId(std::string_view id) {
    for (size_t i = 0; i < kVestigeCount; ++i) {
        if (id == kIds[i]) {
            return static_cast<Vestige>(i);
        }
    }
    return std::nullopt;
}

bool parseVestiges(std::string_view text, VestigeBook& book, std::vector<std::string>& warnings, std::string& error) {
    const Json root = Json::parse(text, nullptr, false);
    if (root.is_discarded() || !root.is_object() || !root.contains("vestiges") || !root["vestiges"].is_array()) {
        error = "not a JSON object with a \"vestiges\" list";
        return false;
    }
    VestigeBook out;
    std::array<bool, kVestigeCount> seen{};
    for (const Json& node : root["vestiges"]) {
        const std::string id = node.is_object() ? textOf(node, "id") : std::string{};
        const auto v = vestigeFromId(id);
        if (!v) {
            warnings.push_back("unknown vestige \"" + id + "\"");
            continue;
        }
        const size_t i = static_cast<size_t>(*v);
        if (seen[i]) {
            warnings.push_back("vestige \"" + id + "\" is there twice");
        }
        seen[i] = true;
        out.info[i] = {textOf(node, "name"), textOf(node, "line"), textOf(node, "desc"), runeOf(node)};
        if (out.info[i].name.empty() || out.info[i].desc.empty() || out.info[i].rune.empty()) {
            warnings.push_back("vestige \"" + id + "\" lacks a name, a desc or a rune");
        }
    }
    for (size_t i = 0; i < kVestigeCount; ++i) {
        if (!seen[i]) {
            warnings.push_back(std::string("vestige \"") + kIds[i] + "\" is missing");
            out.info[i].name = kIds[i];
        }
    }
    out.ranks = {"Faded", "Restless", "Unbroken"};
    if (const auto ranks = root.find("ranks"); ranks != root.end() && ranks->is_array()) {
        for (size_t i = 0; i < std::min(ranks->size(), out.ranks.size()); ++i) {
            if ((*ranks)[i].is_string()) {
                out.ranks[i] = (*ranks)[i].get<std::string>();
            }
        }
    }
    if (const auto sites = root.find("sites"); sites != root.end() && sites->is_array()) {
        for (const Json& node : *sites) {
            const auto at = node.is_object() ? node.find("at") : node.end();
            if (at == node.end() || !at->is_array() || at->size() != 2 || !(*at)[0].is_number() || !(*at)[1].is_number()) {
                warnings.push_back("a site without \"at\": [x, z]");
                continue;
            }
            out.sites.push_back({{(*at)[0].get<float>(), (*at)[1].get<float>()}, textOf(node, "slot")});
        }
    }
    book = std::move(out);
    return true;
}

bool loadVestiges(const std::filesystem::path& path, VestigeBook& book, std::vector<std::string>& warnings, std::string& error) {
    const auto text = nu::readTextFile(path);
    if (!text) {
        error = "can't read " + path.string();
        return false;
    }
    return parseVestiges(*text, book, warnings, error);
}

std::string describeVestige(std::string_view desc, const Tuning& tuning, int rank) {
    std::string filled{desc};
    const std::string key = std::string(".") + kRankKeys[static_cast<size_t>(std::clamp(rank, 1, kVestigeRanks) - 1)];
    for (size_t at = filled.find('@'); at != std::string::npos; at = filled.find('@', at)) {
        filled.replace(at, 1, key);
    }
    return describeSkill(filled, tuning);
}

int passiveSlots(const Tuning& tuning) {
    return std::clamp(tuning.vestiges.passiveSlots, 1, kMaxPassiveVestiges);
}

HeldVestige& heldIn(VestigeState& state, VestigeSlot slot) {
    return slot.active ? state.active.at(static_cast<size_t>(slot.index)) : state.passive.at(static_cast<size_t>(slot.index));
}

const HeldVestige& heldIn(const VestigeState& state, VestigeSlot slot) {
    return slot.active ? state.active.at(static_cast<size_t>(slot.index)) : state.passive.at(static_cast<size_t>(slot.index));
}

std::optional<VestigeSlot> slotOf(const VestigeState& state, Vestige v) {
    const bool active = isActive(v);
    const int count = active ? kActiveVestiges : kMaxPassiveVestiges;
    for (int i = 0; i < count; ++i) {
        if (heldIn(state, {active, i}).id == vestigeId(v)) {
            return VestigeSlot{active, i};
        }
    }
    return std::nullopt;
}

std::optional<VestigeSlot> freeSlot(const VestigeState& state, const Tuning& tuning, bool active) {
    const int count = active ? kActiveVestiges : passiveSlots(tuning);
    for (int i = 0; i < count; ++i) {
        if (heldIn(state, {active, i}).empty()) {
            return VestigeSlot{active, i};
        }
    }
    return std::nullopt;
}

int rankOf(const VestigeState& state, Vestige v) {
    const auto slot = slotOf(state, v);
    return slot ? std::clamp(heldIn(state, *slot).rank, 1, kVestigeRanks) : 0;
}

int fuseCost(int toRank, const Tuning& tuning) {
    return std::max(0, toRank >= kVestigeRanks ? tuning.vestiges.fuseUnbroken : tuning.vestiges.fuseRestless);
}

int burnWorth(int rank, const Tuning& tuning) {
    const VestigeTuning& v = tuning.vestiges;
    return std::max(0, rank >= kVestigeRanks ? v.burnUnbroken : rank == 2 ? v.burnRestless : v.burnFaded);
}

VestigeDeal vestigeDeal(const HeldVestige& found, const RunState& run, const Tuning& tuning) {
    VestigeDeal deal;
    deal.rank = found.rank;
    const auto kind = vestigeFromId(found.id);
    if (!kind) {
        deal.offer = VestigeOffer::Whole;
        return deal;
    }
    if (const auto slot = slotOf(run.vestiges, *kind)) {
        const int his = rankOf(run.vestiges, *kind);
        deal.slot = *slot;
        if (his >= kVestigeRanks) {
            deal.offer = VestigeOffer::Whole;
            deal.rank = his;
            return deal;
        }
        // Two of them make one that is a rank above the better one.
        const int fused = std::min(kVestigeRanks, std::max(his, found.rank) + 1);
        deal.cost = fuseCost(fused, tuning);
        if (run.nox >= deal.cost) {
            deal.offer = VestigeOffer::Fuse;
            deal.rank = fused;
        } else if (found.rank > his) {
            deal.offer = VestigeOffer::Trade;
        } else {
            deal.offer = VestigeOffer::FusePoor;
            deal.rank = fused;
        }
        return deal;
    }
    if (const auto slot = freeSlot(run.vestiges, tuning, isActive(*kind))) {
        deal.slot = *slot;
        return deal;
    }
    deal.offer = VestigeOffer::Full;
    deal.slot = {isActive(*kind), 0};
    return deal;
}

std::optional<HeldVestige> takeVestige(const HeldVestige& found, RunState& run, const Tuning& tuning) {
    const VestigeDeal deal = vestigeDeal(found, run, tuning);
    HeldVestige& his = heldIn(run.vestiges, deal.slot);
    switch (deal.offer) {
    case VestigeOffer::Take:
        his = found;
        return std::nullopt;
    case VestigeOffer::Fuse:
        run.nox -= deal.cost;
        his.rank = deal.rank;
        his.cooldown = 0.0f; // fresh out of the fire
        return std::nullopt;
    case VestigeOffer::Trade:
        return replaceVestige(found, deal.slot, run);
    case VestigeOffer::FusePoor:
    case VestigeOffer::Full:
    case VestigeOffer::Whole:
        break;
    }
    return std::nullopt;
}

HeldVestige replaceVestige(const HeldVestige& found, VestigeSlot slot, RunState& run) {
    return std::exchange(heldIn(run.vestiges, slot), found);
}

HeldVestige rollVestige(std::mt19937& rng, const VestigeState& state, const Tuning& tuning, VestigeWant want, float luck) {
    const VestigeTuning& t = tuning.vestiges;
    std::vector<float> weights(kVestigeCount, 0.0f);
    for (size_t i = 0; i < kVestigeCount; ++i) {
        const auto v = static_cast<Vestige>(i);
        if ((want == VestigeWant::Active && !isActive(v)) || (want == VestigeWant::Passive && isActive(v))) {
            continue;
        }
        const int rank = rankOf(state, v);
        weights[i] = rank >= kVestigeRanks ? 0.0f : rank > 0 ? std::max(0.0f, t.twinWeight) : 1.0f;
    }
    size_t kind = pick(rng, weights);
    if (kind >= kVestigeCount) { // everything of this sort is whole: one more to burn
        kind = want == VestigeWant::Passive ? static_cast<size_t>(Vestige::TollLink) : 0;
    }
    HeldVestige out;
    out.id = kIds[kind];
    const float chance = std::uniform_real_distribution<float>(0.0f, 1.0f)(rng);
    const float unbroken = t.chanceUnbroken + 0.25f * luck;
    out.rank = chance < unbroken ? 3 : chance < unbroken + t.chanceRestless + luck ? 2 : 1;
    return out;
}

std::optional<HeldVestige> weighVestige(std::mt19937& rng, const HeldVestige& laid, const VestigeState& state) {
    const auto kind = vestigeFromId(laid.id);
    if (!kind) {
        return std::nullopt;
    }
    std::vector<float> weights(kVestigeCount, 0.0f);
    for (size_t i = 0; i < kVestigeCount; ++i) {
        const auto v = static_cast<Vestige>(i);
        weights[i] = v != *kind && isActive(v) == isActive(*kind) && rankOf(state, v) == 0 ? 1.0f : 0.0f;
    }
    const size_t to = pick(rng, weights);
    return to < kVestigeCount ? std::optional{HeldVestige{kIds[to], laid.rank, 0.0f}} : std::nullopt;
}

} // namespace nine
