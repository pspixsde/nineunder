#pragma once

// Curses: the stones Scoriath finds and melts into himself (LORE.md -> Items and artifacts).
// Two active ones, each on its own key, and a few that always work. Whatever he takes stays on him for the rest of the run:
// nothing here takes one off, puts another in its place or trades it. A second stone of the same kind and some Nox raise the
// one he carries to the next rank; one he does not want he can burn for Nox while it still lies on the ground.
// Names, texts and runes: assets/data/curses.json. Numbers: tuning.json `curses.*` (BALANCE.md).
// Rules only, no GPU: what each one does in a fight is in game_curses.cpp.

#include "run_state.hpp"
#include "tuning.hpp"

#include "nu/math/math.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <vector>

namespace nine {

/// What a stone does. Ids (curses.json) in curses.cpp.
enum class Curse : uint8_t {
    StoppedCount,       ///< Active: everyone but him stands still; what he did to them lands at once.
    Undertow,           ///< Active: a whirl of ink drags them together and shuts.
    EmptyHusk,          ///< Active: he leaves a husk behind that they go for.
    SunkPan,            ///< Active: what he has just lost goes back to those around him.
    TollLink,           ///< His shots also hurt the nearest other enemy.
    EndlessHunt,        ///< Every kill makes him faster for a while.
    HeldBreath,         ///< Whatever dies near others bursts.
    FifthStroke,        ///< Every fifth shot that hits counts for more.
    RiversCrust,        ///< Unhurt for a while, he grows a crust that takes most of one blow.
    UnfinishedSentence, ///< What would kill him does not, and costs the stone a rank.
    SinnersThirst,      ///< Ink does not hold him, and makes him hit harder.
    CollectorsGrip,     ///< What he breaks shortens his cooldowns.
    Count
};
inline constexpr size_t kCurseCount = static_cast<size_t>(Curse::Count);

[[nodiscard]] const char* curseId(Curse v);
[[nodiscard]] std::optional<Curse> curseFromId(std::string_view id);
[[nodiscard]] constexpr bool isActive(Curse v) { return v <= Curse::SunkPan; }

struct CurseInfo {
    std::string name;
    std::string line; ///< A few words of whoever it was.
    std::string desc; ///< May hold {tuning.key}; `{key@}` is the value at the stone's rank.
    std::vector<std::vector<nu::Vec2>> rune; ///< Strokes, -1..1, +y up: its sign in the world. On the screen: ui::Art::CurseSigns.
    std::vector<std::array<std::string, 2>> stats; ///< Name and value (as `desc`) of each number worth comparing.
};

/// A place in the level where one always lies.
struct CurseSite {
    nu::Vec2 at{};          ///< x, z in the world.
    std::string slot;       ///< "active", "passive" or empty: anything.
};

struct CurseBook {
    std::array<CurseInfo, kCurseCount> info{};
    std::array<std::string, kCurseRanks> ranks{}; ///< Names of the ranks.
    std::vector<CurseSite> sites;                 ///< Of Arena I.

    [[nodiscard]] const CurseInfo& operator[](Curse v) const { return info[static_cast<size_t>(v)]; }
};

/// Missing curses and unknown ids are reported in `warnings`. False if the text is not valid JSON.
bool parseCurses(std::string_view text, CurseBook& book, std::vector<std::string>& warnings, std::string& error);
bool loadCurses(const std::filesystem::path& path, CurseBook& book, std::vector<std::string>& warnings, std::string& error);
/// `desc` with its numbers, for a stone of `rank`.
[[nodiscard]] std::string describeCurse(std::string_view desc, const Tuning& tuning, int rank);

// --- What he carries -------------------------------------------------------------------------------

/// A place on him: an active one (0, 1) or a passive one (0 ..).
struct CurseSlot {
    bool active = false;
    int index = 0;

    friend bool operator==(const CurseSlot&, const CurseSlot&) = default;
};

[[nodiscard]] int passiveSlots(const Tuning& tuning);
[[nodiscard]] HeldCurse& heldIn(CurseState& state, CurseSlot slot);
[[nodiscard]] const HeldCurse& heldIn(const CurseState& state, CurseSlot slot);
[[nodiscard]] std::optional<CurseSlot> slotOf(const CurseState& state, Curse v);
[[nodiscard]] std::optional<CurseSlot> freeSlot(const CurseState& state, const Tuning& tuning, bool active);
/// 1 .. kCurseRanks if he carries it, else 0.
[[nodiscard]] int rankOf(const CurseState& state, Curse v);

/// What taking a stone off the ground would do.
enum class CurseOffer : uint8_t {
    Take,     ///< Into a free slot.
    Fuse,     ///< He has one: the two become one of the next rank, for Nox.
    FusePoor, ///< The same, but he can't pay. The stone stays where it is.
    Full,     ///< No slot free, and none ever will be.
    Whole     ///< His is of the highest rank already.
};
struct CurseDeal {
    CurseOffer offer = CurseOffer::Take;
    int cost = 0;     ///< Nox, for Fuse and FusePoor.
    int rank = 0;     ///< What he carries afterwards.
    CurseSlot slot{};
};
[[nodiscard]] CurseDeal curseDeal(const HeldCurse& found, const RunState& run, const Tuning& tuning);
/// Does it, for good. False, and nothing happens, on FusePoor, Full and Whole.
bool takeCurse(const HeldCurse& found, RunState& run, const Tuning& tuning);

[[nodiscard]] int fuseCost(int toRank, const Tuning& tuning);
[[nodiscard]] int burnWorth(int rank, const Tuning& tuning);
/// Seconds between two uses; 0 for those that always work.
[[nodiscard]] float curseCooldown(Curse v, const Tuning& tuning);
/// How many more of this sort he could take.
[[nodiscard]] int freeSlots(const CurseState& state, const Tuning& tuning, bool active);

// --- What he finds ---------------------------------------------------------------------------------

enum class CurseWant : uint8_t {
    Any,
    Active,
    Passive
};
/// A stone of chance: one he carries and can still raise comes up more often, one that is whole never does.
/// `luck` is added to the chance of a higher rank.
[[nodiscard]] HeldCurse rollCurse(std::mt19937& rng, const CurseState& state, const Tuning& tuning, CurseWant want = CurseWant::Any,
                                      float luck = 0.0f);

} // namespace nine
