/***************************************************
 * FILENAME :    classes.c
 *
 * DESCRIPTION :
 *      Class definitions, distance-based skill profiles and grid validation.
 */

//--------------------------------------------------------------------------
// includes
//--------------------------------------------------------------------------
#include <libdl/stdio.h>
#include <libdl/string.h>
#include <libdl/utils.h>

#include "bank/bank.h"
#include "classes/classes.h"
#include "game.h"

//--------------------------------------------------------------------------
// defines
//--------------------------------------------------------------------------
// offsets from the free center; positive y points down
#define CLASS_DEF_IDX(x, y) (RAIDS_CLASS_GRID_CENTER_INDEX + (y) * RAIDS_CLASS_GRID_SIZE + (x))

// store multipliers in quarter increments (0.25x)
#define CLASS_DEF_MULT(multiplier) ((u8)((multiplier) * 4))

// radii count cardinal steps from the center; 20 covers the full 21x21 grid
// disable the limits or set the first radius to 20 to open every tier immediately
#define CLASS_GRID_TIER_LIMITS_ENABLED (1)
#define CLASS_GRID_TIER_1_RADIUS (3)
#define CLASS_GRID_TIER_2_RADIUS (8)
#define CLASS_GRID_CORNER_X (6)
#define CLASS_GRID_CORNER_Y (7)

#define CLASS_PROFILE(near, middle, far, corner, middleDistance, farDistance, minimumDistance) \
  { { CLASS_DEF_MULT(near), CLASS_DEF_MULT(middle), CLASS_DEF_MULT(far), CLASS_DEF_MULT(corner) }, middleDistance, farDistance, minimumDistance }
#define CLASS_PROFILE_EARLY(near, middle, far, corner) CLASS_PROFILE(near, middle, far, corner, 3, 7, 0)
#define CLASS_PROFILE_STANDARD(near, middle, far, corner) CLASS_PROFILE(near, middle, far, corner, 4, 9, 0)
#define CLASS_PROFILE_LATE(near, middle, far, corner) CLASS_PROFILE(near, middle, far, corner, 6, 11, 0)
#define CLASS_PROFILE_SPECIAL CLASS_PROFILE(1, 1, 1, 1, 0, 0, 9)
#define CLASS_PROFILE_RARITY CLASS_PROFILE(1, 1, 1, 1, 0, 0, 0)

//--------------------------------------------------------------------------
// structs
//--------------------------------------------------------------------------
struct ClassSkillProfile
{
  u8 Multipliers[4]; // near, middle, far and the four outermost corners
  u8 MiddleDistance;
  u8 MaximumDistance;
  u8 MinimumDistance;
};

//--------------------------------------------------------------------------
// locals
//--------------------------------------------------------------------------
int classesDefinitionsValid = 0;

//--------------------------------------------------------------------------
// skill profiles
//--------------------------------------------------------------------------
static const struct ClassSkillProfile classSkillProfiles[RAIDS_CLASS_SKILL_COUNT] = {
  [RAIDS_CLASS_SKILL_DAMAGE] = CLASS_PROFILE_STANDARD(1, 2, 3, 3),
  [RAIDS_CLASS_SKILL_MOVEMENT_SPEED] = CLASS_PROFILE_LATE(0.5, 1, 1.5, 5),
  [RAIDS_CLASS_SKILL_CLOSE_RANGE_DAMAGE] = CLASS_PROFILE_LATE(1, 2, 3, 3),
  [RAIDS_CLASS_SKILL_LONG_RANGE_DAMAGE] = CLASS_PROFILE_STANDARD(0.5, 1, 1.5, 1.5),
  [RAIDS_CLASS_SKILL_EXTRA_JUMPS] = CLASS_PROFILE(1, 1, 1, 1, 0, 0, 1),
  [RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH] = CLASS_PROFILE_LATE(1, 1.5, 2, 2),
  [RAIDS_CLASS_SKILL_WRENCH_DAMAGE] = CLASS_PROFILE_LATE(1, 2, 3, 3),
  [RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE] = CLASS_PROFILE_LATE(1, 1.5, 2, 12.5),
  [RAIDS_CLASS_SKILL_HEALING_FIELD] = CLASS_PROFILE(1, 1, 1, 1, 0, 0, 1),
  [RAIDS_CLASS_SKILL_AMMO_FIELD] = CLASS_PROFILE(1, 1, 1, 1, 0, 0, 1),
  [RAIDS_CLASS_SKILL_CRITICAL_CHANCE] = CLASS_PROFILE_STANDARD(1, 2, 3, 3),
  [RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY] = CLASS_PROFILE_LATE(1, 1.25, 1.5, 1.5),
  [RAIDS_CLASS_SKILL_ALPHA_AREA] = CLASS_PROFILE_STANDARD(1, 2, 3, 3),
  [RAIDS_CLASS_SKILL_ALPHA_SPEED] = CLASS_PROFILE_STANDARD(1, 2, 2, 2),
  [RAIDS_CLASS_SKILL_ALPHA_NANOLEECH] = CLASS_PROFILE_STANDARD(2, 4, 6, 6),
  [RAIDS_CLASS_SKILL_FLINCH_IMMUNITY] = CLASS_PROFILE(1, 1, 1, 4, 0, 0, 9),
  [RAIDS_CLASS_SKILL_HOVERBOOTS] = CLASS_PROFILE(1, 1, 1, 1, 0, 0, 4),
  [RAIDS_CLASS_SKILL_VISIBOMB] = CLASS_PROFILE_SPECIAL,
  [RAIDS_CLASS_SKILL_WALL_WALKING] = CLASS_PROFILE_SPECIAL,
  [RAIDS_CLASS_SKILL_GOLD_BOLT_INDICATOR] = CLASS_PROFILE(1, 1, 1, 1, 0, 0, 1),
  [RAIDS_CLASS_SKILL_VEHICLE_DAMAGE] = CLASS_PROFILE_LATE(1, 2, 3, 3),
  [RAIDS_CLASS_SKILL_VEHICLE_HEALTH] = CLASS_PROFILE_LATE(1, 2, 3, 3),
  [RAIDS_CLASS_SKILL_MAX_HEALTH] = CLASS_PROFILE_STANDARD(1, 2, 3, 3),
  [RAIDS_CLASS_SKILL_ALPHA_AMMO] = CLASS_PROFILE_EARLY(1, 2, 3, 3),
  [RAIDS_CLASS_SKILL_VIPER_PROJECTILE_SPEED] = CLASS_PROFILE_LATE(1, 1, 2, 2),
  [RAIDS_CLASS_SKILL_B6_PROJECTILE_SPEED] = CLASS_PROFILE_LATE(0.25, 0.5, 1, 1),
  [RAIDS_CLASS_SKILL_BLAST_REACH] = CLASS_PROFILE_LATE(0.5, 1, 2, 2),
  [RAIDS_CLASS_SKILL_SECOND_WIND] = CLASS_PROFILE_SPECIAL,
  [RAIDS_CLASS_SKILL_AIR_SUPERIORITY] = CLASS_PROFILE_LATE(0.5, 1, 1.5, 1.5),
  [RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES] = CLASS_PROFILE_LATE(1, 1.5, 2, 2),
  [RAIDS_CLASS_SKILL_STEALTH] = CLASS_PROFILE(1, 1, 1, 1, 0, 0, 4),
  [RAIDS_CLASS_SKILL_DEADEYE] = CLASS_PROFILE_SPECIAL,
  [RAIDS_CLASS_SKILL_COMBAT_MEDIC] = CLASS_PROFILE(1, 1, 1, 3, 0, 0, 4),
  [RAIDS_CLASS_SKILL_CLUSTER_BOMBS] = CLASS_PROFILE_SPECIAL,
  [RAIDS_CLASS_SKILL_UNSTOPPABLE_SMASH] = CLASS_PROFILE(1, 1, 1, 4, 0, 0, 9),
  [RAIDS_CLASS_SKILL_VIPER_MAX_RARITY] = CLASS_PROFILE_RARITY,
  [RAIDS_CLASS_SKILL_MAGMA_CANNON_MAX_RARITY] = CLASS_PROFILE_RARITY,
  [RAIDS_CLASS_SKILL_ARBITER_MAX_RARITY] = CLASS_PROFILE_RARITY,
  [RAIDS_CLASS_SKILL_FUSION_MAX_RARITY] = CLASS_PROFILE_RARITY,
  [RAIDS_CLASS_SKILL_MINE_LAUNCHER_MAX_RARITY] = CLASS_PROFILE_RARITY,
  [RAIDS_CLASS_SKILL_B6_MAX_RARITY] = CLASS_PROFILE_RARITY,
  [RAIDS_CLASS_SKILL_FLAIL_MAX_RARITY] = CLASS_PROFILE_RARITY,
  [RAIDS_CLASS_SKILL_HOLOSHIELD_MAX_RARITY] = CLASS_PROFILE_RARITY,
  [RAIDS_CLASS_SKILL_ALPHA_IMPACT] = CLASS_PROFILE_STANDARD(1, 2, 3, 3),
  [RAIDS_CLASS_SKILL_BLOOD_FRENZY] = CLASS_PROFILE_SPECIAL,
  [RAIDS_CLASS_SKILL_IRONCLAD] = CLASS_PROFILE_SPECIAL,
  // jackpot follows tier strengths while placements remain restricted to tier 3
  [RAIDS_CLASS_SKILL_ALPHA_JACKPOT] = CLASS_PROFILE(1, 2, 3, 3, 4, 9, 9),
  // fixed utility strengths remain independent of distance, with dedicated corner bonuses
  [RAIDS_CLASS_SKILL_ENERGY_SHIELD] = CLASS_PROFILE(1, 1, 1, 3, 0, 0, 4),
  [RAIDS_CLASS_SKILL_SHIELD_RECHARGE] = CLASS_PROFILE_SPECIAL,
  [RAIDS_CLASS_SKILL_SHIELD_RECOVERY] = CLASS_PROFILE_SPECIAL,
  [RAIDS_CLASS_SKILL_SHIELD_FIELD] = CLASS_PROFILE_SPECIAL,
  [RAIDS_CLASS_SKILL_FIELD_RADIUS] = CLASS_PROFILE(1, 1, 1, 3, 0, 0, 4),
  [RAIDS_CLASS_SKILL_FIELD_RECHARGE] = CLASS_PROFILE_SPECIAL,
  [RAIDS_CLASS_SKILL_FIELD_DURATION] = CLASS_PROFILE_SPECIAL,
  [RAIDS_CLASS_SKILL_DAMAGE_FIELD] = CLASS_PROFILE(1, 2, 3, 5, 4, 9, 4),
  [RAIDS_CLASS_SKILL_HACKING_SPEED] = CLASS_PROFILE_STANDARD(1, 2, 3, 3),
  [RAIDS_CLASS_SKILL_HACKING_FIELD] = CLASS_PROFILE_STANDARD(1, 2, 3, 5),
  [RAIDS_CLASS_SKILL_HOLOSHIELD_SLOWDOWN] = CLASS_PROFILE(1, 1, 1, 1, 0, 0, 4),
};

// sharpshooter and infiltrator share half-strength regular damage increments
static const struct ClassSkillProfile halfDamageProfile = CLASS_PROFILE_STANDARD(0.5, 1, 1.5, 1.5);

// distribute regular damage between juggernaut's weapon routes within its melee damage budget
static const struct ClassSkillProfile juggernautDamageProfile = CLASS_PROFILE_STANDARD(1, 1.5, 3, 3);

