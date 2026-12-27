#pragma once

// The skill tree (PLAYTEST #17): nodes, links and effects come from assets/data/skill_tree.json
// (hot-reloaded in dev). Minor nodes change tuning numbers (a % on a key, or a flat add); majors
// (and a few minors) switch on a behaviour, a `SkillFlag`, that the game code checks. A node can
// be bought when it is linked to one you own (the origin counts as owned) and you can pay for it:
// each has its own `cost`, Nox for a minor and Pure Nox for a major.
// The node list and the reasoning behind each number: BALANCE.md -> Skills.

#include "run_state.hpp"
#include "tuning.hpp"

#include "nu/math/math.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace nine {

/// Behaviours a node switches on. Names (skill_tree.json "flag") in skill_tree.cpp.
enum class SkillFlag : uint8_t {
    DirectionalDash, ///< Ash: the dash starts the way he moves.
    Momentum,        ///< Ash major: faster for a moment after a dash.
    CinderRush,      ///< Ash major: the dash hits and staggers what it passes through.
    BarrierReload,   ///< Ward: the clip refills when the barrier ends.
    BarrierNova,     ///< Ward major: the barrier erupts when it ends.
    ReturningFire,   ///< Ward major: spit the barrier absorbs flies back; biters burn.
    Kindling,        ///< Pyre major: every fireball applies a burn stack.
    Pyroclasm,       ///< Pyre major: the last shot of a clip is heavy and bursts.
    MoltenWake,      ///< Magma major: the lava wave's path stays molten (scorch).
    TwinFlow,        ///< Magma major: the lava wave holds two charges.
    Count
};
inline constexpr size_t kSkillFlagCount = static_cast<size_t>(SkillFlag::Count);
using SkillFlags = std::array<bool, kSkillFlagCount>;

[[nodiscard]] const char* skillFlagName(SkillFlag flag);
[[nodiscard]] bool skillFlagFromName(std::string_view name, SkillFlag& out);

enum class SkillNodeKind : uint8_t {
    Origin,
    Minor,
    Major
};

/// The pictures, in the order of their sheets (ui::Art::SkillEmblems and SkillSigns; assets/source/ui/skills.py).
inline constexpr std::array<std::string_view, 10> kSkillEmblems{"pyroclasm",   "kindling",     "molten_wake",    "twin_flow", "momentum",
                                                                "cinder_rush", "barrier_nova", "returning_fire", "origin",    "ember_harvest"};
/// What a minor works on, then the marks for how.
inline constexpr std::array<std::string_view, 15> kSkillSigns{"fireball", "clip", "reload", "fury",   "heart",  "wave",     "dash",   "scorch",
                                                              "shield",   "ways", "embers", "sooner", "longer", "stronger", "farther"};

/// One thing a node does: a tuning change (`key` with `pct` and / or `add`) or a flag.
struct SkillEffect {
    std::string key;   ///< Tuning key ("player.fireball.damage"); empty for a flag.
    std::string label; ///< Shown in the tooltip next to before -> after ("Fireball damage").
    float pct = 0.0f;  ///< Percent of the base value; several on one key add up.
    float add = 0.0f;  ///< Flat amount added after the percentages.
    std::string unit;  ///< Of `add` ("s"); "%": a fraction, shown as a percentage.
    bool isFlag = false;
    SkillFlag flag = SkillFlag::Count;
};

struct SkillBranch {
    std::string id;
    std::string name;
    std::array<int, 3> color{255, 146, 52}; ///< RGB 0..255.
};

struct SkillNode {
    std::string id;
    std::string name;
    std::string branch; ///< SkillBranch id ("" for the origin and bridges' own colour).
    std::string desc;   ///< May hold {tuning.key} placeholders (describeSkill).
    SkillNodeKind kind = SkillNodeKind::Minor;
    int cost = 0;       ///< Nox (minor) or Pure Nox (major).
    int icon = -1;      ///< In kSkillSigns for a minor, else in kSkillEmblems (-1: none).
    int mark = -1;      ///< In kSkillSigns: the small one on a minor's rim.
    std::string gain;   ///< In place of the numbers skillGain makes.
    nu::Vec2 pos{};     ///< Tree space, +y up; the origin at 0,0.
    std::vector<std::string> links; ///< As written in the file (one direction is enough).
    std::vector<int> neighbours;    ///< Resolved, both directions.
    std::vector<SkillEffect> effects;
};

