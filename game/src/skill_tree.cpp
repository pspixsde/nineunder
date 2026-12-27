#include "skill_tree.hpp"

#include "kit_math.hpp"

#include "nu/platform/filesystem.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>
#include <map>
#include <set>
#include <span>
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
    const float digits = std::abs(v) >= 10.0f ? 10.0f : 100.0f; // descriptions: two decimals at most, one on big numbers
    const float rounded = std::round(v * digits) / digits;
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

/// Where the picture `node[key]` names stands in its sheet; -1 without one.
int picture(const Json& node, const char* key, std::span<const std::string_view> names, const std::string& who, std::vector<std::string>& warnings) {
    const std::string name = str(node, key);
    const auto it = std::find(names.begin(), names.end(), name);
    if (it != names.end()) {
        return static_cast<int>(it - names.begin());
    }
    if (!name.empty()) {
        warnings.push_back(who + ": unknown " + key + " \"" + name + "\"");
    }
    return -1;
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

    if (const auto it = root.find("passive"); it != root.end() && it->is_object()) {
        next.passive = {str(*it, "name"), str(*it, "desc"), str(*it, "action"), picture(*it, "icon", kSkillEmblems, "passive", warnings)};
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
        if (node.kind != SkillNodeKind::Origin) {
            node.cost = static_cast<int>(num(n, "cost"));
            if (node.cost < 1) {
                warnings.push_back(node.id + ": no cost (using 1)");
                node.cost = 1;
            }
        }
        node.icon = node.kind == SkillNodeKind::Minor ? picture(n, "icon", kSkillSigns, node.id, warnings) : picture(n, "icon", kSkillEmblems, node.id, warnings);
        node.mark = picture(n, "mark", kSkillSigns, node.id, warnings);
        node.gain = str(n, "gain");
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
                    effect.unit = str(fx, "unit");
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

SkillUnlock checkSkillUnlock(const SkillTree& tree, int node, const RunState& run) {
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
        return run.pureNox >= n.cost ? SkillUnlock::Ok : SkillUnlock::NoPureNox;
    }
    return run.nox >= n.cost ? SkillUnlock::Ok : SkillUnlock::NoNox;
}

namespace {

/// Does the Nox in hand pay for a way to a major the Pure Nox in hand can buy?
bool majorWithinNox(const SkillTree& tree, const RunState& run) {
    std::vector<int> spent(tree.nodes.size(), std::numeric_limits<int>::max());
    std::vector<int> open;
    for (size_t i = 0; i < tree.nodes.size(); ++i) {
        if (static_cast<int>(i) == tree.origin || ownsSkill(run.skills, tree.nodes[i].id)) {
            spent[i] = 0;
            open.push_back(static_cast<int>(i));
        }
    }
    while (!open.empty()) {
        const int at = open.back();
        open.pop_back();
        for (const int n : tree.nodes[static_cast<size_t>(at)].neighbours) {
            const SkillNode& node = tree.nodes[static_cast<size_t>(n)];
            if (ownsSkill(run.skills, node.id) || n == tree.origin) {
                continue;
            }
            if (node.kind == SkillNodeKind::Major) {
                if (run.pureNox >= node.cost) {
                    return true;
                }
                continue; // paid in the other coin: no way through
            }
            const int total = spent[static_cast<size_t>(at)] + node.cost;
            if (total <= run.nox && total < spent[static_cast<size_t>(n)]) {
                spent[static_cast<size_t>(n)] = total;
                open.push_back(n);
            }
        }
    }
    return false;
}

} // namespace

SkillCallInfo skillCall(const SkillTree& tree, const RunState& run, const SkillCallSeen& seen) {
    SkillCallInfo info;
    bool majorOpen = false;
    int dearest = 0; // of the minors next to him
    for (size_t i = 0; i < tree.nodes.size(); ++i) {
        const SkillUnlock check = checkSkillUnlock(tree, static_cast<int>(i), run);
        const bool ok = check == SkillUnlock::Ok;
        info.inReach += ok ? 1 : 0;
        majorOpen = majorOpen || (ok && tree.nodes[i].kind == SkillNodeKind::Major);
        if (tree.nodes[i].kind == SkillNodeKind::Minor && (ok || check == SkillUnlock::NoNox)) {
            dearest = std::max(dearest, tree.nodes[i].cost);
        }
    }
    const SkillCall pure = majorOpen                                      ? SkillCall::PureReady
                           : info.inReach > 0 && majorWithinNox(tree, run) ? SkillCall::PurePath
                                                                           : SkillCall::None;
    if (pure != SkillCall::None && (pure > seen.call || run.pureNox > seen.pureNox)) {
        info.call = pure;
    } else if (dearest > 0 && run.nox >= dearest && run.nox > seen.nox) {
        info.call = SkillCall::Nox;
    }
    return info;
}

SkillUnlock unlockSkill(const SkillTree& tree, int node, RunState& run) {
    const SkillUnlock check = checkSkillUnlock(tree, node, run);
    if (check != SkillUnlock::Ok) {
        return check;
    }
    const SkillNode& n = tree.nodes[static_cast<size_t>(node)];
    if (n.kind == SkillNodeKind::Major) {
        run.pureNox -= n.cost;
    } else {
        run.nox -= n.cost;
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

std::string skillGain(const SkillNode& node) {
    if (!node.gain.empty()) {
        return node.gain;
    }
    std::string out;
    std::string unit; // of the last one, not yet written: it is said once if the next has the same
    for (const SkillEffect& e : node.effects) {
        const bool percent = e.pct != 0.0f || e.unit == "%";
        const float value = e.pct != 0.0f ? e.pct : percent ? e.add * 100.0f : e.add;
        if (e.isFlag || value == 0.0f) {
            continue;
        }
        const std::string own = percent ? "%" : e.unit.empty() ? "" : " " + e.unit;
        if (!out.empty()) {
            out += (own == unit ? "" : unit) + " / ";
        }
        out += (value < 0.0f ? "\xE2\x88\x92" : "+") + formatNumber(std::abs(value));
        unit = own;
    }
    return out + unit;
}

std::string formatTuningValue(const Tuning& tuning, std::string_view key, bool percent) {
    Tuning copy = tuning;
    for (const TuningField& f : tuningFields(copy)) {
        if (f.key == key) {
            return f.f != nullptr ? formatNumber(percent ? *f.f * 100.0f : *f.f) : std::to_string(*f.i);
        }
    }
    return "?";
}

std::string describeSkill(std::string_view desc, const Tuning& tuning) {
    std::string out;
    size_t at = 0;
    while (at < desc.size()) {
        const size_t open = desc.find('{', at);
        const size_t close = open == std::string_view::npos ? std::string_view::npos : desc.find('}', open);
        if (close == std::string_view::npos) {
            out += desc.substr(at);
            break;
        }
        out += desc.substr(at, open - at);
        std::string_view key = desc.substr(open + 1, close - open - 1);
        const bool percent = key.ends_with('%');
        if (percent) {
            key.remove_suffix(1);
        }
        out += formatTuningValue(tuning, key, percent);
        at = close + 1;
    }
    return out;
}

float sustainedFire(const Tuning& tuning) {
    // The reload starts with the last shot of the clip.
    const float shots = static_cast<float>(std::max(1, tuning.player.clipSize));
    const float seconds = (shots - 1.0f) * tuning.player.fireball.interval + tuning.player.reloadDuration;
    return seconds > 0.0f ? shots * tuning.player.fireball.damage / seconds : 0.0f;
}

std::vector<std::string> skillPayoffs(const Tuning& now, const Tuning& next, std::string_view arrow) {
    std::vector<std::string> out;
    const auto change = [&](const std::string& what, int a, int b, const char* unit) {
        if (a != b) {
            out.push_back(what + ": " + std::to_string(a) + " " + std::string(arrow) + " " + std::to_string(b) + unit);
        }
    };
    const auto shots = [](const Tuning& t, size_t enemy, float done, float damage) {
        return done >= t.enemies[enemy].maxHp ? 0 : hitsToKill(t.enemies[enemy].maxHp - done, damage);
    };
    change("Fireball damage / s", static_cast<int>(std::lround(sustainedFire(now))),
           static_cast<int>(std::lround(sustainedFire(next))), "");
    for (size_t i = 0; i < now.enemies.size(); ++i) {
        const std::string name = now.enemies[i].name;
        change(name, shots(now, i, 0.0f, now.player.fireball.damage), shots(next, i, 0.0f, next.player.fireball.damage),
               " fireballs");
        if (now.abilities.lavaWave.damage != next.abilities.lavaWave.damage) {
            change(name + " after a lava wave", shots(now, i, now.abilities.lavaWave.damage, now.player.fireball.damage),
                   shots(next, i, next.abilities.lavaWave.damage, next.player.fireball.damage), " fireballs");
        }
        change(name, shots(now, i, 0.0f, now.abilities.ultimate.fireballDamage),
               shots(next, i, 0.0f, next.abilities.ultimate.fireballDamage), " ultimate shots");
        change("Falls to " + name, hitsToKill(now.player.maxHp, now.enemies[i].attackDamage),
               hitsToKill(next.player.maxHp, next.enemies[i].attackDamage), " blows");
    }
    return out;
}

} // namespace nine