// distribute field medic's regular damage across its weapon and support routes
static const struct ClassSkillProfile fieldMedicDamageProfile = CLASS_PROFILE_STANDARD(0.75, 1.5, 2.25, 2.25);

//--------------------------------------------------------------------------
// class catalog
//--------------------------------------------------------------------------
static char* const classDisplayNames[RAIDS_MAX_CLASSES][RAIDS_CLASS_DISPLAY_TIERS] = {
  [RAIDS_CLASS_SHARPSHOOTER] = { "Gunner", "Marksman", "Sharpshooter" },
  [RAIDS_CLASS_DEMOLITIONIST] = { "Bomber", "Grenadier", "Demolitionist" },
  [RAIDS_CLASS_JUGGERNAUT] = { "Brawler", "Berserker", "Juggernaut" },
  [RAIDS_CLASS_INFILTRATOR] = { "Scout", "Ranger", "Infiltrator" },
  [RAIDS_CLASS_FIELD_MEDIC] = { "Support", "Combat Medic", "Field Medic" },
};

//--------------------------------------------------------------------------
// keep one initialized table; the map loader restores its authored values
RaidsClassDef_t* classesGetResolvedDefinitions(void)
{
  // shared grid authoring constraints; class-specific themes, caps and budgets are documented below
  //
  // layout and purchases
  // - use the fixed 21x21 array and CLASS_DEF_IDX offsets from the free center
  // - the occupied footprint may be smaller; keep it compact with only isolated empty cells
  // - empty cells must not share a cardinal edge inside the occupied footprint
  // - each cell costs one point and is purchased once; repeated ranks use separate cells
  // - purchases connect through the four cardinal neighbors; diagonals do not grant access
  // - do not place identical skills on cardinal neighbors; diagonal repeats are allowed
  // - every cell must have a connected purchase path costing at most the 30-point class budget
  //
  // tier access and rarity progression
  // - use the same Manhattan-distance rings for every class, controlled by CLASS_GRID_TIER_* above
  // - default access: levels 0-10 use radius 3, levels 11-20 use radius 8, levels 21-30 use the full grid
  // - the base weapon must reach rare within tier 1
  // - supported weapons must reach legendary within tier 2, except those with a documented lower cap
  // - mythic requires tier 3; supply enough +1 rarity cells for every supported weapon unless explicitly capped
  // - check complete connecting paths and point costs within each tier, not just the rarity cell's radius
  // - space rarity milestones so each upgrade requires meaningful investment; avoid cheap consecutive upgrades
  // - direct mythic routes should consume a substantial share of 30 points, trading better detours for faster access
  //
  // specializations and supporting cells
  // - give each corner/direction a purpose; place weapon rarities beside that weapon's perks and useful mods
  // - area and impact favor tiers 1 and 2; vipers also have one tier 3 area cell; speed keeps its +1/+2 progression
  // - blast reach follows explosive weapons; vehicle skills stay in their region
  // - mix useful generic filler such as health, damage, nanoleech and ammo mods between specialization rewards
  // - ammo drop rate and efficient supplies stay southwest, except field medic's northeast support region
  // - jackpot is tier 3 economy filler; ammo and nanoleech mods remain distributed
  // - crit stays optional: one tier 1 cell, two tier 2 cells and one tier 3 cell per class
  // - shield capacity starts in tier 3, except juggernaut and demolitionist can start in tier 2
  // - weapon routes offer small shields; defensive regions own most upgrades except juggernaut spreads them across the grid
  // - provide useful damage and survivability choices early, then stronger specialization rewards in later tiers
  //
  // strengths and budgets
  // - classesInit resolves multipliers from skill-specific distance profiles, including their minimum/maximum bands
  // - stronger bonuses belong farther out; rarity routes delay higher multiplier bands by one cardinal step
  // - specialty cells stay at 1x except documented corner strengths and earlier class utility access
  // - rarity cells always grant one step
  // - speed has one +1 cell in tier 1, one +2 cell in tier 2 and no tier 3 cells, for +3 total
  // - area has 1/2/0 cells in tiers 1/2/3; sharpshooter has 2/2/1 and demolitionist has 3/4/0
  // - impact has 2/4/0 cells for demolitionist and field medic, and none for other classes
  // - tune damage cells to the class's stated ceiling instead of adding runtime caps
  // - verify the strongest legal 30-point combination of applicable damage bonuses, honoring class-specific exclusions
  // - damage budgets cover held-weapon class bonuses before weapon stats, hero scaling and critical multipliers
  // - after moving rarity cells, recheck resolved strengths, mod budgets and optimized builds because routes change
  static RaidsClassDef_t definitions[RAIDS_MAX_CLASSES] = {
    [RAIDS_CLASS_SHARPSHOOTER] = {
      .ClassType = RAIDS_CLASS_SHARPSHOOTER,
      .Name = "Sharpshooter",
      .WeaponMaxRarities = { RAIDS_ITEM_RARITY_UNCOMMON, -1, -1, -1, -1, -1, -1, -1 },
      .RequiredHeroLevel = 0,
      .Skills = {
        // northwest: vipers, projectile speed, area and ranged fire; southeast: fusion, range and deadeye
        // northeast: holoshield access to uncommon, immunity and sustain; southwest: ammo drops and supplies
        // crit cells are optional detours; ammo alpha mods, health and nanoleech support every region
        // rarity access: rare vipers in tier 1; legendary weapons in tier 2; mythics in tier 3
        // vipers and fusion finish their rarity paths at the northwest and southeast corners
        // rarity costs: vipers rare/legendary/mythic at 3/9/14 points; fusion legendary/mythic at 12/17
        // projectile speed: three cells at 1/1/2 strength, up to 3x with +50% per strength
        // area: two tier 1 cells, two tier 2 cells and one +3 tier 3 cell along the viper path
        // damage budget: +175% damage and +350% long range, up to 6.25x
        // shields: one capacity cell by each viper/fusion mythic; four capacity and two recharge cells northeast
        // supplies stay southwest; two jackpot cells per quadrant provide late-game economy choices
        // corners: mythic vipers northwest, 3x shield capacity northeast, mythic fusion southeast, 12.5x ammo drop southwest

        // row -7
        [CLASS_DEF_IDX(-6, -7)] = { .SkillId = RAIDS_CLASS_SKILL_VIPER_MAX_RARITY },
        [CLASS_DEF_IDX(-5, -7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_JACKPOT },
        [CLASS_DEF_IDX(-4, -7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-3, -7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA },
        [CLASS_DEF_IDX(-2, -7)] = { .SkillId = RAIDS_CLASS_SKILL_ENERGY_SHIELD },
        [CLASS_DEF_IDX(-1, -7)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE },
        [CLASS_DEF_IDX(0, -7)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(1, -7)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(2, -7)] = { .SkillId = RAIDS_CLASS_SKILL_ENERGY_SHIELD },
        [CLASS_DEF_IDX(3, -7)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(4, -7)] = { .SkillId = RAIDS_CLASS_SKILL_ENERGY_SHIELD },
        [CLASS_DEF_IDX(5, -7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_JACKPOT },
        [CLASS_DEF_IDX(6, -7)] = { .SkillId = RAIDS_CLASS_SKILL_ENERGY_SHIELD },

        // row -6
        [CLASS_DEF_IDX(-6, -6)] = { .SkillId = RAIDS_CLASS_SKILL_VIPER_PROJECTILE_SPEED },
        [CLASS_DEF_IDX(-5, -6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-4, -6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_JACKPOT },
        [CLASS_DEF_IDX(-3, -6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-2, -6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-1, -6)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(0, -6)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(1, -6)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(2, -6)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(3, -6)] = { .SkillId = RAIDS_CLASS_SKILL_SHIELD_RECHARGE },
        [CLASS_DEF_IDX(4, -6)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(5, -6)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(6, -6)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },

        // row -5
        [CLASS_DEF_IDX(-6, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-5, -5)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(-4, -5)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-3, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-2, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-1, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(1, -5)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(2, -5)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(3, -5)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(4, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_JACKPOT },
        [CLASS_DEF_IDX(5, -5)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(6, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },

        // row -4
        [CLASS_DEF_IDX(-6, -4)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(-5, -4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-3, -4)] = { .SkillId = RAIDS_CLASS_SKILL_LONG_RANGE_DAMAGE },
        [CLASS_DEF_IDX(-2, -4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-1, -4)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(0, -4)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(1, -4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(2, -4)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(3, -4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(5, -4)] = { .SkillId = RAIDS_CLASS_SKILL_ENERGY_SHIELD },
        [CLASS_DEF_IDX(6, -4)] = { .SkillId = RAIDS_CLASS_SKILL_SHIELD_RECHARGE },

        // row -3
        [CLASS_DEF_IDX(-6, -3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-5, -3)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-4, -3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-3, -3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA },
        [CLASS_DEF_IDX(-2, -3)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-1, -3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(0, -3)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(1, -3)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(2, -3)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(3, -3)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(4, -3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(5, -3)] = { .SkillId = RAIDS_CLASS_SKILL_HOLOSHIELD_MAX_RARITY },
        [CLASS_DEF_IDX(6, -3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },

        // row -2
        [CLASS_DEF_IDX(-6, -2)] = { .SkillId = RAIDS_CLASS_SKILL_VIPER_MAX_RARITY },
        [CLASS_DEF_IDX(-5, -2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-4, -2)] = { .SkillId = RAIDS_CLASS_SKILL_VIPER_PROJECTILE_SPEED },
        [CLASS_DEF_IDX(-3, -2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-1, -2)] = { .SkillId = RAIDS_CLASS_SKILL_VIPER_MAX_RARITY },
        [CLASS_DEF_IDX(0, -2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA },
        [CLASS_DEF_IDX(1, -2)] = { .SkillId = RAIDS_CLASS_SKILL_HOLOSHIELD_MAX_RARITY },
        [CLASS_DEF_IDX(3, -2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(4, -2)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(5, -2)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(6, -2)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },

        // row -1
        [CLASS_DEF_IDX(-6, -1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-5, -1)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-4, -1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA },
        [CLASS_DEF_IDX(-3, -1)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-2, -1)] = { .SkillId = RAIDS_CLASS_SKILL_VIPER_PROJECTILE_SPEED },
        [CLASS_DEF_IDX(-1, -1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA },
        [CLASS_DEF_IDX(0, -1)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(1, -1)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(2, -1)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(3, -1)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(4, -1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(5, -1)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(6, -1)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },

        // row +0
        [CLASS_DEF_IDX(-6, 0)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES },
        [CLASS_DEF_IDX(-5, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-4, 0)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE },
        [CLASS_DEF_IDX(-3, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-2, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-1, 0)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(1, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_SPEED },
        [CLASS_DEF_IDX(2, 0)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(3, 0)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(4, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_SPEED },
        [CLASS_DEF_IDX(5, 0)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(6, 0)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },

        // row +1
        [CLASS_DEF_IDX(-6, 1)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE },
        [CLASS_DEF_IDX(-5, 1)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES },
        [CLASS_DEF_IDX(-4, 1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-3, 1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-2, 1)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES },
        [CLASS_DEF_IDX(-1, 1)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE },
        [CLASS_DEF_IDX(0, 1)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(1, 1)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(2, 1)] = { .SkillId = RAIDS_CLASS_SKILL_LONG_RANGE_DAMAGE },
        [CLASS_DEF_IDX(3, 1)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(4, 1)] = { .SkillId = RAIDS_CLASS_SKILL_FUSION_MAX_RARITY },
        [CLASS_DEF_IDX(5, 1)] = { .SkillId = RAIDS_CLASS_SKILL_LONG_RANGE_DAMAGE },
        [CLASS_DEF_IDX(6, 1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },

        // row +2
        [CLASS_DEF_IDX(-6, 2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-5, 2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-4, 2)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE },
        [CLASS_DEF_IDX(-3, 2)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-1, 2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(0, 2)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE },
        [CLASS_DEF_IDX(1, 2)] = { .SkillId = RAIDS_CLASS_SKILL_FUSION_MAX_RARITY },
        [CLASS_DEF_IDX(3, 2)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(4, 2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(5, 2)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(6, 2)] = { .SkillId = RAIDS_CLASS_SKILL_FUSION_MAX_RARITY },

        // row +3
        [CLASS_DEF_IDX(-6, 3)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES },
        [CLASS_DEF_IDX(-5, 3)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-4, 3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-3, 3)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES },
        [CLASS_DEF_IDX(-2, 3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-1, 3)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE },
        [CLASS_DEF_IDX(0, 3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(1, 3)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(2, 3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(3, 3)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE },
        [CLASS_DEF_IDX(4, 3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(5, 3)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(6, 3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_JACKPOT },

        // row +4
        [CLASS_DEF_IDX(-6, 4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-5, 4)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE },
        [CLASS_DEF_IDX(-3, 4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-2, 4)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-1, 4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(0, 4)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(1, 4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(2, 4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(3, 4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(5, 4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(6, 4)] = { .SkillId = RAIDS_CLASS_SKILL_DEADEYE },

        // row +5
        [CLASS_DEF_IDX(-6, 5)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE },
        [CLASS_DEF_IDX(-5, 5)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES },
        [CLASS_DEF_IDX(-4, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-3, 5)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES },
        [CLASS_DEF_IDX(-2, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-1, 5)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(1, 5)] = { .SkillId = RAIDS_CLASS_SKILL_FUSION_MAX_RARITY },
        [CLASS_DEF_IDX(2, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(3, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(4, 5)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(5, 5)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(6, 5)] = { .SkillId = RAIDS_CLASS_SKILL_LONG_RANGE_DAMAGE },

        // row +6
        [CLASS_DEF_IDX(-6, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-5, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_JACKPOT },
        [CLASS_DEF_IDX(-4, 6)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-3, 6)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE },
        [CLASS_DEF_IDX(-2, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-1, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(0, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(1, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(2, 6)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(3, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(4, 6)] = { .SkillId = RAIDS_CLASS_SKILL_LONG_RANGE_DAMAGE },
        [CLASS_DEF_IDX(5, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ENERGY_SHIELD },
        [CLASS_DEF_IDX(6, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },

        // row +7
        [CLASS_DEF_IDX(-6, 7)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE },
        [CLASS_DEF_IDX(-5, 7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-4, 7)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES },
        [CLASS_DEF_IDX(-3, 7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-2, 7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_JACKPOT },
        [CLASS_DEF_IDX(-1, 7)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(0, 7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(1, 7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(2, 7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_JACKPOT },
        [CLASS_DEF_IDX(3, 7)] = { .SkillId = RAIDS_CLASS_SKILL_DEADEYE },
        [CLASS_DEF_IDX(4, 7)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE },
        [CLASS_DEF_IDX(5, 7)] = { .SkillId = RAIDS_CLASS_SKILL_LONG_RANGE_DAMAGE },
        [CLASS_DEF_IDX(6, 7)] = { .SkillId = RAIDS_CLASS_SKILL_FUSION_MAX_RARITY },
      },
    },
    [RAIDS_CLASS_DEMOLITIONIST] = {
      .ClassType = RAIDS_CLASS_DEMOLITIONIST,
      .Name = "Demolitionist",
      .WeaponMaxRarities = { -1, -1, -1, -1, -1, RAIDS_ITEM_RARITY_UNCOMMON, -1, -1 },
      .RequiredHeroLevel = 0,
      .Skills = {
        // northwest: b6, projectile speed and clusters; southeast: arbiter and visibomb
        // northeast: magma cannon, impact and an optional vehicle branch on the outer edge
        // southwest: ammo drops and supplies; ammo alpha mods, health and nanoleech support every region
        // area and blast reach follow b6 and arbiter; impact supports all three weapon regions
        // area has 3/4/0 cells in tiers 1/2/3, for +11 mods; impact has 2/4/0, for +10 mods
        // crit and vehicle cells are optional detours from the rarity routes
        // rarity access: rare b6 in tier 1; legendary weapons in tier 2; mythics in tier 3
        // b6, magma and arbiter finish their rarity paths at the northwest, northeast and southeast corners
        // rarity costs: b6 rare/legendary/mythic at 3/9/14 points; magma and arbiter legendary/mythic at 13/17
        // damage budget: twelve cells grant +525% regular damage, up to 6.25x
        // shields: northeast owns one tier 2 capacity, three tier 3 capacity, two recharge and two recovery cells
        // b6 and arbiter mythics each have a nearby tier 3 shield option; supplies stay southwest
        // southwest corner grants 12.5x ammo drop strength

        // row -7
        [CLASS_DEF_IDX(-6, -7)] = { .SkillId = RAIDS_CLASS_SKILL_B6_MAX_RARITY },
        [CLASS_DEF_IDX(-5, -7)] = { .SkillId = RAIDS_CLASS_SKILL_CLUSTER_BOMBS },
        [CLASS_DEF_IDX(-4, -7)] = { .SkillId = RAIDS_CLASS_SKILL_B6_PROJECTILE_SPEED },
        [CLASS_DEF_IDX(-3, -7)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH },
        [CLASS_DEF_IDX(-2, -7)] = { .SkillId = RAIDS_CLASS_SKILL_ENERGY_SHIELD },
        [CLASS_DEF_IDX(-1, -7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(0, -7)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(1, -7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(2, -7)] = { .SkillId = RAIDS_CLASS_SKILL_SHIELD_RECHARGE },
        [CLASS_DEF_IDX(3, -7)] = { .SkillId = RAIDS_CLASS_SKILL_SHIELD_RECOVERY },
        [CLASS_DEF_IDX(4, -7)] = { .SkillId = RAIDS_CLASS_SKILL_ENERGY_SHIELD },
        [CLASS_DEF_IDX(5, -7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_JACKPOT },
        [CLASS_DEF_IDX(6, -7)] = { .SkillId = RAIDS_CLASS_SKILL_MAGMA_CANNON_MAX_RARITY },

        // row -6
        [CLASS_DEF_IDX(-6, -6)] = { .SkillId = RAIDS_CLASS_SKILL_CLUSTER_BOMBS },
        [CLASS_DEF_IDX(-5, -6)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(-4, -6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_JACKPOT },
        [CLASS_DEF_IDX(-3, -6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-2, -6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-1, -6)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(0, -6)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(1, -6)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(2, -6)] = { .SkillId = RAIDS_CLASS_SKILL_MAGMA_CANNON_MAX_RARITY },
        [CLASS_DEF_IDX(3, -6)] = { .SkillId = RAIDS_CLASS_SKILL_ENERGY_SHIELD },
        [CLASS_DEF_IDX(4, -6)] = { .SkillId = RAIDS_CLASS_SKILL_SHIELD_RECHARGE },
        [CLASS_DEF_IDX(5, -6)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_DAMAGE },
        [CLASS_DEF_IDX(6, -6)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_HEALTH },

        // row -5
        [CLASS_DEF_IDX(-6, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-5, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_JACKPOT },
        [CLASS_DEF_IDX(-4, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-3, -5)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH },
        [CLASS_DEF_IDX(-2, -5)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(-1, -5)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE },
        [CLASS_DEF_IDX(1, -5)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(2, -5)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(3, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(4, -5)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_HEALTH },
        [CLASS_DEF_IDX(5, -5)] = { .SkillId = RAIDS_CLASS_SKILL_SHIELD_RECOVERY },
        [CLASS_DEF_IDX(6, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },

        // row -4
        [CLASS_DEF_IDX(-6, -4)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE },
        [CLASS_DEF_IDX(-5, -4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-3, -4)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(-2, -4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA },
        [CLASS_DEF_IDX(-1, -4)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH },
        [CLASS_DEF_IDX(0, -4)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(1, -4)] = { .SkillId = RAIDS_CLASS_SKILL_ENERGY_SHIELD },
        [CLASS_DEF_IDX(2, -4)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(3, -4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(5, -4)] = { .SkillId = RAIDS_CLASS_SKILL_ENERGY_SHIELD },
        [CLASS_DEF_IDX(6, -4)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_DAMAGE },

        // row -3
        [CLASS_DEF_IDX(-6, -3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-5, -3)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-4, -3)] = { .SkillId = RAIDS_CLASS_SKILL_B6_PROJECTILE_SPEED },
        [CLASS_DEF_IDX(-3, -3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA },
        [CLASS_DEF_IDX(-2, -3)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-1, -3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(0, -3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA },
        [CLASS_DEF_IDX(1, -3)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(2, -3)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(3, -3)] = { .SkillId = RAIDS_CLASS_SKILL_MAGMA_CANNON_MAX_RARITY },
        [CLASS_DEF_IDX(4, -3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT },
        [CLASS_DEF_IDX(5, -3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(6, -3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_JACKPOT },

        // row -2
        [CLASS_DEF_IDX(-6, -2)] = { .SkillId = RAIDS_CLASS_SKILL_B6_MAX_RARITY },
        [CLASS_DEF_IDX(-5, -2)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(-4, -2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-3, -2)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(-1, -2)] = { .SkillId = RAIDS_CLASS_SKILL_B6_MAX_RARITY },
        [CLASS_DEF_IDX(0, -2)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(1, -2)] = { .SkillId = RAIDS_CLASS_SKILL_MAGMA_CANNON_MAX_RARITY },
        [CLASS_DEF_IDX(3, -2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(4, -2)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(5, -2)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(6, -2)] = { .SkillId = RAIDS_CLASS_SKILL_MAGMA_CANNON_MAX_RARITY },

        // row -1
        [CLASS_DEF_IDX(-6, -1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-5, -1)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-4, -1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT },
        [CLASS_DEF_IDX(-3, -1)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-2, -1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT },
        [CLASS_DEF_IDX(-1, -1)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH },
        [CLASS_DEF_IDX(0, -1)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(1, -1)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(2, -1)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(3, -1)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(4, -1)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_HEALTH },
        [CLASS_DEF_IDX(5, -1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(6, -1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },

        // row +0
        [CLASS_DEF_IDX(-6, 0)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-5, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-4, 0)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE },
        [CLASS_DEF_IDX(-3, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-2, 0)] = { .SkillId = RAIDS_CLASS_SKILL_B6_PROJECTILE_SPEED },
        [CLASS_DEF_IDX(-1, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA },
        [CLASS_DEF_IDX(1, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_SPEED },
        [CLASS_DEF_IDX(2, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT },
        [CLASS_DEF_IDX(3, 0)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(4, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_SPEED },
        [CLASS_DEF_IDX(5, 0)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_DAMAGE },
        [CLASS_DEF_IDX(6, 0)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },

        // row +1
        [CLASS_DEF_IDX(-6, 1)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE },
        [CLASS_DEF_IDX(-5, 1)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(-4, 1)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-3, 1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-2, 1)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES },
        [CLASS_DEF_IDX(-1, 1)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE },
        [CLASS_DEF_IDX(0, 1)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(1, 1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA },
        [CLASS_DEF_IDX(2, 1)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH },
        [CLASS_DEF_IDX(3, 1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(4, 1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(5, 1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT },
        [CLASS_DEF_IDX(6, 1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },

        // row +2
        [CLASS_DEF_IDX(-6, 2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-5, 2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-4, 2)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(-3, 2)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-1, 2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(0, 2)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE },
        [CLASS_DEF_IDX(1, 2)] = { .SkillId = RAIDS_CLASS_SKILL_ARBITER_MAX_RARITY },
        [CLASS_DEF_IDX(3, 2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA },
        [CLASS_DEF_IDX(4, 2)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH },
        [CLASS_DEF_IDX(5, 2)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(6, 2)] = { .SkillId = RAIDS_CLASS_SKILL_ARBITER_MAX_RARITY },

        // row +3
        [CLASS_DEF_IDX(-6, 3)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE },
        [CLASS_DEF_IDX(-5, 3)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES },
        [CLASS_DEF_IDX(-4, 3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-3, 3)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES },
        [CLASS_DEF_IDX(-2, 3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-1, 3)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE },
        [CLASS_DEF_IDX(0, 3)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(1, 3)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(2, 3)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(3, 3)] = { .SkillId = RAIDS_CLASS_SKILL_ARBITER_MAX_RARITY },
        [CLASS_DEF_IDX(4, 3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(5, 3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA },
        [CLASS_DEF_IDX(6, 3)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH },

        // row +4
        [CLASS_DEF_IDX(-6, 4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-5, 4)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE },
        [CLASS_DEF_IDX(-3, 4)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-2, 4)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES },
        [CLASS_DEF_IDX(-1, 4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(0, 4)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(1, 4)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(2, 4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT },
        [CLASS_DEF_IDX(3, 4)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(5, 4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(6, 4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },

        // row +5
        [CLASS_DEF_IDX(-6, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_JACKPOT },
        [CLASS_DEF_IDX(-5, 5)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES },
        [CLASS_DEF_IDX(-4, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-3, 5)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES },
        [CLASS_DEF_IDX(-2, 5)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(-1, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(1, 5)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(2, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(3, 5)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE },
        [CLASS_DEF_IDX(4, 5)] = { .SkillId = RAIDS_CLASS_SKILL_VISIBOMB },
        [CLASS_DEF_IDX(5, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_JACKPOT },
        [CLASS_DEF_IDX(6, 5)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },

        // row +6
        [CLASS_DEF_IDX(-6, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-5, 6)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE },
        [CLASS_DEF_IDX(-4, 6)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-3, 6)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE },
        [CLASS_DEF_IDX(-2, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-1, 6)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(0, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(1, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(2, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ARBITER_MAX_RARITY },
        [CLASS_DEF_IDX(3, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(4, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_JACKPOT },
        [CLASS_DEF_IDX(5, 6)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH },
        [CLASS_DEF_IDX(6, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },

        // row +7
        [CLASS_DEF_IDX(-6, 7)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE },
        [CLASS_DEF_IDX(-5, 7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-4, 7)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES },
        [CLASS_DEF_IDX(-3, 7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-2, 7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_JACKPOT },
        [CLASS_DEF_IDX(-1, 7)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(0, 7)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES },
        [CLASS_DEF_IDX(1, 7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(2, 7)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(3, 7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(4, 7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(5, 7)] = { .SkillId = RAIDS_CLASS_SKILL_ENERGY_SHIELD },
        [CLASS_DEF_IDX(6, 7)] = { .SkillId = RAIDS_CLASS_SKILL_ARBITER_MAX_RARITY },
      },
    },
    [RAIDS_CLASS_JUGGERNAUT] = {
      .ClassType = RAIDS_CLASS_JUGGERNAUT,
      .Name = "Juggernaut",
      .WeaponMaxRarities = { -1, -1, -1, -1, -1, -1, RAIDS_ITEM_RARITY_UNCOMMON, -1 },
      .RequiredHeroLevel = 0,
      .Skills = {
        // northwest: flail, wrench, smash and area; northeast: magma cannon, close damage and kill sustain
        // southeast: holoshield, ironclad and flinch immunity; southwest: ammo drops and supplies
        // health, nanoleech and ammo alpha mods support every region; mobility helps approach both weapon routes
        // crit and ammo sustain are optional detours from the rarity routes
        // rarity access: rare flail in tier 1; legendary weapons in tier 2; mythics in tier 3
        // rarity costs: flail rare/legendary/mythic at 3/9/15 points; magma legendary/mythic at 13/17, holoshield at 13/16
        // area has 1/2/0 cells in tiers 1/2/3, for +5 mods along the flail route
        // eight regular damage cells grant +300%; close range adds +300%, wrench adds a separate +60%
        // damage budget: up to 7x from regular and close-range bonuses; wrench is excluded and reaches 7.6x
        // shields: ten capacity cells span all four regions; seven are tier 2 and three are tier 3
        // northwest and southeast offer recharge; southwest and southeast each offer recovery
        // flail and magma have optional shield detours; each region offers two or three capacity cells
        // corners: 4x smash guard northwest, mythic magma northeast, 4x flinch immunity southeast, 12.5x ammo drop southwest
        // smash guard and flinch immunity each have one cell, granting the full 100% max hp threshold

        // row -7
        [CLASS_DEF_IDX(-6, -7)] = { .SkillId = RAIDS_CLASS_SKILL_UNSTOPPABLE_SMASH },
        [CLASS_DEF_IDX(-5, -7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_JACKPOT },
        [CLASS_DEF_IDX(-4, -7)] = { .SkillId = RAIDS_CLASS_SKILL_FLAIL_MAX_RARITY },
        [CLASS_DEF_IDX(-3, -7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_JACKPOT },
        [CLASS_DEF_IDX(-2, -7)] = { .SkillId = RAIDS_CLASS_SKILL_BLOOD_FRENZY },
        [CLASS_DEF_IDX(-1, -7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(0, -7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(1, -7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(2, -7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(3, -7)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(4, -7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(5, -7)] = { .SkillId = RAIDS_CLASS_SKILL_ENERGY_SHIELD },
        [CLASS_DEF_IDX(6, -7)] = { .SkillId = RAIDS_CLASS_SKILL_MAGMA_CANNON_MAX_RARITY },

        // row -6
        [CLASS_DEF_IDX(-6, -6)] = { .SkillId = RAIDS_CLASS_SKILL_WRENCH_DAMAGE },
        [CLASS_DEF_IDX(-5, -6)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(-4, -6)] = { .SkillId = RAIDS_CLASS_SKILL_SHIELD_RECHARGE },
        [CLASS_DEF_IDX(-3, -6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-2, -6)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED },
        [CLASS_DEF_IDX(-1, -6)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(0, -6)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED },
        [CLASS_DEF_IDX(1, -6)] = { .SkillId = RAIDS_CLASS_SKILL_ENERGY_SHIELD },
        [CLASS_DEF_IDX(2, -6)] = { .SkillId = RAIDS_CLASS_SKILL_MAGMA_CANNON_MAX_RARITY },
        [CLASS_DEF_IDX(3, -6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(4, -6)] = { .SkillId = RAIDS_CLASS_SKILL_BLOOD_FRENZY },
        [CLASS_DEF_IDX(5, -6)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(6, -6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_JACKPOT },

        // row -5
        [CLASS_DEF_IDX(-6, -5)] = { .SkillId = RAIDS_CLASS_SKILL_CLOSE_RANGE_DAMAGE },
        [CLASS_DEF_IDX(-5, -5)] = { .SkillId = RAIDS_CLASS_SKILL_BLOOD_FRENZY },
        [CLASS_DEF_IDX(-4, -5)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-3, -5)] = { .SkillId = RAIDS_CLASS_SKILL_WRENCH_DAMAGE },
        [CLASS_DEF_IDX(-2, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA },
        [CLASS_DEF_IDX(-1, -5)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE },
        [CLASS_DEF_IDX(1, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(2, -5)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(3, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(4, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(5, -5)] = { .SkillId = RAIDS_CLASS_SKILL_SECOND_WIND },
        [CLASS_DEF_IDX(6, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },

        // row -4
        [CLASS_DEF_IDX(-6, -4)] = { .SkillId = RAIDS_CLASS_SKILL_ENERGY_SHIELD },
        [CLASS_DEF_IDX(-5, -4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-3, -4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-2, -4)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED },
        [CLASS_DEF_IDX(-1, -4)] = { .SkillId = RAIDS_CLASS_SKILL_ENERGY_SHIELD },
        [CLASS_DEF_IDX(0, -4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(1, -4)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(2, -4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(3, -4)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(5, -4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_JACKPOT },
        [CLASS_DEF_IDX(6, -4)] = { .SkillId = RAIDS_CLASS_SKILL_SECOND_WIND },

        // row -3
        [CLASS_DEF_IDX(-6, -3)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE },
        [CLASS_DEF_IDX(-5, -3)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED },
        [CLASS_DEF_IDX(-4, -3)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-3, -3)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED },
        [CLASS_DEF_IDX(-2, -3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-1, -3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(0, -3)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED },
        [CLASS_DEF_IDX(1, -3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(2, -3)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(3, -3)] = { .SkillId = RAIDS_CLASS_SKILL_MAGMA_CANNON_MAX_RARITY },
        [CLASS_DEF_IDX(4, -3)] = { .SkillId = RAIDS_CLASS_SKILL_CLOSE_RANGE_DAMAGE },
        [CLASS_DEF_IDX(5, -3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(6, -3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },

        // row -2
        [CLASS_DEF_IDX(-6, -2)] = { .SkillId = RAIDS_CLASS_SKILL_FLAIL_MAX_RARITY },
        [CLASS_DEF_IDX(-5, -2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-4, -2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-3, -2)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(-1, -2)] = { .SkillId = RAIDS_CLASS_SKILL_FLAIL_MAX_RARITY },
        [CLASS_DEF_IDX(0, -2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(1, -2)] = { .SkillId = RAIDS_CLASS_SKILL_MAGMA_CANNON_MAX_RARITY },
        [CLASS_DEF_IDX(3, -2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(4, -2)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(5, -2)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(6, -2)] = { .SkillId = RAIDS_CLASS_SKILL_MAGMA_CANNON_MAX_RARITY },

        // row -1
        [CLASS_DEF_IDX(-6, -1)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED },
        [CLASS_DEF_IDX(-5, -1)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-4, -1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA },
        [CLASS_DEF_IDX(-3, -1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-2, -1)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(-1, -1)] = { .SkillId = RAIDS_CLASS_SKILL_WRENCH_DAMAGE },
        [CLASS_DEF_IDX(0, -1)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(1, -1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(2, -1)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(3, -1)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(4, -1)] = { .SkillId = RAIDS_CLASS_SKILL_ENERGY_SHIELD },
        [CLASS_DEF_IDX(5, -1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(6, -1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },

        // row +0
        [CLASS_DEF_IDX(-6, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-5, 0)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE },
        [CLASS_DEF_IDX(-4, 0)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED },
        [CLASS_DEF_IDX(-3, 0)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE },
        [CLASS_DEF_IDX(-2, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA },
        [CLASS_DEF_IDX(-1, 0)] = { .SkillId = RAIDS_CLASS_SKILL_CLOSE_RANGE_DAMAGE },
        [CLASS_DEF_IDX(1, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_SPEED },
        [CLASS_DEF_IDX(2, 0)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(3, 0)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(4, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_SPEED },
        [CLASS_DEF_IDX(5, 0)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(6, 0)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },

        // row +1
        [CLASS_DEF_IDX(-6, 1)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-5, 1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-4, 1)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE },
        [CLASS_DEF_IDX(-3, 1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-2, 1)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES },
        [CLASS_DEF_IDX(-1, 1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(0, 1)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(1, 1)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(2, 1)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(3, 1)] = { .SkillId = RAIDS_CLASS_SKILL_ENERGY_SHIELD },
        [CLASS_DEF_IDX(4, 1)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(5, 1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(6, 1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },

        // row +2
        [CLASS_DEF_IDX(-6, 2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-5, 2)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES },
        [CLASS_DEF_IDX(-4, 2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-3, 2)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-1, 2)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE },
        [CLASS_DEF_IDX(0, 2)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(1, 2)] = { .SkillId = RAIDS_CLASS_SKILL_HOLOSHIELD_MAX_RARITY },
        [CLASS_DEF_IDX(3, 2)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(4, 2)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(5, 2)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(6, 2)] = { .SkillId = RAIDS_CLASS_SKILL_HOLOSHIELD_MAX_RARITY },

        // row +3
        [CLASS_DEF_IDX(-6, 3)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE },
        [CLASS_DEF_IDX(-5, 3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-4, 3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-3, 3)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES },
        [CLASS_DEF_IDX(-2, 3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-1, 3)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES },
        [CLASS_DEF_IDX(0, 3)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(1, 3)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(2, 3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(3, 3)] = { .SkillId = RAIDS_CLASS_SKILL_HOLOSHIELD_MAX_RARITY },
        [CLASS_DEF_IDX(4, 3)] = { .SkillId = RAIDS_CLASS_SKILL_ENERGY_SHIELD },
        [CLASS_DEF_IDX(5, 3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(6, 3)] = { .SkillId = RAIDS_CLASS_SKILL_SECOND_WIND },

        // row +4
        [CLASS_DEF_IDX(-6, 4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-5, 4)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES },
        [CLASS_DEF_IDX(-3, 4)] = { .SkillId = RAIDS_CLASS_SKILL_ENERGY_SHIELD },
        [CLASS_DEF_IDX(-2, 4)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE },
        [CLASS_DEF_IDX(-1, 4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(0, 4)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(1, 4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(2, 4)] = { .SkillId = RAIDS_CLASS_SKILL_ENERGY_SHIELD },
        [CLASS_DEF_IDX(3, 4)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(5, 4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(6, 4)] = { .SkillId = RAIDS_CLASS_SKILL_IRONCLAD },

        // row +5
        [CLASS_DEF_IDX(-6, 5)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-5, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_JACKPOT },
        [CLASS_DEF_IDX(-4, 5)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES },
        [CLASS_DEF_IDX(-3, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-2, 5)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES },
        [CLASS_DEF_IDX(-1, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(1, 5)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(2, 5)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(3, 5)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE },
        [CLASS_DEF_IDX(4, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(5, 5)] = { .SkillId = RAIDS_CLASS_SKILL_IRONCLAD },
        [CLASS_DEF_IDX(6, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },

        // row +6
        [CLASS_DEF_IDX(-6, 6)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES },
        [CLASS_DEF_IDX(-5, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ENERGY_SHIELD },
        [CLASS_DEF_IDX(-4, 6)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-3, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_JACKPOT },
        [CLASS_DEF_IDX(-2, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-1, 6)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE },
        [CLASS_DEF_IDX(0, 6)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(1, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(2, 6)] = { .SkillId = RAIDS_CLASS_SKILL_HOLOSHIELD_MAX_RARITY },
        [CLASS_DEF_IDX(3, 6)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(4, 6)] = { .SkillId = RAIDS_CLASS_SKILL_IRONCLAD },
        [CLASS_DEF_IDX(5, 6)] = { .SkillId = RAIDS_CLASS_SKILL_HOLOSHIELD_MAX_RARITY },
        [CLASS_DEF_IDX(6, 6)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },

        // row +7
        [CLASS_DEF_IDX(-6, 7)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE },
        [CLASS_DEF_IDX(-5, 7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-4, 7)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE },
        [CLASS_DEF_IDX(-3, 7)] = { .SkillId = RAIDS_CLASS_SKILL_SHIELD_RECOVERY },
        [CLASS_DEF_IDX(-2, 7)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE },
        [CLASS_DEF_IDX(-1, 7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(0, 7)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(1, 7)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(2, 7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_JACKPOT },
        [CLASS_DEF_IDX(3, 7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(4, 7)] = { .SkillId = RAIDS_CLASS_SKILL_SHIELD_RECOVERY },
        [CLASS_DEF_IDX(5, 7)] = { .SkillId = RAIDS_CLASS_SKILL_SHIELD_RECHARGE },
        [CLASS_DEF_IDX(6, 7)] = { .SkillId = RAIDS_CLASS_SKILL_FLINCH_IMMUNITY },
      },
    },
    [RAIDS_CLASS_INFILTRATOR] = {
      .ClassType = RAIDS_CLASS_INFILTRATOR,
      .Name = "Infiltrator",
      .WeaponMaxRarities = { RAIDS_ITEM_RARITY_RARE, -1, -1, -1, -1, -1, RAIDS_ITEM_RARITY_UNCOMMON, -1 },
      .RequiredHeroLevel = 80,
      .Skills = {
        // northwest: vipers, stealth and mobile shooting; northeast: arbiter, blast reach and airborne explosions
        // southeast: flail, aerial melee and parkour; southwest: ammo drops and supplies
        // health, nanoleech and ammo alpha mods support every region; movement and chargeboots support each weapon route
        // crit and ammo sustain are optional detours from the rarity routes
        // rarity access: starting rare vipers and tier 1 rare flail; legendary weapons in tier 2; mythics in tier 3
        // arbiter and flail finish their rarity paths at the northeast and southeast corners
        // rarity costs: vipers legendary/mythic at 8/14 points; flail rare/legendary/mythic at 3/7/13; arbiter legendary/mythic at 13/17
        // area has 1/2/0 cells in tiers 1/2/3, for +5 mods shared between the three weapon regions
        // arbiter's four blast reach cells allow full explosion edge-damage retention
        // hacking speed follows arbiter: 2/2/1 cells in tiers 1/2/3, granting +10%/+20%/+30% each
        // utility budgets: 2 stealth, 2 jumps, 3 hoverboots, 3 wall walking and 1 gold bolt indicator
        // tier 1: two +5% movement cells, one extra jump and an optional gold bolt indicator
        // tier 2: first hoverboots and stealth; tier 3: wall walking and remaining utility upgrades
        // six regular damage cells grant +150%; airborne damage adds +150%, up to 4x airborne or 2.5x grounded
        // shields: one capacity cell per weapon route; one recharge and one recovery cell by southeast mobility
        // all shield options are tier 3; supplies stay southwest
        // corners: 5x movement northwest, mythic arbiter northeast, mythic flail southeast, 12.5x ammo drop southwest

        // row -7
        [CLASS_DEF_IDX(-6, -7)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED },
        [CLASS_DEF_IDX(-5, -7)] = { .SkillId = RAIDS_CLASS_SKILL_ENERGY_SHIELD },
        [CLASS_DEF_IDX(-4, -7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_JACKPOT },
        [CLASS_DEF_IDX(-3, -7)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(-2, -7)] = { .SkillId = RAIDS_CLASS_SKILL_VIPER_MAX_RARITY },
        [CLASS_DEF_IDX(-1, -7)] = { .SkillId = RAIDS_CLASS_SKILL_STEALTH },
        [CLASS_DEF_IDX(0, -7)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(1, -7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(2, -7)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED },
        [CLASS_DEF_IDX(3, -7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_JACKPOT },
        [CLASS_DEF_IDX(4, -7)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(5, -7)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH },
        [CLASS_DEF_IDX(6, -7)] = { .SkillId = RAIDS_CLASS_SKILL_ARBITER_MAX_RARITY },

        // row -6
        [CLASS_DEF_IDX(-6, -6)] = { .SkillId = RAIDS_CLASS_SKILL_WALL_WALKING },
        [CLASS_DEF_IDX(-5, -6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_JACKPOT },
        [CLASS_DEF_IDX(-4, -6)] = { .SkillId = RAIDS_CLASS_SKILL_STEALTH },
        [CLASS_DEF_IDX(-3, -6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-2, -6)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED },
        [CLASS_DEF_IDX(-1, -6)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(0, -6)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(1, -6)] = { .SkillId = RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH },
        [CLASS_DEF_IDX(2, -6)] = { .SkillId = RAIDS_CLASS_SKILL_ARBITER_MAX_RARITY },
        [CLASS_DEF_IDX(3, -6)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(4, -6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_JACKPOT },
        [CLASS_DEF_IDX(5, -6)] = { .SkillId = RAIDS_CLASS_SKILL_HACKING_SPEED },
        [CLASS_DEF_IDX(6, -6)] = { .SkillId = RAIDS_CLASS_SKILL_AIR_SUPERIORITY },

        // row -5
        [CLASS_DEF_IDX(-6, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-5, -5)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED },
        [CLASS_DEF_IDX(-4, -5)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-3, -5)] = { .SkillId = RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH },
        [CLASS_DEF_IDX(-2, -5)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE },
        [CLASS_DEF_IDX(-1, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(1, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(2, -5)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(3, -5)] = { .SkillId = RAIDS_CLASS_SKILL_HACKING_SPEED },
        [CLASS_DEF_IDX(4, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(5, -5)] = { .SkillId = RAIDS_CLASS_SKILL_HOVERBOOTS },
        [CLASS_DEF_IDX(6, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ENERGY_SHIELD },

        // row -4
        [CLASS_DEF_IDX(-6, -4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-5, -4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-3, -4)] = { .SkillId = RAIDS_CLASS_SKILL_HOVERBOOTS },
        [CLASS_DEF_IDX(-2, -4)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED },
        [CLASS_DEF_IDX(-1, -4)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(0, -4)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(1, -4)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(2, -4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(3, -4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(5, -4)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(6, -4)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH },

        // row -3
        [CLASS_DEF_IDX(-6, -3)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED },
        [CLASS_DEF_IDX(-5, -3)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-4, -3)] = { .SkillId = RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH },
        [CLASS_DEF_IDX(-3, -3)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-2, -3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-1, -3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(0, -3)] = { .SkillId = RAIDS_CLASS_SKILL_HACKING_SPEED },
        [CLASS_DEF_IDX(1, -3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(2, -3)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(3, -3)] = { .SkillId = RAIDS_CLASS_SKILL_ARBITER_MAX_RARITY },
        [CLASS_DEF_IDX(4, -3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA },
        [CLASS_DEF_IDX(5, -3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(6, -3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },

        // row -2
        [CLASS_DEF_IDX(-6, -2)] = { .SkillId = RAIDS_CLASS_SKILL_VIPER_MAX_RARITY },
        [CLASS_DEF_IDX(-5, -2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-4, -2)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(-3, -2)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED },
        [CLASS_DEF_IDX(-1, -2)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(0, -2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(1, -2)] = { .SkillId = RAIDS_CLASS_SKILL_ARBITER_MAX_RARITY },
        [CLASS_DEF_IDX(3, -2)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH },
        [CLASS_DEF_IDX(4, -2)] = { .SkillId = RAIDS_CLASS_SKILL_HACKING_SPEED },
        [CLASS_DEF_IDX(5, -2)] = { .SkillId = RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH },
        [CLASS_DEF_IDX(6, -2)] = { .SkillId = RAIDS_CLASS_SKILL_ARBITER_MAX_RARITY },

        // row -1
        [CLASS_DEF_IDX(-6, -1)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-5, -1)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED },
        [CLASS_DEF_IDX(-4, -1)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-3, -1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-2, -1)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE },
        [CLASS_DEF_IDX(-1, -1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA },
        [CLASS_DEF_IDX(0, -1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(1, -1)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH },
        [CLASS_DEF_IDX(2, -1)] = { .SkillId = RAIDS_CLASS_SKILL_EXTRA_JUMPS },
        [CLASS_DEF_IDX(3, -1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(4, -1)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(5, -1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(6, -1)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED },

        // row +0
        [CLASS_DEF_IDX(-6, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-5, 0)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-4, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-3, 0)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED },
        [CLASS_DEF_IDX(-2, 0)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(-1, 0)] = { .SkillId = RAIDS_CLASS_SKILL_AIR_SUPERIORITY },
        [CLASS_DEF_IDX(1, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_SPEED },
        [CLASS_DEF_IDX(2, 0)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(3, 0)] = { .SkillId = RAIDS_CLASS_SKILL_HACKING_SPEED },
        [CLASS_DEF_IDX(4, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_SPEED },
        [CLASS_DEF_IDX(5, 0)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(6, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },

        // row +1
        [CLASS_DEF_IDX(-6, 1)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-5, 1)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES },
        [CLASS_DEF_IDX(-4, 1)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-3, 1)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE },
        [CLASS_DEF_IDX(-2, 1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-1, 1)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE },
        [CLASS_DEF_IDX(0, 1)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED },
        [CLASS_DEF_IDX(1, 1)] = { .SkillId = RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH },
        [CLASS_DEF_IDX(2, 1)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(3, 1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(4, 1)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(5, 1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(6, 1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },

        // row +2
        [CLASS_DEF_IDX(-6, 2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-5, 2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-4, 2)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES },
        [CLASS_DEF_IDX(-3, 2)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-1, 2)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES },
        [CLASS_DEF_IDX(0, 2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(1, 2)] = { .SkillId = RAIDS_CLASS_SKILL_FLAIL_MAX_RARITY },
        [CLASS_DEF_IDX(3, 2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA },
        [CLASS_DEF_IDX(4, 2)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(5, 2)] = { .SkillId = RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH },
        [CLASS_DEF_IDX(6, 2)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },

        // row +3
        [CLASS_DEF_IDX(-6, 3)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE },
        [CLASS_DEF_IDX(-5, 3)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(-4, 3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-3, 3)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(-2, 3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-1, 3)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(0, 3)] = { .SkillId = RAIDS_CLASS_SKILL_GOLD_BOLT_INDICATOR },
        [CLASS_DEF_IDX(1, 3)] = { .SkillId = RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH },
        [CLASS_DEF_IDX(2, 3)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(3, 3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(4, 3)] = { .SkillId = RAIDS_CLASS_SKILL_AIR_SUPERIORITY },
        [CLASS_DEF_IDX(5, 3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(6, 3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_JACKPOT },

        // row +4
        [CLASS_DEF_IDX(-6, 4)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES },
        [CLASS_DEF_IDX(-5, 4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-3, 4)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-2, 4)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES },
        [CLASS_DEF_IDX(-1, 4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(0, 4)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE },
        [CLASS_DEF_IDX(1, 4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(2, 4)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED },
        [CLASS_DEF_IDX(3, 4)] = { .SkillId = RAIDS_CLASS_SKILL_FLAIL_MAX_RARITY },
        [CLASS_DEF_IDX(5, 4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(6, 4)] = { .SkillId = RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH },

        // row +5
        [CLASS_DEF_IDX(-6, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_JACKPOT },
        [CLASS_DEF_IDX(-5, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-4, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_JACKPOT },
        [CLASS_DEF_IDX(-3, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-2, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-1, 5)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(1, 5)] = { .SkillId = RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH },
        [CLASS_DEF_IDX(2, 5)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE },
        [CLASS_DEF_IDX(3, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(4, 5)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED },
        [CLASS_DEF_IDX(5, 5)] = { .SkillId = RAIDS_CLASS_SKILL_HOVERBOOTS },
        [CLASS_DEF_IDX(6, 5)] = { .SkillId = RAIDS_CLASS_SKILL_EXTRA_JUMPS },

        // row +6
        [CLASS_DEF_IDX(-6, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-5, 6)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES },
        [CLASS_DEF_IDX(-4, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-3, 6)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE },
        [CLASS_DEF_IDX(-2, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-1, 6)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE },
        [CLASS_DEF_IDX(0, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(1, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(2, 6)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(3, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_JACKPOT },
        [CLASS_DEF_IDX(4, 6)] = { .SkillId = RAIDS_CLASS_SKILL_SHIELD_RECOVERY },
        [CLASS_DEF_IDX(5, 6)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE },
        [CLASS_DEF_IDX(6, 6)] = { .SkillId = RAIDS_CLASS_SKILL_WALL_WALKING },

        // row +7
        [CLASS_DEF_IDX(-6, 7)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE },
        [CLASS_DEF_IDX(-5, 7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-4, 7)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE },
        [CLASS_DEF_IDX(-3, 7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-2, 7)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES },
        [CLASS_DEF_IDX(-1, 7)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(0, 7)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(1, 7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(2, 7)] = { .SkillId = RAIDS_CLASS_SKILL_ENERGY_SHIELD },
        [CLASS_DEF_IDX(3, 7)] = { .SkillId = RAIDS_CLASS_SKILL_WALL_WALKING },
        [CLASS_DEF_IDX(4, 7)] = { .SkillId = RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH },
        [CLASS_DEF_IDX(5, 7)] = { .SkillId = RAIDS_CLASS_SKILL_SHIELD_RECHARGE },
        [CLASS_DEF_IDX(6, 7)] = { .SkillId = RAIDS_CLASS_SKILL_FLAIL_MAX_RARITY },
      },
    },
    [RAIDS_CLASS_FIELD_MEDIC] = {
      .ClassType = RAIDS_CLASS_FIELD_MEDIC,
      .Name = "Field Medic",
      .WeaponMaxRarities = { -1, -1, -1, -1, RAIDS_ITEM_RARITY_RARE, -1, -1, RAIDS_ITEM_RARITY_RARE },
      .RequiredHeroLevel = 40,
      .Skills = {
        // northwest: fusion, healing fields and combat medic; northeast: ammo fields and field upgrades
        // southeast: holoshield, shield fields, hacking fields and defense; southwest: mines, blast reach, area and impact
        // ammo drops and efficient supplies stay northeast; ammo and nanoleech mods support every region
        // healing fields follow the northwest path toward combat medic; crit stays an optional rarity detour
        // rarity access: starting rare mines and holoshield; legendary weapons in tier 2; mythics in tier 3
        // fusion finishes its rarity path on the northwest outer edge; mines and holoshield remain south
        // rarity costs: fusion legendary/mythic at 13/16 points; mines and holoshield at 8/14
        // area has 1/2/0 cells for +5 mods along mines; impact has 2/4/0 cells for +10 along fusion and mines
        // one healing field and one ammo field cell per tier, all 1x: +10 hp and +5% max ammo per pulse per cell
        // medic shot adds +50 hp in tier 2, +50 hp in tier 3 and +150 hp at the corner, totaling +250 hp per hit
        // eight regular damage cells grant +300%, up to 4x
        // northeast adds three radius cells, two cooldown cells and two duration cells; southeast adds two shield fields
        // radius starts in tier 2; the remaining new field upgrades are tier 3
        // radius cells add +10%/+10%/+30%, totaling +50% field radius
        // southwest damage fields add +50% in tier 2, +75% in tier 3 and +125% at the corner, totaling +250%
        // shields: three capacity and one recharge cell southeast, with one capacity option by fusion and mines
        // right and southeast hacking fields: +10% in tier 1, +20% in tier 2 and +50% at the corner, totaling +80%
        // holoshield slowdown unlocks once in tier 2, retaining the fixed short-freeze effect
        // corners: 3x medic shot northwest, 3x field radius northeast, 5x hacking field southeast, 5x damage field southwest

        // row -7
        [CLASS_DEF_IDX(-6, -7)] = { .SkillId = RAIDS_CLASS_SKILL_COMBAT_MEDIC },
        [CLASS_DEF_IDX(-5, -7)] = { .SkillId = RAIDS_CLASS_SKILL_ENERGY_SHIELD },
        [CLASS_DEF_IDX(-4, -7)] = { .SkillId = RAIDS_CLASS_SKILL_COMBAT_MEDIC },
        [CLASS_DEF_IDX(-3, -7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_JACKPOT },
        [CLASS_DEF_IDX(-2, -7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-1, -7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(0, -7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(1, -7)] = { .SkillId = RAIDS_CLASS_SKILL_FIELD_RADIUS },
        [CLASS_DEF_IDX(2, -7)] = { .SkillId = RAIDS_CLASS_SKILL_FIELD_DURATION },
        [CLASS_DEF_IDX(3, -7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(4, -7)] = { .SkillId = RAIDS_CLASS_SKILL_FIELD_RECHARGE },
        [CLASS_DEF_IDX(5, -7)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES },
        [CLASS_DEF_IDX(6, -7)] = { .SkillId = RAIDS_CLASS_SKILL_FIELD_RADIUS },

        // row -6
        [CLASS_DEF_IDX(-6, -6)] = { .SkillId = RAIDS_CLASS_SKILL_FUSION_MAX_RARITY },
        [CLASS_DEF_IDX(-5, -6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_JACKPOT },
        [CLASS_DEF_IDX(-4, -6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-3, -6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-2, -6)] = { .SkillId = RAIDS_CLASS_SKILL_FUSION_MAX_RARITY },
        [CLASS_DEF_IDX(-1, -6)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(0, -6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(1, -6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(2, -6)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES },
        [CLASS_DEF_IDX(3, -6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(4, -6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(5, -6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_JACKPOT },
        [CLASS_DEF_IDX(6, -6)] = { .SkillId = RAIDS_CLASS_SKILL_FIELD_RECHARGE },

        // row -5
        [CLASS_DEF_IDX(-6, -5)] = { .SkillId = RAIDS_CLASS_SKILL_HEALING_FIELD },
        [CLASS_DEF_IDX(-5, -5)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE },
        [CLASS_DEF_IDX(-4, -5)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(-3, -5)] = { .SkillId = RAIDS_CLASS_SKILL_HEALING_FIELD },
        [CLASS_DEF_IDX(-2, -5)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(-1, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(1, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(2, -5)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(3, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(4, -5)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE },
        [CLASS_DEF_IDX(5, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(6, -5)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_FIELD },

        // row -4
        [CLASS_DEF_IDX(-6, -4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-5, -4)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(-3, -4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-2, -4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT },
        [CLASS_DEF_IDX(-1, -4)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE },
        [CLASS_DEF_IDX(0, -4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(1, -4)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES },
        [CLASS_DEF_IDX(2, -4)] = { .SkillId = RAIDS_CLASS_SKILL_FIELD_RADIUS },
        [CLASS_DEF_IDX(3, -4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(5, -4)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES },
        [CLASS_DEF_IDX(6, -4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_JACKPOT },

        // row -3
        [CLASS_DEF_IDX(-6, -3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-5, -3)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-4, -3)] = { .SkillId = RAIDS_CLASS_SKILL_COMBAT_MEDIC },
        [CLASS_DEF_IDX(-3, -3)] = { .SkillId = RAIDS_CLASS_SKILL_FUSION_MAX_RARITY },
        [CLASS_DEF_IDX(-2, -3)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(-1, -3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(0, -3)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE },
        [CLASS_DEF_IDX(1, -3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(2, -3)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES },
        [CLASS_DEF_IDX(3, -3)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE },
        [CLASS_DEF_IDX(4, -3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(5, -3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(6, -3)] = { .SkillId = RAIDS_CLASS_SKILL_FIELD_DURATION },

        // row -2
        [CLASS_DEF_IDX(-6, -2)] = { .SkillId = RAIDS_CLASS_SKILL_FUSION_MAX_RARITY },
        [CLASS_DEF_IDX(-5, -2)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(-4, -2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-3, -2)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-1, -2)] = { .SkillId = RAIDS_CLASS_SKILL_FUSION_MAX_RARITY },
        [CLASS_DEF_IDX(0, -2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(1, -2)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES },
        [CLASS_DEF_IDX(3, -2)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES },
        [CLASS_DEF_IDX(4, -2)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(5, -2)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE },
        [CLASS_DEF_IDX(6, -2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },

        // row -1
        [CLASS_DEF_IDX(-6, -1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-5, -1)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-4, -1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT },
        [CLASS_DEF_IDX(-3, -1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-2, -1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT },
        [CLASS_DEF_IDX(-1, -1)] = { .SkillId = RAIDS_CLASS_SKILL_HEALING_FIELD },
        [CLASS_DEF_IDX(0, -1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(1, -1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(2, -1)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE },
        [CLASS_DEF_IDX(3, -1)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(4, -1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(5, -1)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_FIELD },
        [CLASS_DEF_IDX(6, -1)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE },

        // row +0
        [CLASS_DEF_IDX(-6, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-5, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-4, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-3, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-2, 0)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH },
        [CLASS_DEF_IDX(-1, 0)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(1, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_SPEED },
        [CLASS_DEF_IDX(2, 0)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(3, 0)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_FIELD },
        [CLASS_DEF_IDX(4, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_SPEED },
        [CLASS_DEF_IDX(5, 0)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(6, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },

        // row +1
        [CLASS_DEF_IDX(-6, 1)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-5, 1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-4, 1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA },
        [CLASS_DEF_IDX(-3, 1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-2, 1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT },
        [CLASS_DEF_IDX(-1, 1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA },
        [CLASS_DEF_IDX(0, 1)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(1, 1)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(2, 1)] = { .SkillId = RAIDS_CLASS_SKILL_HACKING_FIELD },
        [CLASS_DEF_IDX(3, 1)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(4, 1)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(5, 1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(6, 1)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },

        // row +2
        [CLASS_DEF_IDX(-6, 2)] = { .SkillId = RAIDS_CLASS_SKILL_MINE_LAUNCHER_MAX_RARITY },
        [CLASS_DEF_IDX(-5, 2)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_FIELD },
        [CLASS_DEF_IDX(-4, 2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT },
        [CLASS_DEF_IDX(-3, 2)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH },
        [CLASS_DEF_IDX(-1, 2)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(0, 2)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(1, 2)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(3, 2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(4, 2)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(5, 2)] = { .SkillId = RAIDS_CLASS_SKILL_HACKING_FIELD },
        [CLASS_DEF_IDX(6, 2)] = { .SkillId = RAIDS_CLASS_SKILL_HOLOSHIELD_MAX_RARITY },

        // row +3
        [CLASS_DEF_IDX(-6, 3)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH },
        [CLASS_DEF_IDX(-5, 3)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-4, 3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-3, 3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA },
        [CLASS_DEF_IDX(-2, 3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-1, 3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(0, 3)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(1, 3)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE },
        [CLASS_DEF_IDX(2, 3)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(3, 3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(4, 3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(5, 3)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(6, 3)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },

        // row +4
        [CLASS_DEF_IDX(-6, 4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_JACKPOT },
        [CLASS_DEF_IDX(-5, 4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-3, 4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-2, 4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT },
        [CLASS_DEF_IDX(-1, 4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(0, 4)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(1, 4)] = { .SkillId = RAIDS_CLASS_SKILL_HOLOSHIELD_SLOWDOWN },
        [CLASS_DEF_IDX(2, 4)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(3, 4)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(5, 4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(6, 4)] = { .SkillId = RAIDS_CLASS_SKILL_ENERGY_SHIELD },

        // row +5
        [CLASS_DEF_IDX(-6, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-5, 5)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-4, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-3, 5)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(-2, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-1, 5)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE },
        [CLASS_DEF_IDX(1, 5)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(2, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(3, 5)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(4, 5)] = { .SkillId = RAIDS_CLASS_SKILL_SHIELD_FIELD },
        [CLASS_DEF_IDX(5, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ENERGY_SHIELD },
        [CLASS_DEF_IDX(6, 5)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },

        // row +6
        [CLASS_DEF_IDX(-6, 6)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH },
        [CLASS_DEF_IDX(-5, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(-4, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_JACKPOT },
        [CLASS_DEF_IDX(-3, 6)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_FIELD },
        [CLASS_DEF_IDX(-2, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-1, 6)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(0, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(1, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(2, 6)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(3, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ENERGY_SHIELD },
        [CLASS_DEF_IDX(4, 6)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH },
        [CLASS_DEF_IDX(5, 6)] = { .SkillId = RAIDS_CLASS_SKILL_SHIELD_FIELD },
        [CLASS_DEF_IDX(6, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_JACKPOT },

        // row +7
        [CLASS_DEF_IDX(-6, 7)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_FIELD },
        [CLASS_DEF_IDX(-5, 7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-4, 7)] = { .SkillId = RAIDS_CLASS_SKILL_ENERGY_SHIELD },
        [CLASS_DEF_IDX(-3, 7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(-2, 7)] = { .SkillId = RAIDS_CLASS_SKILL_MINE_LAUNCHER_MAX_RARITY },
        [CLASS_DEF_IDX(-1, 7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH },
        [CLASS_DEF_IDX(0, 7)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY },
        [CLASS_DEF_IDX(1, 7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(2, 7)] = { .SkillId = RAIDS_CLASS_SKILL_HOLOSHIELD_MAX_RARITY },
        [CLASS_DEF_IDX(3, 7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_JACKPOT },
        [CLASS_DEF_IDX(4, 7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO },
        [CLASS_DEF_IDX(5, 7)] = { .SkillId = RAIDS_CLASS_SKILL_SHIELD_RECHARGE },
        [CLASS_DEF_IDX(6, 7)] = { .SkillId = RAIDS_CLASS_SKILL_HACKING_FIELD },
      },
    },
  };
  return definitions;
}

//--------------------------------------------------------------------------
// grid access
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
float classesGetSkillMultiplier(const RaidsClassSkillDef_t* skill)
{
  return skill ? skill->MultiplierQuarters * 0.25f : 0;
}

//--------------------------------------------------------------------------
int classesGetCellDistance(int cellIndex)
{
  int x = cellIndex % RAIDS_CLASS_GRID_SIZE - RAIDS_CLASS_GRID_CENTER;
  int y = cellIndex / RAIDS_CLASS_GRID_SIZE - RAIDS_CLASS_GRID_CENTER;
  return (x < 0 ? -x : x) + (y < 0 ? -y : y);
}

//--------------------------------------------------------------------------
int classesGridIsCorner(int cellIndex)
{
  if (cellIndex < 0 || cellIndex >= RAIDS_MAX_CLASS_SKILLS) return 0;
  int x = cellIndex % RAIDS_CLASS_GRID_SIZE - RAIDS_CLASS_GRID_CENTER;
  int y = cellIndex / RAIDS_CLASS_GRID_SIZE - RAIDS_CLASS_GRID_CENTER;
  return (x == -CLASS_GRID_CORNER_X || x == CLASS_GRID_CORNER_X)
    && (y == -CLASS_GRID_CORNER_Y || y == CLASS_GRID_CORNER_Y);
}

//--------------------------------------------------------------------------
// return the earliest class level that opens this tile, independently of its path
int classesGridGetRequiredLevel(int cellIndex)
{
  if (cellIndex < 0 || cellIndex >= RAIDS_MAX_CLASS_SKILLS) return -1;
  if (!CLASS_GRID_TIER_LIMITS_ENABLED) return 0;
  int distance = classesGetCellDistance(cellIndex);
  if (distance <= CLASS_GRID_TIER_1_RADIUS) return 0;
  if (distance <= CLASS_GRID_TIER_2_RADIUS) return RAIDS_CLASS_LEVELS_PER_TIER + 1;
  return RAIDS_CLASS_LEVELS_PER_TIER * 2 + 1;
}

//--------------------------------------------------------------------------
int classesGridIsAdjacent(int cellIndex, int otherIndex)
{
  if (cellIndex < 0 || cellIndex >= RAIDS_MAX_CLASS_SKILLS) return 0;
  if (otherIndex < 0 || otherIndex >= RAIDS_MAX_CLASS_SKILLS) return 0;
  int dx = cellIndex % RAIDS_CLASS_GRID_SIZE - otherIndex % RAIDS_CLASS_GRID_SIZE;
  int dy = cellIndex / RAIDS_CLASS_GRID_SIZE - otherIndex / RAIDS_CLASS_GRID_SIZE;
  return dx * dx + dy * dy == 1;
}

//--------------------------------------------------------------------------
int classesGridGetNeighbors(int cellIndex, u16* neighbors)
{
  if (!neighbors) return 0;
  if (cellIndex < 0 || cellIndex >= RAIDS_MAX_CLASS_SKILLS) return 0;
  int count = 0;
  if (cellIndex % RAIDS_CLASS_GRID_SIZE > 0) neighbors[count++] = cellIndex - 1;
  if (cellIndex % RAIDS_CLASS_GRID_SIZE < RAIDS_CLASS_GRID_SIZE - 1) neighbors[count++] = cellIndex + 1;
  if (cellIndex >= RAIDS_CLASS_GRID_SIZE) neighbors[count++] = cellIndex - RAIDS_CLASS_GRID_SIZE;
  if (cellIndex < RAIDS_MAX_CLASS_SKILLS - RAIDS_CLASS_GRID_SIZE) neighbors[count++] = cellIndex + RAIDS_CLASS_GRID_SIZE;
  return count;
}

//--------------------------------------------------------------------------
int classesGridIsPurchased(const u8* purchased, int cellIndex)
{
  if (!purchased) return 0;
  if (cellIndex < 0 || cellIndex >= RAIDS_MAX_CLASS_SKILLS) return 0;
  if (cellIndex == RAIDS_CLASS_GRID_CENTER_INDEX) return 0;
  return (purchased[cellIndex / 8] >> (cellIndex % 8)) & 1;
}

//--------------------------------------------------------------------------
void classesGridSetPurchased(u8* purchased, int cellIndex)
{
  if (!purchased) return;
  if (cellIndex < 0 || cellIndex >= RAIDS_MAX_CLASS_SKILLS) return;
  if (cellIndex == RAIDS_CLASS_GRID_CENTER_INDEX) return;
  purchased[cellIndex / 8] |= 1 << (cellIndex % 8);
}

//--------------------------------------------------------------------------
int classesGridCountPurchased(const u8* purchased)
{
  int count = 0;
  int i;
  for (i = 0; i < RAIDS_MAX_CLASS_SKILLS; ++i) count += classesGridIsPurchased(purchased, i);
  return count;
}

//--------------------------------------------------------------------------
void classesGridGetConnected(const RaidsClassDef_t* def, const u8* purchased, u8* connected)
{
  if (!connected) return;
  memset(connected, 0, RAIDS_CLASS_GRID_BYTES);
  if (!def || !purchased) return;

  // seed only from the free center so disconnected islands cannot activate themselves
  u16 queue[RAIDS_MAX_CLASS_SKILLS];
  int first = 0;
  int last = 0;
  queue[last++] = RAIDS_CLASS_GRID_CENTER_INDEX;
  while (first < last) {
    u16 neighbors[4];
    int count = classesGridGetNeighbors(queue[first++], neighbors);
    int i;
    for (i = 0; i < count; ++i) {
      int cellIndex = neighbors[i];
      if (!def->Skills[cellIndex].SkillId || !classesGridIsPurchased(purchased, cellIndex)) continue;
      if (classesGridIsPurchased(connected, cellIndex)) continue;
      classesGridSetPurchased(connected, cellIndex);
      queue[last++] = cellIndex;
    }
  }
}

//--------------------------------------------------------------------------
// exclude tier-locked tiles before finding paths so they cannot bridge active skills
void classesGridGetConnectedAtLevel(const RaidsClassDef_t* def, const u8* purchased, u8* connected, int level)
{
  u8 available[RAIDS_CLASS_GRID_BYTES];
  memset(available, 0, sizeof(available));
  int i;
  if (purchased) {
    for (i = 0; i < RAIDS_MAX_CLASS_SKILLS; ++i) {
      if (classesGridGetRequiredLevel(i) <= level && classesGridIsPurchased(purchased, i))
        classesGridSetPurchased(available, i);
    }
  }
  classesGridGetConnected(def, available, connected);
}

//--------------------------------------------------------------------------
int classesGridHasAccess(const RaidsClassDef_t* def, const u8* connected, int cellIndex)
{
  if (!def) return 0;
  if (cellIndex < 0 || cellIndex >= RAIDS_MAX_CLASS_SKILLS) return 0;
  if (!def->Skills[cellIndex].SkillId || cellIndex == RAIDS_CLASS_GRID_CENTER_INDEX) return 0;
  u16 neighbors[4];
  int count = classesGridGetNeighbors(cellIndex, neighbors);
  int i;
  for (i = 0; i < count; ++i) {
    if (neighbors[i] == RAIDS_CLASS_GRID_CENTER_INDEX || classesGridIsPurchased(connected, neighbors[i])) return 1;
  }
  return 0;
}

//--------------------------------------------------------------------------
// profile resolution
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
// join each nearest rarity cell to the growing route using cardinal steps
void classesGridGetRarityRoutes(const RaidsClassDef_t* def, u8* routes)
{
  u16 queue[RAIDS_MAX_CLASS_SKILLS];
  u16 previous[RAIDS_MAX_CLASS_SKILLS];
  memset(routes, 0, RAIDS_CLASS_GRID_BYTES);
  routes[RAIDS_CLASS_GRID_CENTER_INDEX / 8] |= 1 << (RAIDS_CLASS_GRID_CENTER_INDEX % 8);

  while (1) {
    memset(previous, 0xFF, sizeof(previous));
    int first = 0;
    int last = 0;
    int i;
    for (i = 0; i < RAIDS_MAX_CLASS_SKILLS; ++i) {
      if (!(routes[i / 8] & (1 << (i % 8)))) continue;
      previous[i] = i;
      queue[last++] = i;
    }

    int target = -1;
    while (first < last) {
      int cellIndex = queue[first++];
      int skillId = def->Skills[cellIndex].SkillId;
      if (skillId >= RAIDS_CLASS_SKILL_VIPER_MAX_RARITY && skillId <= RAIDS_CLASS_SKILL_HOLOSHIELD_MAX_RARITY
          && !(routes[cellIndex / 8] & (1 << (cellIndex % 8)))) {
        target = cellIndex;
        break;
      }

      u16 neighbors[4];
      int count = classesGridGetNeighbors(cellIndex, neighbors);
      for (i = 0; i < count; ++i) {
        int next = neighbors[i];
        if (!def->Skills[next].SkillId || previous[next] != 0xFFFF) continue;
        previous[next] = cellIndex;
        queue[last++] = next;
      }
    }
    if (target < 0) return;

    while (!(routes[target / 8] & (1 << (target % 8)))) {
      routes[target / 8] |= 1 << (target % 8);
      target = previous[target];
    }
  }
}

//--------------------------------------------------------------------------
const struct ClassSkillProfile* classesGetSkillProfile(int classType, int skillId)
{
  if (skillId != RAIDS_CLASS_SKILL_DAMAGE) return &classSkillProfiles[skillId];

  switch (classType) {
    case RAIDS_CLASS_SHARPSHOOTER:
    case RAIDS_CLASS_INFILTRATOR:
      return &halfDamageProfile;
    case RAIDS_CLASS_JUGGERNAUT: return &juggernautDamageProfile;
    case RAIDS_CLASS_FIELD_MEDIC: return &fieldMedicDamageProfile;
    default: return &classSkillProfiles[skillId];
  }
}

//--------------------------------------------------------------------------
u8 classesGetProfileMultiplier(int classType, int skillId, int cellIndex, int onRarityRoute)
{
  if (!skillsIsValid(skillId)) return 0;
  const struct ClassSkillProfile* profile = classesGetSkillProfile(classType, skillId);

  // corners select their dedicated strength regardless of the rarity route
  if (classesGridIsCorner(cellIndex)) return profile->Multipliers[3];

  // speed, nanoleech and jackpot follow the tier rings without the rarity-route discount
  int distance = classesGetCellDistance(cellIndex);
  if (onRarityRoute && skillId != RAIDS_CLASS_SKILL_ALPHA_SPEED
      && skillId != RAIDS_CLASS_SKILL_ALPHA_NANOLEECH && skillId != RAIDS_CLASS_SKILL_ALPHA_JACKPOT) --distance;

  int tier = distance >= profile->MaximumDistance ? 2 : distance >= profile->MiddleDistance ? 1 : 0;
  return profile->Multipliers[tier];
}

//--------------------------------------------------------------------------
void classesApplySkillProfiles(RaidsClassDef_t* definitions)
{
  int i, j;
  for (i = 0; i < RAIDS_MAX_CLASSES; ++i) {
    u8 routes[RAIDS_CLASS_GRID_BYTES];
    classesGridGetRarityRoutes(&definitions[i], routes);
    for (j = 0; j < RAIDS_MAX_CLASS_SKILLS; ++j) {
      RaidsClassSkillDef_t* skill = &definitions[i].Skills[j];
      int onRoute = (routes[j / 8] & (1 << (j % 8))) != 0;
      skill->MultiplierQuarters = classesGetProfileMultiplier(definitions[i].ClassType, skill->SkillId, j, onRoute);
    }
  }
}

//--------------------------------------------------------------------------
// definition validation
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
int classesValidateDefinitions(void)
{
  const RaidsClassDef_t* definitions = classesGetResolvedDefinitions();
  int i, j;
  int hasDefault = 0;
  for (i = 0; i < RAIDS_MAX_CLASSES; ++i) {
    const RaidsClassDef_t* def = &definitions[i];
    if (def->ClassType < 0 || def->ClassType >= RAIDS_MAX_CLASSES) return 0;
    if (!def->Name || !def->Name[0]) return 0;
    if (strlen(def->Name) > 31) return 0;
    for (j = 0; j < RAIDS_CLASS_DISPLAY_TIERS; ++j) {
      char* name = classDisplayNames[i][j];
      if (!name || !name[0] || strlen(name) > 31) return 0;
    }
    if (strcmp(def->Name, classDisplayNames[i][RAIDS_CLASS_DISPLAY_TIERS - 1])) return 0;
    if (def->ClassType != i) return 0;
    if (def->RequiredHeroLevel > LEVELUP_MAX_PLAYER_LEVEL + 1) return 0;
    for (j = 0; j < i; ++j) {
      if (definitions[j].ClassType == def->ClassType || !strcmp(definitions[j].Name, def->Name)) return 0;
    }
    for (j = 0; j < 8; ++j) {
      if (def->WeaponMaxRarities[j] < -1 || def->WeaponMaxRarities[j] >= RAIDS_ITEM_RARITY_COUNT) return 0;
    }
    if (def->ClassType == RAIDS_CLASS_SHARPSHOOTER) {
      if (def->RequiredHeroLevel) return 0;
      hasDefault = 1;
    }

    for (j = 0; j < RAIDS_MAX_CLASS_SKILLS; ++j) {
      const RaidsClassSkillDef_t* skill = &def->Skills[j];
      if (!skill->SkillId) {
        if (skill->MultiplierQuarters) return 0;
        continue;
      }
      if (!skillsIsValid(skill->SkillId) || !skill->MultiplierQuarters || j == RAIDS_CLASS_GRID_CENTER_INDEX) return 0;
      if (skillsIsUnlock(skill->SkillId) && skill->MultiplierQuarters != 4) return 0;
      if (classesGetCellDistance(j) < classesGetSkillProfile(def->ClassType, skill->SkillId)->MinimumDistance) return 0;

      u16 neighbors[4];
      int neighborsCount = classesGridGetNeighbors(j, neighbors);
      int k;
      for (k = 0; k < neighborsCount; ++k) {
        if (def->Skills[neighbors[k]].SkillId == skill->SkillId) return 0;
      }
    }

    // validate the shortest cardinal route to every occupied cell
    u16 distances[RAIDS_MAX_CLASS_SKILLS];
    u16 queue[RAIDS_MAX_CLASS_SKILLS];
    memset(distances, 0xFF, sizeof(distances));
    distances[RAIDS_CLASS_GRID_CENTER_INDEX] = 0;
    int first = 0;
    int last = 0;
    queue[last++] = RAIDS_CLASS_GRID_CENTER_INDEX;
    while (first < last) {
      int cellIndex = queue[first++];
      u16 neighbors[4];
      int neighborsCount = classesGridGetNeighbors(cellIndex, neighbors);
      for (j = 0; j < neighborsCount; ++j) {
        int next = neighbors[j];
        if (!def->Skills[next].SkillId || distances[next] != 0xFFFF) continue;
        distances[next] = distances[cellIndex] + 1;
        queue[last++] = next;
      }
    }
    for (j = 0; j < RAIDS_MAX_CLASS_SKILLS; ++j) {
      if (def->Skills[j].SkillId && distances[j] > RAIDS_CLASS_MAX_LEVEL) return 0;
    }
  }

  return hasDefault;
}

//--------------------------------------------------------------------------
// definition lookup
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
const RaidsClassDef_t* classesGetDefinitionByIdx(int idx)
{
  if (!classesDefinitionsValid) return NULL;
  if (idx < 0 || idx >= RAIDS_MAX_CLASSES) return NULL;
  return &classesGetResolvedDefinitions()[idx];
}

//--------------------------------------------------------------------------
const RaidsClassDef_t* classesGetDefinition(int classType)
{
  if (!classesDefinitionsValid) return NULL;
  const RaidsClassDef_t* definitions = classesGetResolvedDefinitions();
  int i;
  for (i = 0; i < RAIDS_MAX_CLASSES; ++i) {
    if (definitions[i].ClassType == classType) return &definitions[i];
  }
  return NULL;
}

//--------------------------------------------------------------------------
char* classesGetName(int classType, int level)
{
  if (!classesGetDefinition(classType)) return "Unknown";
  if (level < 0 || level > RAIDS_CLASS_MAX_LEVEL) return "Unknown";
  int tier = level > 0 ? (level - 1) / RAIDS_CLASS_LEVELS_PER_TIER : 0;
  return classDisplayNames[classType][tier];
}

//--------------------------------------------------------------------------
// lifecycle
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
void classesInit(void)
{
  classesDefinitionsValid = 0;
  RaidsClassDef_t* definitions = classesGetResolvedDefinitions();
  classesApplySkillProfiles(definitions);
  classesDefinitionsValid = classesValidateDefinitions();
  if (!classesDefinitionsValid) DPRINTF("Invalid class definitions\n");
}