/// What this character can do from the start, whatever he buys. It belongs to him, so it comes with his tree.
struct SkillPassive {
    std::string name; ///< Empty: none.
    std::string desc; ///< As SkillNode::desc.
    std::string action; ///< The input it is used with ("finisher"), or empty.
    int icon = -1;      ///< In kSkillEmblems.
};

struct SkillTree {
    SkillPassive passive{};
    std::vector<SkillBranch> branches;
    std::vector<SkillNode> nodes;
    int origin = -1;

    [[nodiscard]] int find(std::string_view id) const;
    [[nodiscard]] const SkillBranch* branch(std::string_view id) const;
};

/// Parses skill_tree.json. Broken links, unknown tuning keys or flags, duplicate ids and nodes
/// that can't be reached from the origin are reported in `warnings` (and dropped where they
/// can't work). False (and `tree` untouched) if the text is not valid JSON or has no origin.
bool parseSkillTree(std::string_view text, SkillTree& tree, std::vector<std::string>& warnings, std::string& error);
bool loadSkillTree(const std::filesystem::path& path, SkillTree& tree, std::vector<std::string>& warnings,
                   std::string& error);

[[nodiscard]] bool ownsSkill(const SkillTreeState& state, std::string_view id);

enum class SkillUnlock : uint8_t {
    Ok,
    Owned,
    NotLinked, ///< No owned node (or the origin) next to it.
    NoNox,
    NoPureNox,
    NotANode   ///< The origin or an index out of range.
};

/// Can `node` be bought now?
[[nodiscard]] SkillUnlock checkSkillUnlock(const SkillTree& tree, int node, const RunState& run);

/// What the HUD tells the player about unspent Nox, weakest first.
enum class SkillCall : uint8_t {
    None,
    Nox,      ///< The Nox in hand pays for any minor next to him, so nothing he saves for is out of reach.
    PurePath, ///< Pure Nox is held for a major, and the Nox in hand pays for the minors on the way to it.
    PureReady ///< A major can be bought now.
};
struct SkillCallInfo {
    SkillCall call = SkillCall::None;
    int inReach = 0; ///< Nodes that can be bought now.
};
/// What he had in hand, and what he was being told, when he last closed the tree.
struct SkillCallSeen {
    int nox = 0;
    int pureNox = 0;
    SkillCall call = SkillCall::None;
};
/// Quiet about what he has `seen` and left: a major until more Pure Nox comes in, minors until more Nox does.
[[nodiscard]] SkillCallInfo skillCall(const SkillTree& tree, const RunState& run, const SkillCallSeen& seen = {});
/// Buys `node` if checkSkillUnlock is Ok (pays and marks it owned).
SkillUnlock unlockSkill(const SkillTree& tree, int node, RunState& run);

/// The flags the owned nodes switch on.
[[nodiscard]] SkillFlags skillFlags(const SkillTree& tree, const SkillTreeState& state);

/// `base` with the owned nodes' tuning effects applied: value = base * (1 + sum of pct / 100) +
/// sum of add, per key; whole-number keys are rounded. Ids missing from the tree are ignored.
[[nodiscard]] Tuning applySkillEffects(const Tuning& base, const SkillTree& tree, const SkillTreeState& state);

/// The short text under a minor: "+18%", "-1.5 s", "+3 / +1.5 m".
[[nodiscard]] std::string skillGain(const SkillNode& node);

/// A tuning value by key (formatted shortest, e.g. "0.5", "34"; `percent`: 0.025 as "2.5"); "?" if unknown.
[[nodiscard]] std::string formatTuningValue(const Tuning& tuning, std::string_view key, bool percent = false);

/// `desc` with every {tuning.key} replaced by its value in `tuning`; {tuning.key%} as a percentage.
[[nodiscard]] std::string describeSkill(std::string_view desc, const Tuning& tuning);

/// What going from `now` to `next` means in a fight, one line each: fewer shots to a kill, more blows
/// survived, more damage a second. `arrow` stands between before and after.
[[nodiscard]] std::vector<std::string> skillPayoffs(const Tuning& now, const Tuning& next, std::string_view arrow = "->");

/// Damage a second of his own fire, reloads included.
[[nodiscard]] float sustainedFire(const Tuning& tuning);

} // namespace nine
