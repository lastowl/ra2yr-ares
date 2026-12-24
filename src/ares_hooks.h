// SPDX-License-Identifier: BSD-4-Clause
// Ares in the native Yuri's Revenge (ares/README.md): the calls ares/fixups.json puts into the
// decompiled units. Included mid-unit, after the unit's own headers, so the game's classes are known.
// Each call site is behind ares::enabled: with Ares off the game runs its own code, unchanged.
// Ported from Antares (vendor/antares, Ares 3.0p1), Copyright (c) 2008+, All Ares Contributors.
#ifndef ARES_HOOKS_H
#define ARES_HOOKS_H

class BulletClass;
class BulletTypeClass;
class CCINIClass;
class WarheadTypeClass;
class ObjectTypeClass;
class BuildingTypeClass;
class BuildingClass;
class Cell;
template <class T> class DynamicVectorClass;
class Point2D;
class Surface;
class ConvertClass;
class ShapeSet;
class AnimTypeClass;
class HouseClass;
class SuperClass;
class TechnoClass;
class SuperWeaponTypeClass;
class AbstractTypeClass;
class ObjectClass;
class TechnoTypeClass;
struct YRWeaponDataStruct;
struct VoxelDataStruct;
class Coord;
class AnimClass;

class AircraftClass;
class TemporalClass;
class HoverLocomotionClass;
class FacingClass;
class ParticleSystemTypeClass;
class UnitClass;
class InfantryTypeClass;
class WeaponTypeClass;
class EBolt;
class IonBlastClass;
class RadBeam;
class AbstractClass;
class BombClass;
class WaveClass;
class LaserDrawClass;
class InfantryClass;
class ColorScheme;
template <class T> class TypeList;
class FootClass;
class TeamClass;
class AirstrikeClass;
class LaserDrawClass;   // forward (already declared in ares_hooks.h)
class HouseClass;       // forward (already declared in ares_hooks.h)
class BuildingClass;    // forward (already declared in ares_hooks.h)
class BuildingTypeClass; // forward (already declared in ares_hooks.h)
class Coord;            // forward (already declared in ares_hooks.h)
class UnitTypeClass;
class INIClass;
class VoxClass;
class WeaponTypeClass;   // already there; harmless if repeated
class HouseTypeClass;
class ParticleSystemClass;   // ares_bugfix
class TeamTypeClass;         // ares_bugfix
class TEventClass;
class TActionClass;
class TriggerClass;
class CellClass;
struct RocketStruct;
struct IStorage;
class AlphaShapeClass;
class SHPStruct;
class FrameTimerClass;
template <class T> class CDTimerClass;
class FactoryClass;
class LayerClass;            // ares_residual (forward; add if not already there)
class ParticleClass;
class ParticleTypeClass;
class TiberiumClass;
class RGBClass;
class FileClass;
class BuildingLightClass;
class AudioIDXData;
class TerrainClass;
class CampaignClass;
struct AudioFormat;
template<class T> class TRect;
typedef TRect<int> Rect;
class OverlayTypeClass;
namespace ares {
extern bool enabled;

// Armour types and warhead Versus (Antares Enum/ArmorTypes, Ext/WarheadType).
struct Verses {
    double value = 1.0;
    bool force_fire = true;
    bool retaliate = true;
    bool passive_acquire = true;
};
void armor_types_read_ini(CCINIClass &ini);
int armor_types_count();
int armor_from_ini(CCINIClass const &ini, char const *section, char const *entry, int fallback);
char const *armor_name(int armor);
void warhead_read_ini(WarheadTypeClass &warhead, CCINIClass &ini);
void warhead_removed(WarheadTypeClass const *warhead);
Verses const &verses(WarheadTypeClass const *warhead, int armor);
// Weapons and turrets past the game's eighteen (Antares Ext/TechnoType, ares_techtype.cpp).
YRWeaponDataStruct *techno_weapon(TechnoTypeClass const *type, int index, bool elite);
int *techno_turret_index(TechnoTypeClass const *type, int weapon);
VoxelDataStruct &charger_turret(ObjectTypeClass const *type, int index);
VoxelDataStruct &charger_barrel(ObjectTypeClass const *type, int index);
void free_charger_voxels(ObjectTypeClass const *type);
void techno_type_removed(ObjectTypeClass const *type);
void unit_load_turrets(TechnoTypeClass &type, CCINIClass &ini);
#define ARES_CHARGER_TURRET(type, i) (ares::enabled ? ares::charger_turret((type), (i)) : (type)->ChargerTurrets[i])
#define ARES_CHARGER_BARREL(type, i) (ares::enabled ? ares::charger_barrel((type), (i)) : (type)->ChargerBarrels[i])
// Custom building foundations (Antares Ext/BuildingType, ares_foundation.cpp). The type's Size is
// ARES_CUSTOM_FOUNDATION (Antares BuildingTypeExt::CustomFoundation).
// HouseClass::AI_Unit/AI_Infantry/AI_Aircraft's per-type counts (Antares Hooks.100.cpp, the 100 unit bug).
#define ARES_AI_TYPE_LIMIT 4096
#define ARES_CUSTOM_FOUNDATION 0x7F
bool foundation_read(BuildingTypeClass &type);
void foundation_removed(BuildingTypeClass const *type);
int foundation_width(BuildingTypeClass const *type);
int foundation_height(BuildingTypeClass const *type);
Cell const *foundation_outline(BuildingTypeClass const *type);
Cell const *foundation_copy(Cell const *list, int which);
void foundation_bounds(Cell const *list, Cell &start, Cell &end);
DynamicVectorClass<Point2D> const *foundation_radar(BuildingTypeClass const *type, float zoom);
Cell const *covered_cells(Cell const *list, Cell const &at, int height, int *count);
// The type's Ares keys, read at TechnoTypeClass::Read_INI's end (ares_techtype.cpp).
void techno_type_read_ini(TechnoTypeClass const &type, CCINIClass &ini);
// Bounties (Antares Hooks.Bounty.cpp, ares_bounty.cpp).
void bounty_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void bounty_read_rules(CCINIClass &ini);
void bounty_kill(TechnoClass *victim, TechnoClass *killer);
void bounty_type_removed(AbstractTypeClass const *type);
// Chronoshift.Allow (Antares ChronoWarp.cpp, ares_chrono.cpp).
void chrono_read_type(TechnoTypeClass const &type, CCINIClass &ini);
bool chronoshift_allowed(TechnoTypeClass const *type);
void chrono_type_removed(AbstractTypeClass const *type);
// Ares's superweapon types, a first part (Antares Misc/SWTypes, ares_super.cpp).
void super_read_type(SuperWeaponTypeClass &type, CCINIClass &ini);
void super_type_removed(AbstractTypeClass const *type);
bool super_pay(SuperClass &super);
bool super_launch(SuperClass &super, Cell const &cell, bool player);
void super_tick();
void super_clear();
// More warhead keys (ares_warhead.cpp).
void warhead_read_more(WarheadTypeClass &warhead, CCINIClass &ini);
void warhead_more_removed(WarheadTypeClass const *warhead);
void warhead_read_rules(CCINIClass &ini);
bool warhead_can_affect(WarheadTypeClass const *warhead, TechnoClass const *target, HouseClass *source);
bool warhead_prevents_scatter(WarheadTypeClass const *warhead);
bool warhead_bridge_absolute(WarheadTypeClass const *warhead);
AnimTypeClass const *warhead_inf_death_anim(WarheadTypeClass const *warhead);
// Animations' CustomPalette (ares_animpal.cpp).
void anim_type_read_ini(AnimTypeClass &type, CCINIClass &ini);
void anim_type_removed(AnimTypeClass const *type);
ConvertClass *anim_palette(AnimTypeClass const *type);
// Building MuzzleFlash past 10 (ares_buildart.cpp).
void building_art_read(BuildingTypeClass &type);
void building_art_removed(BuildingTypeClass const *type);
Point2D muzzle_flash(BuildingTypeClass const *type, int index);
// VehicleThief.Allowed (ares_chrono.cpp).
void hijack_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void hijack_type_removed(AbstractTypeClass const *type);
bool hijack_allowed(ObjectClass const *object);
// Country load screens (ares_country.cpp).
int vanilla_country(int country);
bool load_screen_file(char *name, int country, char const *res);
Surface *country_flag(int country);
char const *load_screen_palette(int country);
wchar_t const *load_screen_text(int country, int kind);
void country_type_removed(AbstractTypeClass const *type);
void weapon_types_read_list(CCINIClass &ini);
int spread_count(int rings);
void spread_offset(int rings, int index, short &x, short &y);
bool super_available(HouseClass const *house, int index);
void pulse_target(BuildingClass *building);
void pulse_ball(BuildingClass const *building, AnimTypeClass const *&ball, int &delay);
void pulse_done(BuildingClass const *building);
// SuperWeapons= (ares_buildsw.cpp).
void building_supers_read(TechnoTypeClass const &type, CCINIClass &ini);
void building_supers_removed(AbstractTypeClass const *type);
int building_type_super_count(BuildingTypeClass const *type);
bool building_type_has_super(BuildingTypeClass const *type, int index);
bool building_has_super(BuildingClass const *building, int index);
// KillDriver (ares_killdriver.cpp).
void kill_driver_read_warhead(WarheadTypeClass &warhead, CCINIClass &ini);
void kill_driver_warhead_removed(WarheadTypeClass const *warhead);
void protected_driver_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void protected_driver_removed(AbstractTypeClass const *type);
void kill_driver(TechnoClass *target, WarheadTypeClass const *warhead, TechnoClass *source);
// Insignia (ares_insignia.cpp).
void insignia_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void insignia_type_removed(TechnoTypeClass const *type);
void insignia(TechnoClass const *techno, ShapeSet const *&shapes, int &frame);
// EMP warheads (ares_emp.cpp).
void emp_read_warhead(WarheadTypeClass &warhead, CCINIClass &ini);
void emp_warhead_removed(WarheadTypeClass const *warhead);
void emp_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void emp_type_removed(TechnoTypeClass const *type);
void emp_detonate(WarheadTypeClass const *warhead, Coord const &coord, TechnoClass *firer);
// After a saved game is loaded (ares_load.cpp).
void after_load();
// Ares's per-object and per-house state in the save's "ARES" stream (ares_save.cpp): written by Save_Game
// before its Commit, read by Load_Game after after_load() (a save without the stream keeps after_load's state).
void save_state(IStorage *storage);
void load_state(IStorage *storage);
// PCX cameos (Antares Misc/Cameos.cpp, ares_cameo.cpp).
Surface *techno_cameo_pcx(TechnoTypeClass const *type);
Surface *super_cameo_pcx(SuperWeaponTypeClass const *type);
void cameo_removed(AbstractTypeClass const *type);
ConvertClass *techno_cameo_palette(TechnoTypeClass const *type);   // CameoPalette=
ConvertClass *super_cameo_palette(SuperWeaponTypeClass const *type); // SidebarPalette=
void cameo_read_super(SuperWeaponTypeClass const &type, CCINIClass &ini);
void draw_cameo_pcx(Surface &to, Surface &from, int x, int y);
// What the warhead does to the armour: Ares's Versus with Ares on, else the game's Verses.
#define ARES_MODIFIER(warhead, armor) \
    (ares::enabled ? ares::verses((warhead), (int)(armor)).value : (warhead)->Modifier[armor])

// Bullet types (Antares Ext/BulletType): the extra INI keys, read after the type's own.
void bullet_type_read_ini(BulletTypeClass &type, CCINIClass &ini);
void bullet_type_removed(BulletTypeClass const *type);
// TechnoClass::Fire_At: BallisticScatter.Min/Max (Antares 0x6FE709, 0x6FE7FE). flak: FlakScatter
// and not Inviso (the first case; default 0..BallisticScatter), else BallisticScatter/2..BallisticScatter.
int ballistic_scatter(BulletTypeClass const *type, bool flak);
// BulletClass::Shape_Number: AnimLength (Antares 0x468000).
int bullet_shape_number(BulletClass const &bullet);
// BulletClass::Unlimbo: Parachuted (Antares 0x46867F).
bool bullet_unlimbo(BulletClass &bullet, Coord const &coord);
// ares_prereq.cpp: [GenericPrerequisites] (codes -7 and below in a Prerequisite= list).
int generic_prereq_code(CCINIClass const & ini, char const * name);
bool house_owns_generic(HouseClass const * house, int code);
char const * generic_prereq_name(int code);
void generic_prereqs_after_load(CCINIClass &ini);   // Load_Game: the group codes the saved lists use
bool list_has_generic(int code, DynamicVectorClass<BuildingTypeClass const *> & owned, int count);
// ares_side.cpp: [<Side>] Sidebar.MixFileIndex (Prep_For_Side: -2 the game's pick) and Sidebar.YuriFileNames (-1 the game's test).
int side_sidebar_disk(int side);
int side_yuri_files(int side);
// ares_attach.cpp: AttachEffect.* on warheads and techno types.
void attach_read_warhead(WarheadTypeClass &warhead, CCINIClass &ini);
void attach_warhead_removed(WarheadTypeClass const *warhead);
void attach_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void attach_type_removed(AbstractTypeClass const *type);
void attach_detonate(WarheadTypeClass const *warhead, Coord const &coord, HouseClass *invoker);
void attach_update(TechnoClass *techno);
void attach_limbo(TechnoClass *techno);
void attach_anim_gone(TechnoClass *techno, AnimClass const *anim);
double attach_rof(TechnoClass const *techno);
void attach_techno_removed(TechnoClass *techno);
void attach_after_load();
CCINIClass *mode_rules_ini();   // ares_load.cpp: the game mode's INI over the rules, or NULL
// ares_curtain.cpp: IronCurtain.Modifier / ForceShield.Modifier, and warheads' IronCurtain.Duration.
void curtain_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void curtain_type_removed(AbstractTypeClass const *type);
void curtain_read_warhead(WarheadTypeClass &warhead, CCINIClass &ini);
void curtain_warhead_removed(WarheadTypeClass const *warhead);
int curtain_duration(TechnoClass const *techno, int duration, bool force_shield);
void curtain_detonate(WarheadTypeClass const *warhead, Coord const &coord, HouseClass *house, int damage);
// ares_buildtime.cpp: BuildTime.MultipleFactory.
void build_time_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void build_time_type_removed(AbstractTypeClass const *type);
float build_multiple_factory(TechnoTypeClass const *type, float fallback);
int build_speed(TechnoTypeClass const *type);
bool build_wall_slowed(TechnoTypeClass const *type);
int build_time(TechnoClass const *techno);
float build_cost_mult(TechnoTypeClass const *type, float mult);
// ares_occupants.cpp: UC.PassThrough / UC.DamageMultiplier.
void occupants_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void occupants_type_removed(AbstractTypeClass const *type);
bool occupants_detonate(BulletClass *bullet, TechnoClass *payback);
// ares_bullet.cpp: SubjectToTrenches.
bool bullet_subject_to_trenches(BulletTypeClass const *type);
// ares_promote.cpp: Promote.VeteranSound / EliteSound, EVA.VeteranPromoted / ElitePromoted.
void promote_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void promote_type_removed(AbstractTypeClass const *type);
int promote_sound(TechnoTypeClass const *type, bool elite, int fallback);
char const *promote_eva(TechnoTypeClass const *type, bool elite);
// ares_supermsg.cpp: superweapons' EVA.* and Message.*.
void supermsg_read_type(SuperWeaponTypeClass &type, CCINIClass &ini, bool ares_type);
void supermsg_type_removed(AbstractTypeClass const *type);
bool super_ready_eva(SuperWeaponTypeClass const *type);
void super_launch_messages(SuperClass const &super, bool player);
void super_activated_eva(SuperWeaponTypeClass const *type, char const *line);
bool super_detected(BuildingClass const *building);
// ares_lostmsg.cpp: EVA.Lost, Message.Lost / Message.Capture, LostEvaEvent.
void lost_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void lost_type_removed(AbstractTypeClass const *type);
char const *unit_lost_eva(TechnoTypeClass const *type);
void tech_lost(TechnoTypeClass const *type);
void tech_captured(TechnoTypeClass const *type);
// ares_spy.cpp: SpyEffect.* on building types, Prerequisite.StolenTechs, the houses' stolen tech.
void spy_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void spy_type_removed(AbstractTypeClass const *type);
void spy_house_removed(HouseClass const *house);
void spy_clear();
bool spy_stolen_tech_met(HouseClass const *house, TechnoTypeClass const *type);
bool spy_infiltrate(BuildingClass *building, HouseClass *enterer);
bool spy_update_radar(BuildingClass *building);
void spy_veterancy(TechnoClass *techno, int kind);
bool spy_cameo_elite(TechnoTypeClass const *type);
void spy_read_country(HouseTypeClass const &country, CCINIClass &ini);
void spy_country_removed(HouseTypeClass const *country);
// ares_degrade.cpp: Degrades=, Degrade.*, Message.SilosNeeded.
void degrade_read_rules(CCINIClass &ini);
void degrade_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void degrade_type_removed(AbstractTypeClass const *type);
void degrade_read_country(HouseTypeClass const &country, CCINIClass &ini);
void degrade_country_removed(HouseTypeClass const *country);
void degrade_read_house(HouseClass *house, CCINIClass &ini, char const *section);
void degrade_house_removed(HouseClass const *house);
void degrade_clear();
void house_degrade(HouseClass *house, CDTimerClass<FrameTimerClass> &timer);
void house_silos_needed(HouseClass *house);
// decls.h: append inside namespace ares in ares/src/ares_hooks.h (and add the forward declarations
// `class AircraftClass; class UnitClass; class InfantryTypeClass;` at the top, next to the others).
// Only for the syntax check: the real file is ares_hooks.h.
// ares_smoke.cpp: Smoke.Anim / Smoke.ChanceRed / Smoke.ChanceDead on aircraft.
void smoke_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void smoke_type_removed(AbstractTypeClass const *type);
AnimTypeClass *aircraft_damage_smoke(AircraftClass const *aircraft);
// ares_survivor.cpp: Survivor.Side<n>, Survivor.[Rookie|Veteran|Elite]PilotChance / PassengerChance.
void survivor_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void survivor_type_removed(AbstractTypeClass const *type);
int survivor_crew_count(TechnoClass const *techno);   // TechnoClass::How_Many_Survivors: Survivor.Pilots
InfantryTypeClass const *survivor_pilot(TechnoClass const *techno, InfantryTypeClass const *fallback);
void unit_survivors(UnitClass *unit, TechnoClass *killer, bool select, bool ignore_defenses);
// ---- PART 1: add with the other forward declarations at the top of ares_hooks.h (OUTSIDE namespace ares).
// WeaponTypeClass may already have been added by another group; skip any duplicate line.
// ---- PART 2: append inside namespace ares.
// ares_visual.cpp: Parachute.Anim, HealthBar.Hide (types); Beam.Color/Duration/Amplitude and
// Bolt.Color1-3/Disable1-3 (weapons); Ripple.Radius (warheads).
void visual_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void visual_type_removed(AbstractTypeClass const *type);
AnimTypeClass const *parachute_anim(ObjectClass const *object, AnimTypeClass const *fallback);
bool health_bar_hidden(TechnoClass const *techno);
void visual_read_weapon(WeaponTypeClass &weapon, CCINIClass &ini);
void visual_weapon_removed(WeaponTypeClass const *weapon);
void weapon_rad_beam(WeaponTypeClass const *weapon, RadBeam *beam);
void ebolt_created(EBolt *bolt, WeaponTypeClass const *weapon);
bool ebolt_fire_particles(EBolt const *bolt, Coord const &end);
void ebolt_removed(EBolt const *bolt);
bool ebolt_draw_arcs(EBolt const *bolt, Coord const *starts, Coord const *ends, int color, int start_depth, int end_depth);
void visual_read_warhead(WarheadTypeClass &warhead, CCINIClass &ini);
void visual_warhead_removed(WarheadTypeClass const *warhead);
void ripple_detonate(WarheadTypeClass const *warhead, Coord const &coord);
int ion_blast_lifetime(IonBlastClass const *blast);
void ion_blast_removed(IonBlastClass const *blast);
// ares_convert.cpp: Convert.Deploy / Convert.Water / Convert.Land (Antares TechnoExt::UpdateType).
void convert_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void convert_type_removed(AbstractTypeClass const *type);
bool convert_techno(TechnoClass *techno, TechnoTypeClass const *to);
bool convert_to_named(TechnoClass *techno, char const *name, char const *key);
void promote_extra(TechnoClass *techno);
// ares_carryall.cpp
void carryall_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void carryall_type_removed(AbstractTypeClass const *type);
bool carryall_can_lift(TechnoClass const *carryall, ObjectClass const *object);
bool buildings_negative_met(HouseClass const *house, TechnoTypeClass const *type);
// ares_rulesmisc.cpp
void rulesmisc_read_rules(CCINIClass &ini);
bool debug_keys_enabled();
// ares_togglepower.cpp: [General] TogglePowerAllowed=/TogglePowerDelay=, [IQ] TogglePower=, the TogglePower command.
void togglepower_read_rules(CCINIClass &ini);
bool togglepower_allowed();
void togglepower_register_commands();
void togglepower_update(HouseClass *house);
bool auto_repel(TechnoClass const *techno, TechnoClass const *target);
// ares_swai.cpp: EVA.SelectTarget, SW.AlwaysGranted, SW.AnimationVisibility, Money.Drain*.
void super_select_target_eva(SuperClass *super);
bool super_always_granted(SuperWeaponTypeClass const *type);
bool super_anim_visible(SuperWeaponTypeClass const *type, HouseClass const *firer);
bool super_drain_money(SuperClass *super, int time_left);
int super_anim_height(SuperWeaponTypeClass const *type);
// ares_chronosphere.cpp: Chronosphere.KillOrganic / KillTeleporters / AffectsIronCurtain / BlastSrc / BlastDest.
bool chrono_kill_organic(SuperClass const &warp, TechnoClass const *techno);
bool chrono_moves_curtained(SuperClass const &warp);
void chrono_blasts(SuperClass const &warp, Coord const &from, Coord const &to);
SuperClass *chrono_last_sphere(HouseClass const *house);
WeaponTypeClass const *temporal_weapon(TechnoClass *owner, AbstractClass *target);   // ares_weapons.cpp
bool temporal_abduct(TechnoClass *owner, TechnoClass *target);   // ares_abduct.cpp: Abductor.Temporal
void convert_deploy(TechnoClass *unit);
void convert_amphibious(TechnoClass *techno);
// ares_attach.cpp: the old type's own effect goes when a techno changes type (dispatch.txt).
void attach_type_changed(TechnoClass *techno, TechnoTypeClass const *from);
// ares_unitbeh.cpp: Gattling.Cycle, Cloakable.Stages.
void unitbeh_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void unitbeh_type_removed(AbstractTypeClass const *type);
bool gattling_cycle(TechnoClass *techno);
int cloak_stages(TechnoClass const *techno);
// ares_hunter.cpp: HunterSeeker.Ignore and the Type=HunterSeeker superweapon.
void hunter_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void hunter_type_removed(AbstractTypeClass const *type);
void hunter_read_super(SuperWeaponTypeClass &type, CCINIClass &ini);
void hunter_super_removed(AbstractTypeClass const *type);
bool hunter_launch(SuperWeaponTypeClass const *type, HouseClass *house);
void hunter_techno_removed(TechnoClass const *techno);
void hunter_after_load();
void hunter_acquire(TechnoClass *seeker);
// ares_cursor.cpp: [MouseCursors] and the Cursor.* keys of techno, building, weapon and superweapon types.
void cursor_read_rules(CCINIClass &ini);
void const *mouse_control(int mouse, void const *game_table);
void cursor_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void cursor_type_removed(AbstractTypeClass const *type);
void cursor_read_weapon(WeaponTypeClass &weapon, CCINIClass &ini);
void cursor_weapon_removed(WeaponTypeClass const *weapon);
void cursor_read_super(SuperWeaponTypeClass &type, CCINIClass &ini);
void cursor_super_removed(AbstractTypeClass const *type);
bool super_fire_allowed(SuperWeaponTypeClass const *type, Cell const &cell);
void cursor_clear_actions();
void cursor_techno_object(TechnoClass const *techno, ObjectClass const *object);
void cursor_techno_cell(TechnoClass const *techno);
int cursor_for_action(int action, bool shadow, AbstractClass *target, int super);
// decls.h: append inside namespace ares in ares/src/ares_hooks.h (no new forward declarations needed:
// HouseClass, SuperClass, SuperWeaponTypeClass, TechnoClass, TechnoTypeClass, AbstractTypeClass, CCINIClass,
// Cell are already declared there).
// ares_swai.cpp: SW.AITargeting and the superweapon keys every type shares.
void super_ai_read_type(SuperWeaponTypeClass &type, CCINIClass &ini);
void super_ai_type_removed(AbstractTypeClass const *type);
void super_ai_read_techno(TechnoTypeClass const &type, CCINIClass &ini);
void super_ai_techno_removed(AbstractTypeClass const *type);
void super_ai_house_removed(HouseClass const *house);
void super_ai_clear();
void super_ai_fire(HouseClass *house);
bool super_team_iron_curtain(HouseClass *owner, int group, Cell const &cell);
bool super_can_fire_at(SuperWeaponTypeClass const *type, HouseClass *house, Cell const &cell);
int super_cameo_click(SuperClass *super);
bool super_cameo_darken(SuperClass *super);
bool super_special_place(HouseClass *house, int index);
bool super_show_cameo(SuperWeaponTypeClass const *type);
double super_charge_to_drain(SuperWeaponTypeClass const *type);
void super_granted(SuperClass &super);
bool super_set_on_hold(SuperClass &super, bool on);
void super_count_shot(SuperClass const &super);
bool super_can_shoot(HouseClass const *house, SuperWeaponTypeClass const *type);
bool super_name_readiness(SuperClass const &super, wchar_t const *&text);
void super_launch_effects(SuperClass const &super, Cell const &cell);
bool super_print_abort(SuperClass const &super);
void super_print_activate(SuperWeaponTypeClass const *type, HouseClass const *firer);
int super_activation_sound(SuperWeaponTypeClass const *type, int fallback);
bool super_range(SuperWeaponTypeClass const *type, float &width, int &height);
bool super_techno_affected(SuperWeaponTypeClass const *type, HouseClass const *firer, TechnoClass const *techno);
void super_delivered(SuperWeaponTypeClass const *type, HouseClass const *firer, Cell const &cell);
// SuperClass's charge-drain ratio: SW.ChargeToDrainRatio, else [General] ChargeToDrainRatio.
// ares_swtypes.cpp: per-type superweapon behaviour (ParaDrop, SpyPlane, Nuke, LightningStorm, PsychicDominator,
// ForceShield's Protect.*, DropPod, Battery, Deliver.Owner, Light.*).
// Forward declarations needed (add next to the others at the top if missing): class BulletClass; class Coord;
// class WeaponTypeClass; class Cell; class BuildingClass; class HouseClass; class SuperClass;
// class SuperWeaponTypeClass; class TechnoTypeClass; class AbstractTypeClass; class AnimTypeClass;
// class CCINIClass; class WarheadTypeClass;   (all already forward-declared in ares_hooks.h today)
void swtypes_read_super(SuperWeaponTypeClass &type, CCINIClass &ini);
bool swtypes_mutate(SuperClass *super, Cell const &cell, Coord const &coord);   // SuperClass::Place: the genetic mutator
void swtypes_super_removed(AbstractTypeClass const *type);
void swtypes_read_techno(TechnoTypeClass const &type, CCINIClass &ini);
void swtypes_techno_removed(AbstractTypeClass const *type);
void swtypes_read_rules(CCINIClass &ini);
void swtypes_clear();
bool swtypes_paradrop(SuperClass &super, Cell const &cell);
bool swtypes_spyplane(SuperClass &super, Cell const &cell);
bool swtypes_nuke_launch(SuperClass &super, Cell const &cell);
char const *swtypes_nuke_psiwarn(int index);
AnimTypeClass const *swtypes_nuke_takeoff(BuildingClass const *silo, BulletClass const *bullet);
WeaponTypeClass *swtypes_nuke_payload(BulletClass const *carrier, int &damage, WarheadTypeClass const *&warhead);
void swtypes_nuke_propagate(BulletClass const *carrier, BulletClass const *payload);
void swtypes_nuke_flash(BulletClass const *bullet);
bool swtypes_storm_launch(SuperClass &super, Cell const &cell);
bool swtypes_storm_begin(int duration, int deferment, Cell cell, HouseClass *owner);
bool swtypes_storm_update();
bool swtypes_storm_cloud(Cell const &cell);
bool swtypes_storm_strike(Coord const &at);
void swtypes_storm_end();
bool swtypes_dominator_launch(SuperClass &super, Cell const &cell);
int swtypes_dominator_percentage(int rules);
bool swtypes_dominator_fire();
void swtypes_dominator_end();
int swtypes_protect_duration(SuperWeaponTypeClass const *type);
int swtypes_protect_fade(SuperWeaponTypeClass const *type);
int swtypes_protect_outage(SuperWeaponTypeClass const *type);
bool swtypes_effect(SuperWeaponTypeClass const *type, HouseClass *house, Cell const &cell);
bool swtypes_battery_overpowered(BuildingClass const *building);
bool swtypes_battery_keeps_online(BuildingClass const *building);
int swtypes_battery_power(HouseClass const *house);
void swtypes_battery_off(SuperClass &super);
HouseClass *swtypes_deliver_owner(SuperWeaponTypeClass const *type, HouseClass *house);
void swtypes_droppod_trailer(Coord const &coord);
bool swtypes_light_update();
// ---- PART 1: add with the other forward declarations at the top of ares_hooks.h (OUTSIDE namespace ares).
// Skip any line already there.
// ---- PART 2: append inside namespace ares.
// ares_weapons.cpp: weapon keys (IsDetachedRailgun, LaserThickness, ApplyDamage, ProjectileRange,
// IvanBomb.*, Wave.*), warhead keys (Malicious, DamageAirThreshold, EffectsRequire*, PreImpactAnim,
// DieSound.Override, UnitLost.Suppress, CellSpread.MaxAffect, AllowZeroDamage, RelativeDamage*,
// MindControl.Permanent, Temporal.HealthFactor), MakeInfantryOwner, IronCurtainFlash, BerserkROFMultiplier.
void weapons_read_weapon(WeaponTypeClass &weapon, CCINIClass &ini);
void weapons_weapon_removed(WeaponTypeClass const *weapon);
void weapons_read_warhead(WarheadTypeClass &warhead, CCINIClass &ini);
void weapons_warhead_removed(WarheadTypeClass const *warhead);
void weapons_read_anim(AnimTypeClass &type, CCINIClass &ini);
void weapons_anim_removed(AnimTypeClass const *type);
void weapons_read_rules(CCINIClass &ini);
bool weapon_detached_railgun(WeaponTypeClass const *weapon);
void laser_created(LaserDrawClass *laser, WeaponTypeClass const *weapon);
void laser_fire(TechnoClass *techno, AbstractClass *target, int which, WeaponTypeClass *weapon);
bool weapon_apply_damage(WeaponTypeClass const *weapon);
int weapon_projectile_range(WeaponTypeClass const *weapon);
void bullet_ranged_move(BulletClass *bullet, Coord const &to, bool &forced);
int berserk_rearm(int delay);
void wave_created(WaveClass *wave, WeaponTypeClass const *weapon, TechnoClass const *firer = nullptr);
void wave_removed(WaveClass const *wave);
void wave_ambient_damage(WeaponTypeClass const *weapon);   // WaveClass::AI: logs AmbientDamage once
// Update_Wave passes the wave's Target and Type (private to WaveClass).
bool wave_reversed(WaveClass const *wave, TechnoClass const *target, int type);
void wave_begin_draw(WaveClass const *wave);
bool wave_tint(unsigned short source, int intensity, unsigned short *dest);
void bomb_plant_bullet(BulletClass *bullet, TechnoClass *payback);
void bomb_removed(BombClass const *bomb);
bool bomb_frame(BombClass const *bomb, int &frame);
ShapeSet const *bomb_image(BombClass const *bomb);
int bomb_damage(BombClass const *bomb);
WarheadTypeClass const *bomb_warhead(BombClass const *bomb);
bool bomb_kills_bridges(BombClass const *bomb);
bool bomb_detachable(BombClass const *bomb);
bool bomb_can_detonate(BombClass const *bomb, bool death);
void bomb_sold(BombClass *bomb);
bool warhead_malicious(WarheadTypeClass const *warhead);
void building_attacked(BuildingClass *building, WarheadTypeClass const *warhead);
bool attack_malicious();
bool warhead_allow_zero_damage(WarheadTypeClass const *warhead);
bool warhead_damages_air(WarheadTypeClass const *warhead, int height_above_ground);
int cell_spread_max_affect(WarheadTypeClass const *warhead);
AnimTypeClass *bullet_pre_impact(WarheadTypeClass const *warhead);
bool warhead_effects_apply(TechnoClass const *techno, WarheadTypeClass const *warhead, bool damaging, int damage, bool forced, bool unaffected);
void warhead_unit_lost(TechnoClass const *techno, WarheadTypeClass const *warhead);
void temporal_unit_lost(TechnoClass *owner, TechnoClass *target);
bool unit_lost_suppressed(TechnoClass const *techno);
bool warhead_die_sound(WarheadTypeClass const *warhead, Coord const &coord);
bool warhead_voice_die(WarheadTypeClass const *warhead, Coord const &coord);
bool warhead_culls(WarheadTypeClass const *warhead, TechnoClass const *attacker, ObjectClass const *victim);
void warhead_relative_damage(WarheadTypeClass const *warhead, ObjectClass *victim, int &damage);
bool warhead_perma_mc(WarheadTypeClass const *warhead, HouseClass *owner, AbstractClass *target);
int temporal_warp(TechnoClass *owner, TechnoClass *target);
bool iron_curtain_flash(WarheadTypeClass const *warhead);
void anim_make_infantry_owner(AnimClass *anim, HouseClass *invoker, HouseClass *victim, HouseClass *killer);
// ---- ui group: append inside namespace ares in ares/src/ares_hooks.h ----
// File-scope forward declarations to add before namespace ares (if missing): `class ColorScheme;`, `template <class T> class TypeList;`
// ares_ui.cpp: UIMD.INI [Colors] player colour list (Count, Slot<n>.ColorScheme/DisplayColor/Tooltip).
int color_count();
void colors_reset();
int color_scheme_index(int idx);
wchar_t const *color_tooltip(int idx);
int color_of_combo(int id);
bool color_taken(int idx);
void fill_color_combo(void *dialog, int id);
void select_color(void *dialog, int id, int wanted);
void color_changed(void *dialog, int id);
// ares_sideui.cpp: [<Side>] MessageTextColor, ToolTipColor, LoadingTheme, score screen files and music,
// SurvivorDivisor, DefaultDisguise, Crew, AI.BaseDefenses, AI.BaseDefenseCounts.
void sideui_reset();
int side_message_scheme(int side);
bool side_tooltip_color(int side, unsigned char *rgb);
char const *side_score_file(int side, int kind);
char const *side_score_bar(int side, int index);
char const *side_mp_score_theme(int side, bool lost);
char const *mp_score_theme();
char const *side_sp_score_theme(int side, bool over_par);
char const *side_loading_theme(int side);
int side_survivor_divisor(int side);
InfantryTypeClass const *side_crew(int side);
InfantryTypeClass const *side_disguise(int side);
TypeList<BuildingTypeClass const *> *side_base_defenses(int side);
int side_base_defense_count(int side, int difficulty, int fallback);
// ares_countryui.cpp: [Country] LoadScreenText.Color, File.Taunt, MenuText.Status, ListIndex,
// AI.PowerPlants, LoadingTheme; MISSIONMD.INI LoadScreenText.Color.
void countryui_type_removed(AbstractTypeClass const *type);
void countryui_reset();
void load_text_country(int country);
void load_text_campaign(CCINIClass const &ini, char const *scenario);
ColorScheme *load_text_scheme();
bool taunt_file(char *out, int size, int country, int number);
wchar_t const *country_status_text(int country);
void fill_country_combo(void *combo);
BuildingTypeClass const *country_power_plant(HouseClass *house, BuildingTypeClass const *choice);
void loading_theme_scenario(CCINIClass const &ini);
char const *loading_theme();
// ---- PART 1: forward declarations, at the top of ares_hooks.h OUTSIDE namespace ares (skip any already there):
// class FootClass; class TeamClass; class HouseClass; class TechnoClass; class ObjectClass;
// ---- PART 2: append inside namespace ares.
// ares_technobeh.cpp: KeepAlive, GroupAs, TurretROT, DecloakSound, NoManualFire, ReloadAmount/NoAmmoWeapon,
// CanPassiveAquire.*, CivilianEnemy, OmniCrusher.Aggressive, AirRate, CrashSpin, NoSelfGuardArea, EnemyUIName,
// FakeOf, IsCow, IsDesolator, RadialIndicatorRadius, FallRate.*, VeteranFlashTimer, EnemyInsignia.
void technobeh_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void technobeh_type_removed(AbstractTypeClass const *type);
void technobeh_read_rules(CCINIClass &ini);
bool keep_alive_defeated(HouseClass *house);
char const *group_id(ObjectTypeClass const *type);
bool group_matches(TechnoClass const *techno, char const *name);
void group_collect(DynamicVectorClass<char const *> *list);
int turret_rot(TechnoTypeClass const *type);
void carryall_dropped(FootClass *cargo);
int decloak_sound(TechnoClass const *techno);
bool no_manual_fire(TechnoClass const *techno);
void reload_amount(TechnoClass *techno);
int no_ammo_weapon(TechnoClass const *techno);
bool civilian_enemy(TechnoTypeClass const *type);
bool passive_acquire_blocked(FootClass const *foot);
bool omni_crusher_aggressive(TechnoTypeClass const *type);
int air_rate_step(FootClass const *foot);
bool crash_spin(FootClass const *foot);
bool no_self_guard_area(TechnoClass const *techno);
wchar_t const *enemy_ui_name(BuildingClass const *building);
ObjectTypeClass const *fake_of(ObjectTypeClass const *type);
bool is_cow(TechnoClass const *techno);
bool is_desolator(TechnoClass const *techno);
bool radial_indicator_radius(TechnoTypeClass const *type, int &radius);
void draw_radial(ObjectClass *object);
void fall_rate(ObjectClass *object);
void veteran_flash(TechnoClass *techno);
bool insignia_visible(TechnoClass const *techno);
// ares_buildbeh.cpp: building keys (SlamSound, Gate sounds, MassSelectable, EngineerRepairable, AIBaseNormal,
// AIInnerBase, AIBuildCounts, SellTime) and [General] TeamRetaliate, AIFriendlyDistance, RandomCrateMoney,
// RepairStopOnInsufficientFunds.
void buildbeh_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void buildbeh_type_removed(AbstractTypeClass const *type);
void buildbeh_read_rules(CCINIClass &ini);
bool mass_selectable(BuildingTypeClass const *type);
bool engineer_repairable(BuildingTypeClass const *type);
int slam_sound(TechnoClass const *building, int fallback);
int gate_sound(BuildingClass const *building, bool up, int fallback);
bool overlay_is_wall(int overlay);
bool gate_on_wall(int overlay, int data, BuildingTypeClass const *what);
bool ai_base_normal(BuildingClass const *building);
bool ai_inner_base(BuildingTypeClass const *type);
void ai_build_counts(HouseClass *house, DynamicVectorClass<BuildingTypeClass const *> &list);
int sell_rate(BuildingClass const *building, int rate);
void team_retaliate(TeamClass *team, TechnoClass *attacker);
int ai_friendly_distance(int argument);
int random_crate_money();
bool repair_continues(HouseClass const *house);
// decls.h: append inside namespace ares in ares/src/ares_hooks.h. Forward declarations (OUTSIDE namespace
// ares, at the top next to the others; skip any already there):
//   class InfantryClass;
// The block below is only for the syntax check; the real file is ares_hooks.h.
// ares_capture.cpp: CanBeReversed/ReversedAs/ReverseEngineersVictims, Passengers.*, NoManualEnter/Unload,
// PassengerTurret, Experience.PromotePassengers, Chronoshift.Crushable, Cloneable, Academy.*,
// [General] EngineerAlwaysCaptureTech/EngineerDamage, CanDrive and VehicleThief.* (read here).
void capture_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void capture_type_removed(AbstractTypeClass const *type);
void capture_read_rules(CCINIClass &ini);
void capture_after_load();
bool reverse_engineered(HouseClass const *house, TechnoTypeClass const *type);
void reverse_grinded(BuildingClass *grinder, TechnoClass *victim);
void reverse_undo(HouseClass *house);
void reverse_house_removed(HouseClass const *house);
bool passenger_allowed(TechnoTypeClass const *transport, TechnoTypeClass const *passenger);
bool passengers_by_size(TechnoTypeClass const *type);
bool no_manual_enter(TechnoTypeClass const *type);
bool no_manual_unload(TechnoTypeClass const *type);
void passenger_turret(TechnoClass *techno);
bool passenger_experience(TechnoClass *victim, TechnoClass *killer, int points);
bool chrono_crushable(ObjectClass const *object);
bool cloneable(TechnoTypeClass const *type);
void academy_apply(TechnoClass *techno, int kind);
int engineer_action(BuildingClass const *building);
bool engineer_damage(InfantryClass *engineer, BuildingClass *building);
bool can_drive(TechnoTypeClass const *type);
int hijacker_enter_sound(TechnoTypeClass const *type);
int hijacker_kill_pilots(TechnoTypeClass const *type);
bool hijacker_breaks_mind_control(TechnoTypeClass const *type);
bool hijacker_one_time(TechnoTypeClass const *type);
// ares_abduct.cpp: Abductor.* weapons, ImmuneToAbduction, the thieves' and drivers' hijack.
void abduct_read_weapon(WeaponTypeClass &weapon, CCINIClass &ini);
void abduct_weapon_removed(WeaponTypeClass const *weapon);
void abduct_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void abduct_type_removed(AbstractTypeClass const *type);
bool abduct_detonate(BulletClass *bullet, Coord const &coord, TechnoClass *attacker);
int hijack_action(InfantryClass const *thief, TechnoClass const *target);
bool hijack_perform(InfantryClass *thief, TechnoClass *target);
// ---- PART 1: forward declaration, at the top of ares_hooks.h OUTSIDE namespace ares (with the others):
// ---- PART 2: append inside namespace ares (before its closing "}").
// ares_techno2.cpp: InitialPayload.Types/Nums, Experience.SpawnOwnerModifier / MindControlSelfModifier /
// FromAirstrike (and the rest of Ares's kill-experience rule), SelfHealing.Rate, Drain.Local/Amount,
// VoiceAirstrikeAttack.
void techno2_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void techno2_type_removed(AbstractTypeClass const *type);
void payload_create(TechnoClass *techno);
void payload_techno_removed(TechnoClass const *techno);
void payload_after_load();
bool kill_experience(TechnoClass *victim, TechnoClass *killer, int points);
int self_heal_frames(TechnoClass const *techno);
void self_heal_combat(TechnoClass *techno);
int self_heal_amount(TechnoClass const *techno);
int self_heal_step(TechnoClass const *techno);
bool drain_local(HouseClass *house, BuildingClass *building);
int airstrike_attack_voice(AirstrikeClass const *strike);
// Prism forwarding (ares_prism.cpp): [BuildingType] PrismForwarding and PrismForwarding.*.
void prism_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void prism_type_removed(AbstractTypeClass const *type);
bool prism_can_attack(BuildingTypeClass const *type);
void prism_mission_attack(BuildingClass *building);
bool prism_busy_charging(BuildingClass const *building);
void prism_delayed_fire(BuildingClass *building);
void prism_fire_laser(BuildingClass *building, Coord const &target);
void prism_laser_intensity(BuildingClass const *building, LaserDrawClass *laser);
void prism_remove(BuildingClass *building, bool cease);
void prism_captured(BuildingClass *building, HouseClass *new_owner);
void prism_building_removed(BuildingClass *building);
void prism_clear();
// decls.h: append inside namespace ares in ares/src/ares_hooks.h. No new forward declarations are needed
// (ObjectTypeClass, TechnoTypeClass, TechnoClass, UnitClass, BuildingClass, HouseClass, AbstractTypeClass,
// CCINIClass are already declared at the top of ares_hooks.h). UnitTypeClass is new: add `class UnitTypeClass;`
// next to the others, OUTSIDE namespace ares.
// The block below is only for the syntax check; the real file is ares_hooks.h.
// ares_technoart.cpp: WaterImage, AlternateTheaterArt, Spotlight.StartHeight/Distance, RadarJamRadius,
// PoweredBy, FactoryOwners (+ FactoryOwners.Forbidden / FactoryOwners.HasAllPlans).
void technoart_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void technoart_type_removed(AbstractTypeClass const *type);
void technoart_after_load();
void theater_art_read(ObjectTypeClass const &type, CCINIClass &ini);
bool theater_art_fetch(ObjectTypeClass &type);
UnitTypeClass *water_image(UnitClass const *unit);
bool technoart_operated(TechnoClass const *techno);       // ares_technoart.cpp: Operator= (#342)
void spotlight_put(TechnoClass *techno);                  // ares_technoart.cpp: HasSpotlight on non-buildings
void spotlight_gone(BuildingLightClass const *light);
bool spotlight_follow(TechnoClass const *owner, Coord &at);
unsigned spotlight_flags(TechnoClass const *owner);
int spotlight_height(TechnoClass const *owner, int vanilla);
void technoart_init(TechnoClass *techno);
void technoart_update(TechnoClass *techno);
void technoart_limbo(TechnoClass *techno);
void technoart_captured(TechnoClass *techno);
void technoart_techno_removed(TechnoClass const *techno);
void factory_owner_transfer(TechnoClass const *from, TechnoClass *to);
bool factory_owners_met(HouseClass const *house, TechnoTypeClass const *type);
bool radar_jammed(BuildingClass const *building);
bool spysat_jammed(BuildingClass const *building);
// ---- missile group: forward declarations, OUTSIDE namespace ares (next to the others at the top of
// ares/src/ares_hooks.h) ----
// ---- missile group: append inside namespace ares in ares/src/ares_hooks.h ----
// ares_missile.cpp: [AircraftType] Missile.Custom and Missile.* (Antares Misc/CustomMissile.cpp).
void missile_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void missile_type_removed(ObjectTypeClass const *type);
RocketStruct const *missile_data(TechnoTypeClass const *type);   // NULL: the game's V3Rocket/CMisl/DMisl
bool missile_custom(TechnoTypeClass const *type);
bool missile_has(TechnoTypeClass const *type);
WarheadTypeClass const *missile_warhead(TechnoTypeClass const *type, bool elite, WarheadTypeClass const *fallback);
bool missile_takeoff(TechnoTypeClass const *type, Coord const &where);   // false: play the game's V3TAKOFF
int missile_trailer(TechnoTypeClass const *type, Coord const &where);    // the frames to the next trail
int missile_launch_frames(TechnoTypeClass const *type);
// ares_hunterfly.cpp: [General] HunterSeeker* and the seeker's flight (Antares Hooks.HunterSeeker.cpp).
void hunterfly_read_rules(CCINIClass &ini);
void hunter_fly_process(FootClass *seeker, bool &landing, int &flight_level);
void hunter_fly_landing(FootClass *seeker, bool &landing, int &flight_level);
void hunter_fly_update_target(FootClass *seeker, Coord &destination);
int hunter_ascent_speed(bool taking_off);
int hunter_descent_speed();
int hunter_fly_nearing(FootClass *seeker, Coord const &destination, int &flight_level, int speed);   // 0 go on, 1 level set, 2 blew up
void hunter_off_map(FootClass *seeker);
// ares_eva.cpp: [EVATypes] voice sets and [<Side>] EVA.Tag (Antares Misc/EVAVoices.cpp, Ext/Side).
void eva_read_types(INIClass &ini);
void eva_read_vox(VoxClass *vox, INIClass &ini);
void eva_vox_removed(VoxClass const *vox);
char const *eva_filename(VoxClass const *vox, int index);
int eva_side_index(int side, int current);
// ares_wavelaser.cpp: [Weapon] Wave.IsLaser / Wave.IsBigLaser (Antares TechnoClass_Fire_OtherWaves).
void wavelaser_read_weapon(WeaponTypeClass &weapon, CCINIClass &ini);
void wavelaser_weapon_removed(WeaponTypeClass const *weapon);
int wave_laser_type(WeaponTypeClass const *weapon);   // 0 none, else the WaveType
// ---- for ares_hooks.h, inside namespace ares ----
// forward declarations needed (put above namespace ares if not already present):
//   class BuildingClass; class BulletClass; class FootClass; class SuperClass; class HouseClass;
//   class TechnoClass; class TechnoTypeClass; class SuperWeaponTypeClass; class AbstractTypeClass;
//   class CCINIClass; class Coord; class Cell;
// Firestorm (ares_firestorm.cpp): Firestorm.Wall, Type=Firestorm, Firestorm*Anim, FirestormWarhead,
// DamageToFirestormDamageCoefficient.
void firestorm_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void firestorm_read_super(SuperWeaponTypeClass &type, CCINIClass &ini);
void firestorm_super_removed(AbstractTypeClass const *type);
void firestorm_read_rules(CCINIClass &ini);
void firestorm_after_load();
void firestorm_set_state(HouseClass *house, bool active);
bool firestorm_effect(SuperWeaponTypeClass const *type, HouseClass *house);
void firestorm_super_deactivated(SuperClass &super);
bool firestorm_is_wall(TechnoClass const *techno);
bool firestorm_active_wall(BuildingClass const *b, HouseClass const *ignore);
void firestorm_building_ai(BuildingClass *b);
void firestorm_wall_links(BuildingClass *b);
bool firestorm_absorb_damage(BuildingClass *b, int damage);
void firestorm_foot_ai(FootClass *foot);
void firestorm_build_lines(BuildingClass *wall, Cell const &center, HouseClass *owner);
bool firestorm_bullet_blocked(BulletClass *bullet, TechnoClass *payback);
void firestorm_bullet_stopped(BulletClass *bullet, Coord const &at);
void firestorm_fire_redirect(BulletClass *bullet, TechnoClass *firer, Coord const &from, Coord const &to);
void firestorm_clear();
// Chronosphere building keys (ares_chronosphere.cpp): Chronosphere.ReconsiderBuildings,
// Chronosphere.BlowUnplaceable, Chronoshift.IsVehicle, ChronoInfantryCrush.
void chronosphere_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void chronosphere_type_removed(AbstractTypeClass const *type);
void chronosphere_read_super(SuperWeaponTypeClass &type, CCINIClass &ini);
void chronosphere_read_rules(CCINIClass &ini);
void chronosphere_after_load();
void chronosphere_clear();
bool chrono_infantry_crush();
void chrono_sphere_fired(SuperClass &sphere);
bool chrono_warp_affects(SuperClass const &warp, TechnoClass const *techno);
void chrono_warp_buildings(SuperClass &warp, Cell const &dest);
void chrono_tick();
// Declarations for ares_buildings.cpp, to go into ares/src/ares_hooks.h inside namespace ares.
// Forward declaration (outside the namespace, next to the others; only this one is new):
// ares_buildings.cpp: IsPassable, SolidHeight/SolidLevel (projectile obstacles), ProduceCashDisplay, UnitSell,
// Unsellable, DockUnloadCell, Prerequisite.Lists/List<n>/RequiredTheaters, AllowParallelAIQueues,
// SW.PostDependent.
void buildings_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void buildings_type_removed(AbstractTypeClass const *type);
void buildings_read_super(SuperWeaponTypeClass const &type, CCINIClass &ini);
void buildings_read_rules(CCINIClass &ini);
void buildings_clear();
bool building_is_passable(BuildingClass const *building);
bool buildings_subject_to_buildings(BulletTypeClass const *type);
CellClass *buildings_get_obstacle(CellClass const *source_cell, CellClass const *target_cell, AbstractClass const *source, AbstractClass const *target, CellClass const *bullet_cell, Coord const &at, BulletTypeClass const *type, HouseClass const *owner);
CellClass *buildings_find_first_obstacle(Coord const &from, Coord const &to, AbstractClass const *source, AbstractClass const *target, BulletTypeClass const *type, HouseClass const *owner);
CellClass *buildings_find_first_impenetrable(Coord const &from, Coord const &to, AbstractClass const *source, AbstractClass const *target, WeaponTypeClass const *weapon, HouseClass const *owner);
void buildings_cash_display(BuildingClass const *building, int amount);
void buildings_draw_strings();
bool buildings_unit_sellable(FootClass const *unit, BuildingClass const *dock);
Cell buildings_dock_unload_offset(BuildingClass const *building);
BuildingClass *buildings_dock_unload_building(UnitClass const *unit);
bool buildings_theater_allowed(TechnoTypeClass const *type);
bool buildings_prereq_lists_met(HouseClass const *house, TechnoTypeClass const *type);
bool buildings_prereq_lists_listed(TechnoTypeClass const *type, DynamicVectorClass<BuildingTypeClass const *> &owned, int count);
bool buildings_queue_allows(BuildingClass *factory);
void buildings_queue_released(HouseClass const *house, TechnoClass const *product);
int buildings_chrono_warp(SuperWeaponTypeClass const *sphere);
// ares_bullet.cpp (two accessors added there, see dispatch.txt): the BulletType keys it already reads.
bool bullet_subject_to_buildings(BulletTypeClass const *type);
int bullet_solid_level(BulletTypeClass const *type);
// ares_trigger.cpp: Ares's trigger events and actions, team script actions, the AI trigger's side, auxiliary
// power, Returnable, DisableWeapons.Duration.
bool event_occurred(TEventClass *e, int event, HouseClass const *house, ObjectClass const *object, TechnoClass *source, bool &ret);
HouseClass *event_house(int param);
bool event_house_is_mp(int param);
int event_house_index(int param);
int event_attach_flags(int event);
int event_persistable(int event);
void trigger_attacked(ObjectClass *object, TechnoClass *source);
void trigger_destroyed_by(TechnoClass *techno, HouseClass *killer, bool unit);
void trigger_super_launched(SuperClass *super, Cell const &cell);
bool action_execute(TActionClass *action, HouseClass *house, ObjectClass *object, TriggerClass *trigger, Cell const &cell, bool &success);
int action_mode(int action);
int action_flags(int action);
bool team_script(TeamClass *team, int mission, int argument);
bool take_vehicle_mode(FootClass const *foot);
bool hijack_on_area(FootClass *foot);
bool ai_trigger_side_allows(int side, HouseClass const *house);
bool house_fix_side_index(HouseClass *house);
void aux_power_apply(HouseClass *house);
bool return_structure(HouseClass *loser, TechnoClass *techno);
void trigger_read_warhead(WarheadTypeClass &warhead, CCINIClass &ini);
void trigger_warhead_removed(WarheadTypeClass const *warhead);
void warhead_timers(TechnoClass *techno, WarheadTypeClass const *warhead);
bool weapons_disabled(TechnoClass const *techno);
void trigger_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void trigger_type_removed(AbstractTypeClass const *type);
void trigger_read_rules(CCINIClass &ini);
void trigger_techno_removed(TechnoClass const *techno);
void trigger_clear();
void trigger_emp(TechnoClass *techno, bool now_under, TechnoClass *firer);
void trigger_abducted(TechnoClass *target, TechnoClass *attacker, HouseClass *victim_owner);
bool play_sound_random_waypoint(int sound);
bool cloak_skip(TechnoClass const *techno);
void emp_recovered(FootClass *foot);
bool convert_script(TechnoClass *techno);   // ares_convert.cpp
bool super_timer_visible(SuperClass const *super);   // ares_swai.cpp
// ares_keys.cpp: DeathWeapon.Suppress*, Flash.Duration, AllowBypassBuildLimit, StartInMultiplayer.WithConst,
// SecretLab.*, CloningFacility.
void keys_read_warhead(WarheadTypeClass &warhead, CCINIClass &ini);
void keys_warhead_removed(WarheadTypeClass const *warhead);
void keys_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void keys_type_removed(AbstractTypeClass const *type);
void keys_read_rules(CCINIClass &ini);
void keys_read_country(HouseTypeClass const &country, CCINIClass &ini);
bool death_weapon_suppressed(TechnoClass const *techno, WarheadTypeClass const *warhead);
void warhead_flash(TechnoClass *techno, WarheadTypeClass const *warhead);
int warhead_repair_flash(WarheadTypeClass const *warhead);
bool bypass_build_limit(HouseClass const *house);
int spawn_base_conyard(HouseClass *house);
void secret_lab_update(BuildingClass *lab);
bool cloning_facility(BuildingTypeClass const *type);
void kick_out_clones(BuildingClass *factory, TechnoClass *production);
void keys_techno_removed(TechnoClass const *techno);
void keys_clear();

// Antares Misc/Bugfixes.cpp and Side SlaveMinerCheck (ares_bugfix.cpp).
bool bugfix_repair_bay_ok(TechnoClass *obj, BuildingClass *bay);
bool bugfix_temporal_layer_ok(FootClass *foot);
void bugfix_temporal_warp(TechnoClass *target);
int bugfix_slave_miner_count(HouseClass *house);
void bugfix_particle_owner(ParticleSystemClass const *system, TechnoClass *&source, HouseClass *&house);
void bugfix_infantry_limbo_teleport(InfantryClass *infantry);
InfantryTypeClass const *bugfix_sell_crew(BuildingClass *building, InfantryTypeClass const *crew, bool &engineer);
bool bugfix_put_mcv(UnitClass *unit, Coord const &place, int facing);
void bugfix_parasite_eject(FootClass *owner, Coord &coord);
bool bugfix_teleport_amphibious(TechnoTypeClass const *type);
bool bugfix_team_house_ok(TeamTypeClass const *teamtype);
int bugfix_distance_sq(int dx, int dy);
// helpers the trigger code uses from other areas
bool driver_killable(TechnoClass const *target, double below);   // ares_killdriver.cpp
int keep_alive_count(HouseClass const *house, bool buildings_only);   // ares_technobeh.cpp
int eva_type_count();   // ares_eva.cpp
int firestorm_super_index(HouseClass *house);   // ares_firestorm.cpp
// SuperClass::Launch: once it is done, whichever way it returns, the house's tags hear of it.
struct SuperLaunchSpring {
    SuperClass *super;
    Cell const &cell;
    SuperLaunchSpring(SuperClass *s, Cell const &c) : super(s), cell(c) {}
    ~SuperLaunchSpring() { if (enabled) trigger_super_launched(super, cell); }
};
AnimTypeClass const *super_chrono_anim(SuperWeaponTypeClass const *type);
// h_ui: put inside namespace ares in ares/src/ares_hooks.h (no forward class lines needed).
// ares_uicolors.cpp: UIMD.INI [UISettings] Color.* and QuickExit.
enum UiColorId {
    UIC_TEXT, UIC_TEXT_BUTTON, UIC_TEXT_RADIO, UIC_TEXT_CHECKBOX, UIC_TEXT_LABEL, UIC_TEXT_LIST,
    UIC_TEXT_COMBOBOX, UIC_TEXT_GROUPBOX, UIC_TEXT_SLIDER, UIC_TEXT_EDIT, UIC_TEXT_OBSERVER,
    UIC_CARET, UIC_SELECTION, UIC_SELECTION_COMBOBOX, UIC_SELECTION_LIST, UIC_SELECTION_OBSERVER,
    UIC_BORDER1, UIC_BORDER2, UIC_DISABLED, UIC_DISABLED_LABEL, UIC_DISABLED_COMBOBOX,
    UIC_DISABLED_SLIDER, UIC_DISABLED_BUTTON, UIC_DISABLED_CHECKBOX, UIC_DISABLED_LIST,
    UIC_DISABLED_OBSERVER, UIC_COUNT
};
int ui_color(int id);
void ui_colors_apply();
bool ui_quick_exit();
// ---- PART 1: forward declarations for the top of ares_hooks.h (OUTSIDE namespace ares). All are
// already there (BulletClass, BulletTypeClass, CCINIClass, AnimClass, AnimTypeClass, HouseClass,
// TechnoClass, AbstractClass); nothing to add.
// ---- PART 2: append inside namespace ares.
// ares_combat.cpp: Airburst/Splits (AirburstSpread, AroundTarget, Splits, RetargetSelf, RetargetAccuracy),
// [Projectile] AttachedSystem, MakeInfantryOwner on the infantry death / virus / mutate / trigger /
// explosion anims.
void combat_read_bullet_type(BulletTypeClass &type, CCINIClass &ini);
void combat_bullet_type_removed(BulletTypeClass const *type);
void combat_read_anim(AnimTypeClass &type, CCINIClass &ini);
void combat_anim_removed(AnimTypeClass const *type);
bool combat_bullet_splits(BulletTypeClass const *type);
void combat_bullet_airburst(BulletClass *bullet, TechnoClass *payback);
void combat_bullet_attached_system(BulletClass *bullet, TechnoClass *owner);
void combat_bullet_removed(BulletClass const *bullet);
void combat_after_load();
void combat_virus_anim_owner(AnimClass *anim, HouseClass *invoker, HouseClass *victim);
void combat_detonate_anim_owner(AnimClass *anim, TechnoClass *payback, AbstractClass *target);
// h_techno (ares_htech.cpp, ares_htmisca.cpp, ares_htmiscb.cpp)
// ---- PART 1: forward declarations, at the top of ares/src/ares_hooks.h OUTSIDE namespace ares, next to the
// others (AirstrikeClass, UnitClass, ObjectClass, FootClass, AircraftClass are already there; these are new):
// ---- PART 2: append inside namespace ares (before its closing "}").
// ares_htech.cpp: CloakSound, Cloakable.Allowed/Powered/Deployed, [General] CloakHeight, [AudioVisual]
// DeactivateDim*; Ares's cloak tests, AlphaImage lights, spotlight visibility, deactivated objects, healers
// (Antares Ext/Techno Hooks.Cloak/Alpha/Spotlights/Deactivated/HealTarget.cpp).
void htech_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void htech_type_removed(AbstractTypeClass const *type);
void htech_read_rules(CCINIClass &ini);
int htech_cloak_sound(TechnoClass const *techno);
bool htech_cloak_disallowed(TechnoClass const *techno, bool passive);
bool htech_cloak_allowed(TechnoClass const *techno);
bool htech_draw_selected_extras(TechnoClass const *techno);
void htech_alpha_replace(ObjectClass const *owner);
void htech_alpha_object_gone(ObjectClass const *owner);
void htech_alpha_update(ObjectClass *source);
bool htech_alpha_should_draw(AlphaShapeClass const *alpha);
int htech_alpha_frame(AlphaShapeClass const *alpha, SHPStruct const *image);
bool htech_alpha_reduce_effects();
bool htech_spotlight_hidden(TechnoClass const *owner);
int htech_deactivated_action(TechnoClass const *techno, ObjectClass const *target);
bool htech_powered(TechnoClass const *techno);
bool htech_may_activate(TechnoClass const *techno);
int htech_deactivate_dim(UnitClass const *unit, int brightness);
bool htech_unload_stays(FootClass *passenger);
bool htech_damaged_techno(AbstractClass const *target);
bool htech_lose_target(TechnoClass const *techno, HouseClass const *house);
bool technoart_powered(TechnoClass const *techno);   // ares_technoart.cpp (added by dispatch.txt)
// ares_htmisca.cpp: paradropped vehicles, VoiceIFVRepair, move sounds of carried units, a blocked unload,
// VehicleThief chases, and the KillDriver checks (Antares Ext/Techno/Hooks.cpp).
void htmisca_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void htmisca_type_removed(AbstractTypeClass const *type);
int htmisca_attack_voice(TechnoClass *techno, AbstractClass *target);
bool htmisca_paradrop_unit(AircraftClass const *plane, FootClass const *passenger, Coord &drop);
void htmisca_paradropped(FootClass *passenger);
void htmisca_imbue_locomotor(FootClass *target);
bool htmisca_move_sound_lifted(FootClass *foot);
void htmisca_unload_blocked(AircraftClass *plane, FootClass *unit);
void htmisca_unloaded(FootClass *unit);
// Antares TechnoExt DriverKilled: kept in ares_trigger.cpp's per-techno state (see dispatch_a.txt).
bool htmisca_driver_killed(TechnoClass const *techno);
void htmisca_set_driver_killed(TechnoClass *techno, bool killed);
// ares_htmiscb.cpp: CrushDamage(.Rookie/.Veteran/.Elite/.Warhead), VoiceAirstrikeAbort, [General] EnemyWrench,
// and Ares's always-on techno fixes (occupation bits, gunner name space, open-topped retaliation, spawns,
// mind control pips).
void htmiscb_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void htmiscb_type_removed(AbstractTypeClass const *type);
void htmiscb_read_rules(CCINIClass &ini);
void htmiscb_techno_removed(TechnoClass const *techno);
void htmiscb_after_load();
void htmiscb_occupy_marked(UnitClass const *unit, bool alt);
int htmiscb_occupy_take(UnitClass const *unit);
wchar_t const *htmiscb_gunner_name(wchar_t *out, int size, wchar_t const *gunner, wchar_t const *name);
TechnoClass *htmiscb_retaliator(TechnoClass *source);
bool htmiscb_spawn_owner_is_building(TechnoClass const *owner);
bool htmiscb_dead_spawn_docked(CDTimerClass<FrameTimerClass> const &timer);
AbstractClass *htmiscb_spawn_return_to(TechnoClass *owner);
int htmiscb_airstrike_abort_sound(AirstrikeClass const *strike);
bool htmiscb_show_wrench(TechnoClass const *building);
int htmiscb_wrench_frame(int speed);
void htmiscb_crush_damage(UnitClass *crusher, ObjectClass *victim);
int htmiscb_mind_pips(TechnoTypeClass const *type);
// ---- for ares/src/ares_hooks.h, inside namespace ares ----
// Forward declarations needed (put with the others at the top of ares_hooks.h if not there already):
//   class BuildingClass; class BuildingTypeClass; class CellClass; class FootClass; class InfantryClass;
//   class TechnoClass; class TechnoTypeClass; class HouseClass; class AbstractClass; class AbstractTypeClass;
//   class CCINIClass;
// ares_tunnel.cpp: [TunnelTypes], Tunnel= (Antares Ext/Building/Hooks.Tunnels.cpp).
void tunnel_read_rules(CCINIClass &ini);
void tunnel_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void tunnel_type_removed(AbstractTypeClass const *type);
bool tunnel_is(BuildingTypeClass const *type);
bool tunnel_has_passengers(BuildingClass const *building);
int tunnel_query_can_enter(BuildingClass *building, TechnoClass *sender);
void tunnel_demolished(BuildingClass *building, AbstractClass *source);
void tunnel_erased(BuildingClass *building, TechnoClass *killer);
void tunnel_sold(BuildingClass *building);
bool tunnel_unload(BuildingClass *building);
int tunnel_try_enter(BuildingClass *building, FootClass *passenger);
int tunnel_pips(BuildingClass const *building, int *colors, int max_pips);
void tunnel_techno_removed(TechnoClass const *techno);
void tunnel_house_removed(HouseClass const *house);
void tunnel_clear();
// ares_bldfix.cpp: sensor arrays, BuildupTime=, NeedsEngineer, TogglePower, ReloadRate=, smaller building
// hooks (Antares Ext/Building/Hooks.cpp, Hooks.Sensor.cpp, Ext/BuildingType/Hooks.cpp).
void bldfix_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void bldfix_type_removed(AbstractTypeClass const *type);
void bldfix_buildup_frames(BuildingTypeClass const *type);
bool bldfix_sensor_activate_ok(BuildingClass *building);
bool bldfix_sensor_deactivate_ok(BuildingClass *building);
void bldfix_sensor_cell(CellClass *cell);
void bldfix_sensor_update(BuildingClass *building);
void bldfix_sensor_announce(TechnoClass *techno, int detected);
void bldfix_toggle_power(BuildingClass *building, bool on);
bool bldfix_has_power(BuildingClass *building);
bool bldfix_power_off_shown(TechnoClass const *techno);
void bldfix_draw_power_off(TechnoClass const *techno, Rect const &clip, bool wrench);
int bldfix_repair_reload(BuildingClass *building);
void bldfix_building_lost(BuildingClass const *building);
void bldfix_kick_out_hospital(BuildingClass *building);
bool bldfix_can_be_occupied(BuildingClass const *building, InfantryClass *infantry);
void bldfix_building_removed(TechnoClass const *techno);
void bldfix_after_load();
// ares_urban.cpp: CanBeOccupiedBy=, Bunker.Raidable=, Rubble.Destroyed/Intact.*, IsTrench= (read).
void urban_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void urban_type_removed(AbstractTypeClass const *type);
bool urban_occupier_allowed(BuildingClass const *building, InfantryClass const *infantry);
bool urban_raidable(BuildingClass const *building);
void urban_occupier_entered(InfantryClass *infantry, BuildingClass *building);
void urban_eval_raid(BuildingClass *building);
bool urban_raided(BuildingClass const *building);
bool urban_destroyed(BuildingClass *building);
bool urban_is_rubble(BuildingTypeClass const *type);
bool urban_rebuild(BuildingClass *target, InfantryClass *engineer);
void urban_building_removed(TechnoClass const *techno);
void urban_after_load();
// ares_urban.cpp: IsTrench= traversal and Ares's network event for it.
int const EVENT_TRENCH_REDIRECT = 0x60;   // Antares AresNetEvent::Events::TrenchRedirectClick
bool urban_can_traverse(BuildingClass const *from, BuildingClass const *to);
void urban_traverse(BuildingClass *from, BuildingClass *to);
void event_execute(int type, CellClass *cell, BuildingClass *source);
int event_length(int type, unsigned char const *table, int count);
// ares_storage.cpp: Refinery.UseStorage=, TiberiumSpill=, Tiberian Sun's silo storage.
void storage_read_type(TechnoTypeClass const &type, CCINIClass &ini);
// ares_harvester.cpp: Harvester.LongScan/ShortScan/ScanCorrection/TooFarDistance/KickDelay.
void harvester_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void harvester_type_removed(AbstractTypeClass const *type);
int harvester_long_scan(TechnoTypeClass const *type, int fallback);
int harvester_short_scan(TechnoTypeClass const *type, int fallback);
int harvester_scan_correction(TechnoTypeClass const *type, int fallback);
int harvester_too_far(TechnoTypeClass const *type, int fallback);
bool harvester_can_kick(TechnoTypeClass const *type, int last, int now);
// ares_technohooks.cpp: weapon managers per slot, gunner temporals, carryall drops, damage particles,
// TiberiumRemains, TiberiumExplosive, visceroids.
void technohooks_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void technohooks_type_removed(AbstractTypeClass const *type);
void technohooks_read_rules(CCINIClass &ini);
void technohooks_after_load();
void techno_init_managers(TechnoClass *techno);
WeaponTypeClass *parasite_weapon(FootClass const *owner);
void gunner_received(UnitClass *unit);
TemporalClass *gunner_removed(UnitClass *unit);
void gunner_techno_removed(TechnoClass const *techno);
void carryall_drop_failed(AircraftClass *carryall, FootClass *cargo);
void carryall_drop_update(FootClass *cargo);
void carryall_drop_guard(FootClass *cargo);
void damage_spark_systems(TechnoClass const *techno, DynamicVectorClass<ParticleSystemTypeClass const *> &out);
void damage_smoke_systems(TechnoClass const *techno, DynamicVectorClass<ParticleSystemTypeClass const *> &out);
void techno_tiberium_remains(TechnoClass *techno);
void unit_tiberium_explosive(UnitClass *unit);
bool visceroid_merge(UnitClass *unit);
// ares_locos.cpp: hover DeployToLand, idle hovers, DeployDir, DigIn/DigOut sounds and anims.
void locos_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void locos_type_removed(AbstractTypeClass const *type);
bool hover_deploy_to_land(HoverLocomotionClass *loco, FootClass *linked);
void hover_move_to(FootClass *linked);
void hover_stop_if_idle(FootClass *linked);
bool unit_deploy_turning(UnitClass *unit);
void jumpjet_deploy_facing(FacingClass &facing, FootClass *linked);
void tunnel_dig(FootClass *linked, bool dig_in, bool anim);
// ares_bugfix2.cpp
int pip_parse(char const *text, int fallback, char const *section, char const *entry);
bool clip_fill(int &x, int &y, int &width, int &height, int surface_width, int surface_height);
// ares_commands.cpp
void commands_register();
bool commands_fps_on();
void commands_draw_fps();
bool building_free_units_once(BuildingClass *building);
void bugfix2_techno_removed(TechnoClass const *techno);
void bugfix2_after_load();
void storage_type_removed(AbstractTypeClass const *type);
float house_give_tiberium(HouseClass *house, float amount, int slot);
void deposit_tiberium(TechnoClass *refinery, float amount, float bonus, int slot);
void refinery_destroyed(BuildingClass *building);
void techno_spill_tiberium(TechnoClass *techno);
int storage_pips(BuildingClass const *building);
bool storage_show_pips(TechnoTypeClass const *type);
// ---- for ares/src/ares_save.h, inside namespace ares, with the other modules ----
// int tunnel_save(SaveOut &out);
// int tunnel_load(SaveIn &in);
// int bldfix_save(SaveOut &out);
// int bldfix_load(SaveIn &in);
// ares_house.cpp (h_house): put inside namespace ares in ares_hooks.h.
// Forward declaration (outside namespace ares, with the others at the top of ares_hooks.h):
//   class FactoryClass;
void house_read_super(SuperWeaponTypeClass &type, CCINIClass &ini);
void house_super_removed(AbstractTypeClass const *type);
unsigned short const *house_super_tip(SuperWeaponTypeClass const *type, unsigned short *buffer, bool cameo_text);
SuperClass *house_first_super(BuildingClass const *building);
bool house_guard_idle(BuildingClass const *building);
bool house_sw_allowed();
bool house_battery_active(HouseClass const *house);
bool house_team_member_buildable(HouseClass const *house, TechnoTypeClass const *type, int amount);
bool house_disable_cameo(HouseClass const *house, TechnoTypeClass const *type, FactoryClass *factory);
int house_enemy_gather_distance(int argument);
TechnoTypeClass const *house_paradrop_plane(HouseClass const *house);
void house_copy_ui_name(wchar_t *name, wchar_t const *from);
bool house_crate_taken(TechnoClass const *techno, int kind);
bool house_crate_apply(TechnoClass *techno, int kind, double multiplier);
bool house_crate_cloak_taken(TechnoClass const *techno);
void house_crate_cloak(TechnoClass *techno);
void house_crate_removed(TechnoClass const *techno);
void house_after_load();
// ---- forward declarations (outside namespace ares, with the others near the top of ares_hooks.h) ----
// ---- inside namespace ares ----
// Antares Misc/Bugfixes.Residual.cpp, Bugfixes.cpp, Bugfixes.Perf.cpp, Bugfixes.Buffer.cpp (ares_residual.cpp).
int residual_free_unit_mission(UnitClass const *unit);   // a MissionType
bool residual_anger_skipped(HouseClass const *at);
void residual_layer_sort(LayerClass *layer);
bool residual_details_on();
int residual_counter_width(int count);
void residual_cliff_collapse(CellClass *cell);
int residual_cursor_rate(int index, int rate);
void residual_long_list(char const *section, char const *entry, int length);
// forward declarations (add before namespace ares in ares_hooks.h if missing):
// ares_fx.cpp: animations, particles, Tiberium, ion blasts, waves, rad beams (Antares Ext/AnimType,
// Ext/ParticleType, Ext/Tiberium, Ext/WarheadType Hooks/Ion/EMP, Ext/WeaponType Beam/Wave).
void fx_read_anim(AnimTypeClass &type, CCINIClass &ini);
void fx_anim_removed(AnimTypeClass const *type);
void fx_read_warhead(WarheadTypeClass &warhead, CCINIClass &ini);
void fx_warhead_removed(WarheadTypeClass const *warhead);
void fx_read_weapon(WeaponTypeClass &weapon, CCINIClass &ini);
void fx_weapon_removed(WeaponTypeClass const *weapon);
void fx_particle_type_read(ParticleTypeClass &type, CCINIClass &ini);
void fx_particle_type_removed(ParticleTypeClass const *type);
void fx_tiberium_read(TiberiumClass &type, CCINIClass &ini);
void fx_tiberium_removed(TiberiumClass const *type);
void fx_bullet_type_reset(BulletTypeClass const *type);
void fx_after_load();
int fx_tiberium_damage(TiberiumClass const *type);
WarheadTypeClass const *fx_tiberium_warhead(TiberiumClass const *type);
double fx_tiberium_heal_delay(TiberiumClass const *type);
int fx_tiberium_heal_step(TiberiumClass const *type, int rtti, int step);
bool fx_anim_bounce_damages(AnimTypeClass const *type);
bool fx_anim_damage(AnimClass *anim);
void fx_voxel_anim_damage(Coord const &coord, int damage, int radius, WarheadTypeClass const *warhead);
void fx_anim_middle(AnimClass *anim);
bool fx_spawn_particles(AnimClass *anim);
ConvertClass *fx_bullet_palette(BulletTypeClass const *type);
void fx_pre_impact_moves(BulletClass *bullet);
double fx_deployed_damage(WarheadTypeClass const *warhead);
AnimTypeClass const *fx_warp_away(TechnoClass *owner, TechnoClass *target);
bool fx_ion_detonate(WarheadTypeClass const *warhead, Coord const &coord);
int fx_ion_first_frame(IonBlastClass *blast, Coord const &location);
int fx_ion_lifetime(IonBlastClass const *blast);
void fx_ion_removed(IonBlastClass const *blast);
void fx_rad_beam_begin(int which, WeaponTypeClass const *weapon);
int fx_rad_beam_slot();
RGBClass fx_rad_beam_color(TechnoClass const *techno, RGBClass const &color);
void fx_wave_created(WaveClass *wave, WeaponTypeClass const *weapon);
void fx_wave_removed(WaveClass const *wave);
WeaponTypeClass *fx_wave_weapon(WaveClass const *wave);
ConvertClass *fx_particle_palette(ParticleTypeClass const *type);
bool fx_particle_gas_damage(ParticleClass *particle);
void fx_particle_detached(ParticleClass *particle);
void fx_chain_reaction(Cell const &cell);
bool fx_tiberium_debris(TiberiumClass const *type);
int fx_tiberium_explosion_damage(TiberiumClass const *type);
WarheadTypeClass const *fx_tiberium_explosion_warhead(TiberiumClass const *type);
void fx_emp_transfer(TechnoClass *from, UnitClass *to);
// ---- forward declarations: add before `namespace ares {` in ares_hooks.h (skip any already there) ----
// ---- inside namespace ares (ares_hooks.h) ----
// INI files (ares_inifile.cpp; Antares Misc/Includes.cpp, IniIndex.cpp, IniIteratorChar.cpp,
// IniSectionIncludes.cpp). section/base are INIClass::INISection * (a nested type ares_hooks.h cannot name).
int ini_load_with_includes(CCINIClass &ini, FileClass &file, bool withdigest, bool loadcomments);
void ini_rename_iterator_key(char *key, int size, char *&value);
void ini_drop_duplicate(void *section, char const *key);
void *ini_inherit_from(INIClass &ini, char *after);
void ini_inherit_copy(INIClass &ini, void *base, void *section, char const *name);
// Sound bags and loose sounds (ares_audio.cpp; Antares Misc/Audio.cpp).
AudioIDXData *audio_create(char const *filename, char const *path);
int audio_loose_index(char const *name);
int audio_open_sample(AudioIDXData *idx, int index);
bool audio_loose_information(int index, AudioFormat *format);
// ares_misc.cpp: terrain fires, rules, actions, safeguards, saves, skirmish, splash, movies, validation.
void terrain_spread_fire(TerrainClass *terrain);
void terrain_damage_ignite(TerrainClass *terrain, int damage, WarheadTypeClass const *warhead);
void misc_rules_read(CCINIClass &ini);
void misc_rules_after_types(CCINIClass &ini);
AnimTypeClass *electric_death_anim();
bool overlay_explodes(int damage);
int misc_minimap_action(int action, ObjectClass *object);
void misc_tile_missing(char const *filename, char const *name);
int misc_save_identifier();
char const *misc_save_exe_name();
bool misc_save_compatible(int version, char const *exe);
void misc_session_read(CCINIClass &ini, char const *section);
void misc_session_write(CCINIClass &ini, char const *section);
bool misc_skirmish_multi_engineer();
void misc_splash_status();
void movies_read_list();
void movies_unlock(char const *name);
bool movies_fill(void *list);
void movies_write();
void misc_validate_scenario();
// r_ui: Antares UI hooks (country/observer, side files, menus and campaign list, RMG).
// ---- PART 1: forward declarations for the top of ares_hooks.h (OUTSIDE namespace ares).
// New: CampaignClass. Already there: HouseTypeClass, Surface, ConvertClass, ShapeSet, TechnoTypeClass,
// ObjectTypeClass, AbstractTypeClass, CCINIClass, UnitClass, HouseClass, FootClass.
// ---- PART 2: append inside namespace ares.
// ares_rui_country.cpp: [Country] File.ObserverBackground/ObserverFlag/ObserverFlagAltPalette,
// RandomSelectionWeight, AIRandomSelectionWeight; [VehicleType] WeaponUIName<n>.
void const *rui_observer_background(HouseTypeClass const *type, Surface &surface, int x, int y);
void const *rui_observer_flag(HouseTypeClass const *type, Surface &surface, int x, int y, bool &alt);
int rui_pick_random_country(bool human);
void rui_country_removed(AbstractTypeClass const *type);
void rui_country_reset();
void rui_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void rui_type_removed(ObjectTypeClass const *type);
wchar_t const *rui_weapon_ui_name(UnitClass const *unit);
// ares_rui_side.cpp: [Side] GraphicalText.Image/Palette, DialogBackground.Image/Palette.
void rui_side_files_update();
ShapeSet *rui_graphical_text_image(ShapeSet *game);
ConvertClass *rui_graphical_text_convert(ConvertClass *game);
bool rui_dialog_background(ShapeSet const **shape, ConvertClass **convert);
// ares_rui_menu.cpp: UIMD.INI [UISettings] *Button=, CampaignList, ShowDebugCampaigns, ShowSummary,
// CampaignListSize; BATTLEMD.INI HoverSound, Summary, DebugOnly; the RMG dialog's urban areas box.
// Windows handles are passed as void * (ares_hooks.h is also included where <windows.h> is not).
bool rui_click(int button, int *result);   // 0 SinglePlayer 1 WWOnline 2 Network 3 MoviesAndCredits 4 Campaign 5 Skirmish 6 SneakPeeks 7 PlayMovies 8 ViewCredits
wchar_t const *rui_take_menu_message();
int rui_after_action(int selection);
void rui_update_menu(void *dialog, int id);
void const *rui_dialog_template(char const *resname, char const *restype);
char const *rui_control_tooltip(int id);
bool rui_campaign_list();
bool rui_campaign_list_fill(void *dialog, void *list);
void rui_campaign_command(void *dialog, unsigned int wparam);
int rui_campaign_choice(void *list);
void rui_campaign_labels(void *dialog);
void rui_campaign_read(CampaignClass const *campaign, CCINIClass &ini);
void rui_campaign_removed(CampaignClass const *campaign);
// the four-picture campaign menu (CampaignList=no; Campaign1..4)
bool rui_four_pictures();
int rui_campaign_slot(int id);
void rui_campaign_init(void *dialog);
bool rui_campaign_hover(void *dialog, int id, int *current, int *sound);
bool rui_campaign_clickable(int id);
char const *rui_campaign_battle(int id);
void *rui_campaign_image(int id);
ConvertClass *rui_campaign_palette(int id);
char const *rui_campaign_tooltip(int id);
// ares_rui_rmg.cpp: RMGMD.INI [General] GenerateUrbanAreas, [Urban] Structures/Infantry/Vehicles; the
// dialog's urban areas box and Surprise Me.
void rui_rmg_read(CCINIClass &ini);
bool rui_rmg_urban_areas();
int rui_rmg_urban_structure_count();
char *rui_rmg_urban_structure(int index);
FootClass *rui_rmg_urban_foot(HouseClass *owner, bool &none);
void rui_rmg_get_dialog(void *dialog);
void rui_rmg_set_dialog(void *dialog);
void rui_rmg_surprise(void *dialog, int &map_type, int &biome);
// r_techno (ares_rtechno.cpp)
// ---- PART 1: forward declarations, at the top of ares/src/ares_hooks.h OUTSIDE namespace ares, next to the
// others (UnitClass, InfantryClass, BuildingClass, BuildingTypeClass, WeaponTypeClass, WarheadTypeClass,
// ObjectTypeClass, UnitTypeClass, AnimTypeClass, ShapeSet, VoxelDataStruct, Point2D, Coord are already there;
// these are new; the typedef repeats the game headers' own, which C++ allows):
// ---- PART 2: append inside namespace ares (before its closing "}").
// ares_rtechno.cpp: [WeaponType] Ammo=, Ares's Veteran/EliteAbilities, ImmuneToBerserk, int Gap radii,
// Prerequisite<Group>Alternate, Saboteur / ImmuneToSaboteurs, Doggie, SHP unit shadows and facings,
// DockUnloadFacing, DiskLaserAnimEnabled, NoSpawnAlt, BuiltAt / Factory.ExplicitOnly / ClonedAt / ClonedAs
// (Antares Ext/Techno Hooks.Ammo/Abilities/Art/Convert/Cursor/Dock/Firing/Gap/Prerequisites/Temporal/Turrets,
// Ext/Infantry Hooks.Doggie/Saboteur, Ext/Building Hooks.Infiltrate, Ext/TechnoType Hooks.cpp).
void rtechno_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void rtechno_type_removed(AbstractTypeClass const *type);
void rtechno_read_weapon(WeaponTypeClass &weapon, CCINIClass &ini);
void rtechno_weapon_removed(WeaponTypeClass const *weapon);
void rtechno_read_rules(CCINIClass &ini);
bool techno_has_ability(TechnoClass const *techno, int which);   // 0 EMPIMMUNE .. 6 PSIONICWEAPONIMMUNE
bool rtechno_rad_immune(TechnoClass const *techno);
bool rtechno_berserk_immune(TechnoClass const *techno);
bool rtechno_damage_immune(TechnoClass const *techno, WarheadTypeClass const *warhead);
int rtechno_weapon_ammo(WeaponTypeClass const *weapon);
void rtechno_infantry_fired(InfantryClass *infantry, int which);
void rtechno_fire_ammo(TechnoClass *techno, WeaponTypeClass const *weapon);
bool rtechno_out_of_ammo(TechnoClass const *techno, WeaponTypeClass const *weapon);
bool rtechno_unit_shadow(UnitClass *unit, ShapeSet const *shapes, int frame, Point2D const &point, Rect const &clip);
bool rtechno_shadow_drawn();
int rtechno_unit_facing_frame(UnitClass const *unit);
AnimTypeClass const *rtechno_fire_anim(TechnoClass const *techno, WeaponTypeClass const *weapon);
int rtechno_dock_unload_facing(UnitClass const *unit);
void rtechno_dock_turn(UnitClass *unit);
bool rtechno_dock_unload_ready(UnitClass const *unit);
int rtechno_gap_radius(TechnoTypeClass const *type);
int rtechno_super_gap_radius(TechnoTypeClass const *type);
void rtechno_gap_toggle(BuildingClass *b);
bool rtechno_prereq_alternate(TechnoTypeClass const *type);
void rtechno_prereq_changed(TechnoClass *techno, HouseClass *new_owner);
bool rtechno_alternate_owned(HouseClass const *house, char const *group);
void rtechno_doggie_guard(InfantryClass *dog);
void rtechno_doggie_panic(InfantryClass *dog);
bool rtechno_sabotagable(BuildingTypeClass const *type);
int rtechno_infiltrate_action(InfantryClass const *infantry, BuildingClass const *building);
bool rtechno_can_infiltrate(TechnoClass const *techno, ObjectClass const *object);
bool rtechno_saboteur_target_ok(InfantryClass const *infantry, BuildingClass const *building);
bool rtechno_sabotage(InfantryClass *infantry, BuildingClass *building);
void rtechno_disk_laser_hit(int damage, WarheadTypeClass const *warhead, Coord const &coord);
void rtechno_factory_queues(BuildingClass *building);
bool rtechno_load_no_spawn_alt(ObjectTypeClass *type);
VoxelDataStruct const &rtechno_no_spawn_alt_voxel(UnitTypeClass const *type);
void rtechno_sidebar_repaint();
bool rtechno_can_be_built_at(TechnoTypeClass const *type, BuildingTypeClass const *factory);
bool rtechno_alternate_kickout(BuildingClass const *source, BuildingClass *other, TechnoClass const *production);
void rtechno_kick_out_clones(BuildingClass *factory, TechnoClass *production);
void cursor_bunker_deploy(TechnoTypeClass const *bunker);   // ares_cursor.cpp (added by dispatch.txt)
// ares_small.cpp
void small_read_country(HouseTypeClass const &country, CCINIClass &ini);
void small_read_rules(CCINIClass &ini);
void small_read_type(TechnoTypeClass const &type, CCINIClass &ini);
void small_type_removed(AbstractTypeClass const *type);
bool start_unit_cost(int &cost);
// ---- unlimited cameos (ares_cameolist.cpp; sidebar.cpp's calls are in ares_cameolist.h) ----
void cameos_raw_loaded();

int start_types_count(HouseClass const *house);
TechnoTypeClass const *start_type(HouseClass const *house, int index);
void start_no_base_unit(HouseClass const *house);
void upgrade_cash_start(BuildingClass *building, BuildingTypeClass const *upgrade);
void upgrade_cash_ai(BuildingClass *building);
void skip_base_normal(BuildingClass *building);
bool skips_base_normal(BuildingClass const *building);
wchar_t const *extra_info_text(TechnoClass const *techno, wchar_t *buffer, int room);
RGBClass overlay_radar_color(OverlayTypeClass const *overlay);
bool theater_any_letter(char const *name, char first);
bool factory_serves(ObjectTypeClass const *type, BuildingClass const *factory);
int factory_state(HouseClass const *house, TechnoTypeClass const *type);
int temporal_warp_damage(TechnoClass const *owner);
bool temporal_unwarpable(TechnoClass const *target);
void small_techno_removed(TechnoClass const *techno);
void small_after_load();
}

// SW.ChargeToDrainRatio (ares_swai.cpp): super.cpp rows use it where the game reads Rule->ChargeToDrainRatio.
#define ARES_CHARGE_TO_DRAIN(type) (ares::enabled ? ares::super_charge_to_drain(type) : Rule->ChargeToDrainRatio)

#endif
