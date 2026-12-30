#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
namespace lamium::inventory {
// Damage an item adds to a hit on this target (attack damage plus target
// enchantment bonuses); zero for anything that is not a weapon.
struct WeaponCandidate { float damage = 0; bool sword = false; };
// Bedrock's melee enchantment bonuses: Sharpness 1.25 per level against
// anything, Smite and Bane of Arthropods 2.5 per level against undead and
// arthropods only, Impaling 2.5 per level against whatever water or rain
// touches (L-511), sea creatures on land not included.
struct MeleeEnchants { int sharpness = 0, smite = 0, bane = 0, impaling = 0; };
struct MeleeTarget { bool undead = false, arthropod = false, wet = false; };
inline float meleeBonus(MeleeEnchants levels, MeleeTarget target) {
    return 1.25f * levels.sharpness + (target.undead ? 2.5f * levels.smite : 0.f) + (target.arthropod ? 2.5f * levels.bane : 0.f)
        + (target.wet ? 2.5f * levels.impaling : 0.f);
}
// L-495: boats and minecarts, with their variants, break sooner under a
// stronger hit (Bedrock 26.40 and later), so Weapon switch covers them too
// (maintainer 2026-12-18). Melee enchantment bonuses are not counted
// against them. Other targets that are not creatures (armor stands,
// paintings, item frames, end crystals) are left alone.
// They are told by their type families, which entity definitions declare
// (vanilla boats and chest boats: boat; every vanilla minecart: minecart),
// so an add-on's boat or minecart counts too; no entity identifier is
// listed (L-495, the same reason custom dimensions are not listed by name).
inline constexpr std::array<char const*, 2> vehicleFamilies{"boat", "minecart"};
template <class HasFamily> bool hasVehicleFamily(HasFamily&& hasFamily) {
    return std::ranges::any_of(vehicleFamilies, [&](char const* family) { return hasFamily(family); });
}
// What Weapon switch does on a hit: a boat or minecart first, since an
// add-on vehicle may have the Mob type too and must still be rated on attack
// damage alone; then a creature (a Mob, not an armor stand); else nothing.
enum class WeaponTarget { None, Creature, Vehicle };
inline WeaponTarget weaponTarget(bool vehicle, bool mob, bool armorStand) {
    if (vehicle) return WeaponTarget::Vehicle;
    return mob && !armorStand ? WeaponTarget::Creature : WeaponTarget::None;
}
inline bool isWeapon(WeaponCandidate weapon) { return std::isfinite(weapon.damage) && weapon.damage > 0; }
// L-67: the hotbar weapon that hits hardest. The held item stays on a tie; among
// equal others a sword wins (an axe loses 2 durability per hit), then the
// lower slot.
inline std::optional<int> chooseHotbarWeapon(std::array<WeaponCandidate,9> const& weapons, int selected) {
    if (selected < 0 || selected >= 9) return {};
    float held = isWeapon(weapons[selected]) ? weapons[selected].damage : 0;
    std::optional<int> best;
    for (int slot=0; slot<9; ++slot) {
        auto const& weapon = weapons[slot];
        if (slot == selected || !isWeapon(weapon) || weapon.damage <= held) continue;
        if (!best || weapon.damage > weapons[*best].damage
            || (weapon.damage == weapons[*best].damage && weapon.sword && !weapons[*best].sword)) best = slot;
    }
    return best;
}
// L-69: the strongest weapon in the main inventory (ties: a sword, then the
// higher slot), but only when it hits harder than every hotbar item; an equal
// one stays in the inventory. (It used to require a hotbar without any
// weapon, so a diamond shovel kept a diamond sword in the inventory,
// maintainer 2026-10-06.)
inline std::optional<int> chooseInventoryWeapon(std::array<WeaponCandidate,36> const& weapons, int selected) {
    if (selected < 0 || selected >= 9) return {};
    float hotbar = 0;
    for (int slot=0; slot<9; ++slot) if (isWeapon(weapons[slot])) hotbar = std::max(hotbar, weapons[slot].damage);
    std::optional<int> best;
    for (int slot=9; slot<36; ++slot) {
        auto const& weapon = weapons[slot];
        if (!isWeapon(weapon)) continue;
        if (!best || weapon.damage > weapons[*best].damage
            || (weapon.damage == weapons[*best].damage && (weapon.sword || !weapons[*best].sword))) best = slot;
    }
    if (best && weapons[*best].damage <= hotbar) return {};
    return best;
}
}
