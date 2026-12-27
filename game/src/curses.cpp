#include "curses.hpp"

#include "skill_tree.hpp"

#include "nu/platform/filesystem.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <utility>

namespace nine {
namespace {

using Json = nlohmann::json;

constexpr std::array<const char*, kCurseCount> kIds{"stopped_count", "undertow",     "empty_husk",   "sunk_pan",
                                                      "toll_link",     "endless_hunt", "held_breath",  "fifth_stroke",
                                                      "rivers_crust",  "unfinished_sentence", "sinners_thirst", "collectors_grip"};
constexpr std::array<const char*, kCurseRanks> kRankKeys{"faded", "restless", "unbroken"};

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

[[nodiscard]] std::vector<std::array<std::string, 2>> statsOf(const Json& node) {
    std::vector<std::array<std::string, 2>> stats;
    const auto it = node.find("stats");
    if (it != node.end() && it->is_array()) {
        for (const Json& row : *it) {
            if (row.is_array() && row.size() == 2 && row[0].is_string() && row[1].is_string()) {
                stats.push_back({row[0].get<std::string>(), row[1].get<std::string>()});
            }
        }
    }
    return stats;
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

const char* curseId(Curse v) {
    return kIds[static_cast<size_t>(v)];
}

std::optional<Curse> curseFromId(std::string_view id) {
    for (size_t i = 0; i < kCurseCount; ++i) {
        if (id == kIds[i]) {
            return static_cast<Curse>(i);
        }
    }
    return std::nullopt;
}

bool parseCurses(std::string_view text, CurseBook& book, std::vector<std::string>& warnings, std::string& error) {
    const Json root = Json::parse(text, nullptr, false);
    if (root.is_discarded() || !root.is_object() || !root.contains("curses") || !root["curses"].is_array()) {
        error = "not a JSON object with a \"curses\" list";
        return false;
    }
    CurseBook out;
    std::array<bool, kCurseCount> seen{};
    for (const Json& node : root["curses"]) {
        const std::string id = node.is_object() ? textOf(node, "id") : std::string{};
        const auto v = curseFromId(id);
        if (!v) {
            warnings.push_back("unknown curse \"" + id + "\"");
            continue;
        }
        const size_t i = static_cast<size_t>(*v);
        if (seen[i]) {
            warnings.push_back("curse \"" + id + "\" is there twice");
        }
        seen[i] = true;
        out.info[i] = {textOf(node, "name"), textOf(node, "line"), textOf(node, "desc"), runeOf(node), statsOf(node)};
        if (out.info[i].name.empty() || out.info[i].desc.empty() || out.info[i].rune.empty()) {
            warnings.push_back("curse \"" + id + "\" lacks a name, a desc or a rune");
        }
    }
    for (size_t i = 0; i < kCurseCount; ++i) {
        if (!seen[i]) {
            warnings.push_back(std::string("curse \"") + kIds[i] + "\" is missing");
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

bool loadCurses(const std::filesystem::path& path, CurseBook& book, std::vector<std::string>& warnings, std::string& error) {
    const auto text = nu::readTextFile(path);
    if (!text) {
        error = "can't read " + path.string();
        return false;
    }
    return parseCurses(*text, book, warnings, error);
}

std::string describeCurse(std::string_view desc, const Tuning& tuning, int rank) {
    std::string filled{desc};
    const std::string key = std::string(".") + kRankKeys[static_cast<size_t>(std::clamp(rank, 1, kCurseRanks) - 1)];
    for (size_t at = filled.find('@'); at != std::string::npos; at = filled.find('@', at)) {
        filled.replace(at, 1, key);
    }
    return describeSkill(filled, tuning);
}

int passiveSlots(const Tuning& tuning) {
    return std::clamp(tuning.curses.passiveSlots, 1, kMaxPassiveCurses);
}

HeldCurse& heldIn(CurseState& state, CurseSlot slot) {
    return slot.active ? state.active.at(static_cast<size_t>(slot.index)) : state.passive.at(static_cast<size_t>(slot.index));
}

const HeldCurse& heldIn(const CurseState& state, CurseSlot slot) {
    return slot.active ? state.active.at(static_cast<size_t>(slot.index)) : state.passive.at(static_cast<size_t>(slot.index));
}

std::optional<CurseSlot> slotOf(const CurseState& state, Curse v) {
    const bool active = isActive(v);
    const int count = active ? kActiveCurses : kMaxPassiveCurses;
    for (int i = 0; i < count; ++i) {
        if (heldIn(state, {active, i}).id == curseId(v)) {
            return CurseSlot{active, i};
        }
    }
    return std::nullopt;
}

std::optional<CurseSlot> freeSlot(const CurseState& state, const Tuning& tuning, bool active) {
    const int count = active ? kActiveCurses : passiveSlots(tuning);
    for (int i = 0; i < count; ++i) {
        if (heldIn(state, {active, i}).empty()) {
            return CurseSlot{active, i};
        }
    }
    return std::nullopt;
}

int rankOf(const CurseState& state, Curse v) {
    const auto slot = slotOf(state, v);
    return slot ? std::clamp(heldIn(state, *slot).rank, 1, kCurseRanks) : 0;
}

int fuseCost(int toRank, const Tuning& tuning) {
    return std::max(0, toRank >= kCurseRanks ? tuning.curses.fuseUnbroken : tuning.curses.fuseRestless);
}

int burnWorth(int rank, const Tuning& tuning) {
    const CurseTuning& v = tuning.curses;
    return std::max(0, rank >= kCurseRanks ? v.burnUnbroken : rank == 2 ? v.burnRestless : v.burnFaded);
}

float curseCooldown(Curse v, const Tuning& tuning) {
    const CurseTuning& t = tuning.curses;
    switch (v) {
    case Curse::StoppedCount:
        return t.stoppedCount.cooldown;
    case Curse::Undertow:
        return t.undertow.cooldown;
    case Curse::EmptyHusk:
        return t.emptyHusk.cooldown;
    case Curse::SunkPan:
        return t.sunkPan.cooldown;
    default:
        return 0.0f;
    }
}

int freeSlots(const CurseState& state, const Tuning& tuning, bool active) {
    int count = 0;
    for (int i = 0; i < (active ? kActiveCurses : passiveSlots(tuning)); ++i) {
        count += heldIn(state, {active, i}).empty() ? 1 : 0;
    }
    return count;
}

CurseDeal curseDeal(const HeldCurse& found, const RunState& run, const Tuning& tuning) {
    CurseDeal deal;
    deal.rank = found.rank;
    const auto kind = curseFromId(found.id);
    if (!kind) {
        deal.offer = CurseOffer::Whole;
        return deal;
    }
    if (const auto slot = slotOf(run.curses, *kind)) {
        const int his = rankOf(run.curses, *kind);
        deal.slot = *slot;
        if (his >= kCurseRanks) {
            deal.offer = CurseOffer::Whole;
            deal.rank = his;
            return deal;
        }
        // Two of them make one that is a rank above the better one.
        const int fused = std::min(kCurseRanks, std::max(his, found.rank) + 1);
        deal.cost = fuseCost(fused, tuning);
        if (run.nox >= deal.cost) {
            deal.offer = CurseOffer::Fuse;
            deal.rank = fused;
        } else {
            deal.offer = CurseOffer::FusePoor;
            deal.rank = fused;
        }
        return deal;
    }
    if (const auto slot = freeSlot(run.curses, tuning, isActive(*kind))) {
        deal.slot = *slot;
        return deal;
    }
    deal.offer = CurseOffer::Full;
    deal.slot = {isActive(*kind), 0};
    return deal;
}

bool takeCurse(const HeldCurse& found, RunState& run, const Tuning& tuning) {
    const CurseDeal deal = curseDeal(found, run, tuning);
    HeldCurse& his = heldIn(run.curses, deal.slot);
    switch (deal.offer) {
    case CurseOffer::Take:
        his = found;
        return true;
    case CurseOffer::Fuse:
        run.nox -= deal.cost;
        his.rank = deal.rank;
        his.cooldown = 0.0f; // fresh out of the fire
        return true;
    case CurseOffer::FusePoor:
    case CurseOffer::Full:
    case CurseOffer::Whole:
        break;
    }
    return false;
}

HeldCurse rollCurse(std::mt19937& rng, const CurseState& state, const Tuning& tuning, CurseWant want, float luck) {
    const CurseTuning& t = tuning.curses;
    std::vector<float> weights(kCurseCount, 0.0f);
    for (size_t i = 0; i < kCurseCount; ++i) {
        const auto v = static_cast<Curse>(i);
        if ((want == CurseWant::Active && !isActive(v)) || (want == CurseWant::Passive && isActive(v))) {
            continue;
        }
        const int rank = rankOf(state, v);
        weights[i] = rank >= kCurseRanks ? 0.0f : rank > 0 ? std::max(0.0f, t.twinWeight) : 1.0f;
    }
    size_t kind = pick(rng, weights);
    if (kind >= kCurseCount) { // everything of this sort is whole: one more to burn
        kind = want == CurseWant::Passive ? static_cast<size_t>(Curse::TollLink) : 0;
    }
    HeldCurse out;
    out.id = kIds[kind];
    const float chance = std::uniform_real_distribution<float>(0.0f, 1.0f)(rng);
    const float unbroken = t.chanceUnbroken + 0.25f * luck;
    out.rank = chance < unbroken ? 3 : chance < unbroken + t.chanceRestless + luck ? 2 : 1;
    return out;
}

} // namespace nine
