#pragma once

// Vestiges: the stones Scoriath finds and melts into himself (LORE.md -> Items and artifacts).
// Two active ones, each on its own key, and a few that always work. A second stone of the same kind
// and some Nox raise the one he carries to the next rank; whatever he does not want he can burn for Nox.
// Names, texts and runes: assets/data/vestiges.json. Numbers: tuning.json `vestiges.*` (BALANCE.md).
// Rules only, no GPU: what each one does in a fight is in game_vestiges.cpp.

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

/// What a stone does. Ids (vestiges.json) in vestiges.cpp.
enum class Vestige : uint8_t {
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
inline constexpr size_t kVestigeCount = static_cast<size_t>(Vestige::Count);

[[nodiscard]] const char* vestigeId(Vestige v);
[[nodiscard]] std::optional<Vestige> vestigeFromId(std::string_view id);
[[nodiscard]] constexpr bool isActive(Vestige v) { return v <= Vestige::SunkPan; }

struct VestigeInfo {
    std::string name;
    std::string line; ///< A few words of whoever it was.
    std::string desc; ///< May hold {tuning.key}; `{key@}` is the value at the stone's rank.
    std::vector<std::vector<nu::Vec2>> rune; ///< Strokes, -1..1, +y up.
};

/// A place in the level where one always lies.
struct VestigeSite {
    nu::Vec2 at{};          ///< x, z in the world.
    std::string slot;       ///< "active", "passive" or empty: anything.
};

struct VestigeBook {
    std::array<VestigeInfo, kVestigeCount> info{};
    std::array<std::string, kVestigeRanks> ranks{}; ///< Names of the ranks.
    std::vector<VestigeSite> sites;                 ///< Of Arena I.

    [[nodiscard]] const VestigeInfo& operator[](Vestige v) const { return info[static_cast<size_t>(v)]; }
};

/// Missing vestiges and unknown ids are reported in `warnings`. False if the text is not valid JSON.
bool parseVestiges(std::string_view text, VestigeBook& book, std::vector<std::string>& warnings, std::string& error);
bool loadVestiges(const std::filesystem::path& path, VestigeBook& book, std::vector<std::string>& warnings, std::string& error);
/// `desc` with its numbers, for a stone of `rank`.
[[nodiscard]] std::string describeVestige(std::string_view desc, const Tuning& tuning, int rank);

// --- What he carries -------------------------------------------------------------------------------

/// A place on him: an active one (0, 1) or a passive one (0 ..).
struct VestigeSlot {
    bool active = false;
    int index = 0;

    friend bool operator==(const VestigeSlot&, const VestigeSlot&) = default;
};

[[nodiscard]] int passiveSlots(const Tuning& tuning);
[[nodiscard]] HeldVestige& heldIn(VestigeState& state, VestigeSlot slot);
[[nodiscard]] const HeldVestige& heldIn(const VestigeState& state, VestigeSlot slot);
[[nodiscard]] std::optional<VestigeSlot> slotOf(const VestigeState& state, Vestige v);
[[nodiscard]] std::optional<VestigeSlot> freeSlot(const VestigeState& state, const Tuning& tuning, bool active);
/// 1 .. kVestigeRanks if he carries it, else 0.
[[nodiscard]] int rankOf(const VestigeState& state, Vestige v);

/// What taking a stone off the ground would do.
enum class VestigeOffer : uint8_t {
    Take,     ///< Into a free slot.
    Fuse,     ///< He has one: the two become one of the next rank, for Nox.
    FusePoor, ///< The same, but he can't pay. The stone stays where it is.
    Trade,    ///< He can't pay to fuse, but this one is better than his: they change places.
    Full,     ///< No slot free: he has to choose what makes room.
    Whole     ///< His is of the highest rank already.
};
struct VestigeDeal {
    VestigeOffer offer = VestigeOffer::Take;
    int cost = 0;     ///< Nox, for Fuse and FusePoor.
    int rank = 0;     ///< What he carries afterwards.
    VestigeSlot slot{};
};
[[nodiscard]] VestigeDeal vestigeDeal(const HeldVestige& found, const RunState& run, const Tuning& tuning);
/// Does it. Whatever had to make room comes back (it falls to the ground). Nothing happens on FusePoor, Full, Whole.
std::optional<HeldVestige> takeVestige(const HeldVestige& found, RunState& run, const Tuning& tuning);
/// Puts `found` where another stone is and gives that one back.
HeldVestige replaceVestige(const HeldVestige& found, VestigeSlot slot, RunState& run);

[[nodiscard]] int fuseCost(int toRank, const Tuning& tuning);
[[nodiscard]] int burnWorth(int rank, const Tuning& tuning);

// --- What he finds ---------------------------------------------------------------------------------

enum class VestigeWant : uint8_t {
    Any,
    Active,
    Passive
};
/// A stone of chance: one he carries and can still raise comes up more often, one that is whole never does.
/// `luck` is added to the chance of a higher rank.
[[nodiscard]] HeldVestige rollVestige(std::mt19937& rng, const VestigeState& state, const Tuning& tuning, VestigeWant want = VestigeWant::Any,
                                      float luck = 0.0f);
/// The great scales: another stone of the same sort and rank for the one laid in, never one he carries.
[[nodiscard]] std::optional<HeldVestige> weighVestige(std::mt19937& rng, const HeldVestige& laid, const VestigeState& state);

} // namespace nine
