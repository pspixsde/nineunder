#include "skill_tree.hpp"

#include "nu/platform/filesystem.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <map>
#include <set>
#include <system_error>

namespace nine {
namespace {

using Json = nlohmann::json;

constexpr std::array<const char*, kSkillFlagCount> kFlagNames{
    "directionalDash", "momentum", "cinderRush", "barrierReload", "barrierNova",
    "returningFire",   "kindling", "pyroclasm",  "moltenWake",    "twinFlow",
};

std::string formatNumber(float v) {
    char buf[32];
    const float rounded = std::round(v * 100.0f) / 100.0f; // descriptions: at most two decimals
    const auto [end, ec] = std::to_chars(buf, buf + sizeof(buf), rounded);
    return ec == std::errc{} ? std::string(buf, end) : std::string("?");
}

std::string str(const Json& node, const char* key) {
    const auto it = node.find(key);
    return it != node.end() && it->is_string() ? it->get<std::string>() : std::string{};
}

float num(const Json& node, const char* key) {
    const auto it = node.find(key);
    return it != node.end() && it->is_number() ? it->get<float>() : 0.0f;
}

} // namespace

const char* skillFlagName(SkillFlag flag) {
    const auto i = static_cast<size_t>(flag);
    return i < kSkillFlagCount ? kFlagNames[i] : "?";
}

bool skillFlagFromName(std::string_view name, SkillFlag& out) {
    for (size_t i = 0; i < kSkillFlagCount; ++i) {
        if (name == kFlagNames[i]) {
            out = static_cast<SkillFlag>(i);
            return true;
        }
    }
    return false;
}

int SkillTree::find(std::string_view id) const {
    for (size_t i = 0; i < nodes.size(); ++i) {
        if (nodes[i].id == id) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

const SkillBranch* SkillTree::branch(std::string_view id) const {
    for (const SkillBranch& b : branches) {
        if (b.id == id) {
            return &b;
        }
    }
    return nullptr;
}

bool parseSkillTree(std::string_view text, SkillTree& tree, std::vector<std::string>& warnings, std::string& error) {
    const Json root = Json::parse(text, nullptr, false, true);
    if (root.is_discarded() || !root.is_object()) {
        error = "not a valid JSON object";
        return false;
    }

    Tuning keysOnly;
    std::set<std::string> tuningKeys;
    for (const TuningField& f : tuningFields(keysOnly)) {
        tuningKeys.insert(f.key);
    }

    SkillTree next;
    if (const auto it = root.find("branches"); it != root.end() && it->is_array()) {
        for (const Json& b : *it) {
            SkillBranch branch;
            branch.id = str(b, "id");
            branch.name = str(b, "name");
            if (const auto c = b.find("color"); c != b.end() && c->is_array() && c->size() == 3) {
                for (size_t i = 0; i < 3; ++i) {
                    branch.color[i] = std::clamp((*c)[i].is_number() ? (*c)[i].get<int>() : 0, 0, 255);
                }
            }
            next.branches.push_back(std::move(branch));
        }
    }

    const auto nodesIt = root.find("nodes");
    if (nodesIt == root.end() || !nodesIt->is_array()) {
        error = "no \"nodes\" array";
        return false;
    }
    std::set<std::string> seen;
    for (const Json& n : *nodesIt) {
        SkillNode node;
        node.id = str(n, "id");
        if (node.id.empty() || !seen.insert(node.id).second) {
            warnings.push_back("node \"" + node.id + "\": missing or duplicate id (skipped)");
            continue;
        }
        node.name = str(n, "name");
        node.branch = str(n, "branch");
        node.desc = str(n, "desc");
        const std::string kind = str(n, "kind");
        node.kind = kind == "origin" ? SkillNodeKind::Origin : kind == "major" ? SkillNodeKind::Major : SkillNodeKind::Minor;
        if (kind != "origin" && kind != "major" && kind != "minor") {
            warnings.push_back(node.id + ": kind \"" + kind + "\" (expected origin, minor or major; using minor)");
        }
        if (const auto p = n.find("pos"); p != n.end() && p->is_array() && p->size() == 2 && (*p)[0].is_number() &&
                                          (*p)[1].is_number()) {
            node.pos = {(*p)[0].get<float>(), (*p)[1].get<float>()};
        }
        if (const auto l = n.find("links"); l != n.end() && l->is_array()) {
            for (const Json& link : *l) {
                if (link.is_string()) {
                    node.links.push_back(link.get<std::string>());
                }
            }
        }
        if (!node.branch.empty() && next.branch(node.branch) == nullptr) {
            warnings.push_back(node.id + ": unknown branch \"" + node.branch + "\"");
        }
        if (const auto e = n.find("effects"); e != n.end() && e->is_array()) {
            for (const Json& fx : *e) {
                SkillEffect effect;
                if (const std::string flag = str(fx, "flag"); !flag.empty()) {
                    if (!skillFlagFromName(flag, effect.flag)) {
                        warnings.push_back(node.id + ": unknown flag \"" + flag + "\" (skipped)");
                        continue;
                    }
                    effect.isFlag = true;
                } else {
                    effect.key = str(fx, "key");
                    if (!tuningKeys.contains(effect.key)) {
                        warnings.push_back(node.id + ": unknown tuning key \"" + effect.key + "\" (skipped)");
                        continue;
                    }
                    effect.label = str(fx, "label");
                    effect.pct = num(fx, "pct");
                    effect.add = num(fx, "add");
                }
                node.effects.push_back(std::move(effect));
            }
        }
        if (node.kind == SkillNodeKind::Origin) {
            if (next.origin >= 0) {
                warnings.push_back(node.id + ": a second origin (made a minor)");
                node.kind = SkillNodeKind::Minor;
            } else {
                next.origin = static_cast<int>(next.nodes.size());
            }
        }
        next.nodes.push_back(std::move(node));
    }
    if (next.origin < 0) {
        error = "no origin node";
        return false;
    }

    // Links work both ways.
    for (size_t i = 0; i < next.nodes.size(); ++i) {
        for (const std::string& id : next.nodes[i].links) {
            const int j = next.find(id);
            if (j < 0 || j == static_cast<int>(i)) {
                warnings.push_back(next.nodes[i].id + ": link to unknown node \"" + id + "\"");
                continue;
            }
            auto& a = next.nodes[i].neighbours;
            auto& b = next.nodes[static_cast<size_t>(j)].neighbours;
            if (std::find(a.begin(), a.end(), j) == a.end()) {
                a.push_back(j);
                b.push_back(static_cast<int>(i));
            }
        }
    }

    // Every node should be reachable from the origin.
    std::vector<bool> reached(next.nodes.size(), false);
    std::vector<int> open{next.origin};
    reached[static_cast<size_t>(next.origin)] = true;
    while (!open.empty()) {
        const int at = open.back();
        open.pop_back();
        for (const int n : next.nodes[static_cast<size_t>(at)].neighbours) {
            if (!reached[static_cast<size_t>(n)]) {
                reached[static_cast<size_t>(n)] = true;
                open.push_back(n);
            }
        }
    }
    for (size_t i = 0; i < next.nodes.size(); ++i) {
        if (!reached[i]) {
            warnings.push_back(next.nodes[i].id + ": can't be reached from the origin");
        }
    }

    tree = std::move(next);
    return true;
}

bool loadSkillTree(const std::filesystem::path& path, SkillTree& tree, std::vector<std::string>& warnings,
                   std::string& error) {
    const auto text = nu::readTextFile(path);
    if (!text) {
        error = "cannot read " + path.string();
        return false;
    }
    return parseSkillTree(*text, tree, warnings, error);
}

bool ownsSkill(const SkillTreeState& state, std::string_view id) {
    return std::find(state.owned.begin(), state.owned.end(), id) != state.owned.end();
}

SkillUnlock checkSkillUnlock(const SkillTree& tree, int node, const RunState& run, const EconomyTuning& economy) {
    if (node < 0 || node >= static_cast<int>(tree.nodes.size()) || node == tree.origin) {
        return SkillUnlock::NotANode;
    }
    const SkillNode& n = tree.nodes[static_cast<size_t>(node)];
    if (ownsSkill(run.skills, n.id)) {
        return SkillUnlock::Owned;
    }
    const bool linked = std::any_of(n.neighbours.begin(), n.neighbours.end(), [&](int nb) {
        return nb == tree.origin || ownsSkill(run.skills, tree.nodes[static_cast<size_t>(nb)].id);
    });
    if (!linked) {
        return SkillUnlock::NotLinked;
    }
    if (n.kind == SkillNodeKind::Major) {
        return run.pureNox >= economy.majorSkillCost ? SkillUnlock::Ok : SkillUnlock::NoPureNox;
    }
    return run.nox >= economy.minorSkillCost ? SkillUnlock::Ok : SkillUnlock::NoNox;
}

SkillCallInfo skillCall(const SkillTree& tree, const RunState& run, const EconomyTuning& economy) {
    SkillCallInfo info;
    bool majorOpen = false;
    bool majorLeft = false;
    for (size_t i = 0; i < tree.nodes.size(); ++i) {
        const SkillUnlock state = checkSkillUnlock(tree, static_cast<int>(i), run, economy);
        const bool major = tree.nodes[i].kind == SkillNodeKind::Major;
        info.inReach += state == SkillUnlock::Ok ? 1 : 0;
        majorOpen = majorOpen || (major && state == SkillUnlock::Ok);
        majorLeft = majorLeft || (major && state != SkillUnlock::Owned);
    }
    const bool pureHeld = majorLeft && run.pureNox >= economy.majorSkillCost;
    if (majorOpen) {
        info.call = SkillCall::PureReady;
    } else if (info.inReach > 0) {
        info.call = pureHeld ? SkillCall::PurePath : SkillCall::Nox;
    }
    return info;
}

SkillUnlock unlockSkill(const SkillTree& tree, int node, RunState& run, const EconomyTuning& economy) {
    const SkillUnlock check = checkSkillUnlock(tree, node, run, economy);
    if (check != SkillUnlock::Ok) {
        return check;
    }
    const SkillNode& n = tree.nodes[static_cast<size_t>(node)];
    if (n.kind == SkillNodeKind::Major) {
        run.pureNox -= economy.majorSkillCost;
    } else {
        run.nox -= economy.minorSkillCost;
    }
    run.skills.owned.push_back(n.id);
    return SkillUnlock::Ok;
}

SkillFlags skillFlags(const SkillTree& tree, const SkillTreeState& state) {
    SkillFlags flags{};
    for (const std::string& id : state.owned) {
        const int i = tree.find(id);
        if (i < 0) {
            continue;
        }
        for (const SkillEffect& e : tree.nodes[static_cast<size_t>(i)].effects) {
            if (e.isFlag && e.flag != SkillFlag::Count) {
                flags[static_cast<size_t>(e.flag)] = true;
            }
        }
    }
    return flags;
}

Tuning applySkillEffects(const Tuning& base, const SkillTree& tree, const SkillTreeState& state) {
    struct Sum {
        float pct = 0.0f;
        float add = 0.0f;
    };
    std::map<std::string, Sum> sums;
    for (const std::string& id : state.owned) {
        const int i = tree.find(id);
        if (i < 0) {
            continue;
        }
        for (const SkillEffect& e : tree.nodes[static_cast<size_t>(i)].effects) {
            if (!e.isFlag) {
                sums[e.key].pct += e.pct;
                sums[e.key].add += e.add;
            }
        }
    }
    Tuning out = base;
    if (sums.empty()) {
        return out;
    }
    for (const TuningField& f : tuningFields(out)) {
        const auto it = sums.find(f.key);
        if (it == sums.end()) {
            continue;
        }
        const float scale = 1.0f + it->second.pct / 100.0f;
        if (f.f != nullptr) {
            *f.f = *f.f * scale + it->second.add;
        } else {
            *f.i = static_cast<int>(std::lround(static_cast<float>(*f.i) * scale + it->second.add));
        }
    }
    return out;
}

std::string formatTuningValue(const Tuning& tuning, std::string_view key) {
    Tuning copy = tuning;
    for (const TuningField& f : tuningFields(copy)) {
        if (f.key == key) {
            return f.f != nullptr ? formatNumber(*f.f) : std::to_string(*f.i);
        }
    }
    return "?";
}

std::string describeSkill(const SkillNode& node, const Tuning& tuning) {
    std::string out;
    size_t at = 0;
    while (at < node.desc.size()) {
        const size_t open = node.desc.find('{', at);
        const size_t close = open == std::string::npos ? std::string::npos : node.desc.find('}', open);
        if (close == std::string::npos) {
            out += node.desc.substr(at);
            break;
        }
        out += node.desc.substr(at, open - at);
        out += formatTuningValue(tuning, std::string_view(node.desc).substr(open + 1, close - open - 1));
        at = close + 1;
    }
    return out;
}

} // namespace nine
