// Tumble: a mod other mods build on. It gives every mod's scripts/content.lua a "tumble" table (materials,
// tools and armour, ores, mining levels, fireproof items, upgrades) and adds Mods to Help & Options.
// The Lua side is described in MODDING.md. Build with build.sh.
#include "PcGameBuild.h"
#include "platform/pc/PcNativeMod.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "game/client/audio/SoundEvents.hpp"
#include "game/client/render/ItemInHandRenderer.hpp"
#include "game/client/render/TextureAtlas.hpp"
#include "game/client/render/TextureAtlasSprite.hpp"
#include "game/core/CConsoleMinecraftApp.hpp"
#include "game/core/ConsoleUIController.hpp"
#include "game/core/DamageSource.hpp"
#include "game/core/EquipmentSlot.hpp"
#include "game/core/GameMode.hpp"
#include "game/core/GlStateManager.hpp"
#include "game/core/Minecraft.hpp"
#include "game/core/StringIds.hpp"
#include "game/data/CompoundTag.hpp"
#include "game/entity/mob/ItemEntity.hpp"
#include "game/item/ArmorItem.hpp"
#include "game/item/AxeItem.hpp"
#include "game/item/CraftingContainer.hpp"
#include "game/item/HoeItem.hpp"
#include "game/item/Inventory.hpp"
#include "game/item/Item.hpp"
#include "game/item/ItemInstance.hpp"
#include "game/item/PickaxeItem.hpp"
#include "game/item/ShapelessRecipe.hpp"
#include "game/item/ShovelItem.hpp"
#include "game/item/SwordItem.hpp"
#include "game/ui/UIControl_Button.hpp"
#include "game/ui/UIControl_ButtonList.hpp"
#include "game/ui/UILayer.hpp"
#include "game/ui/UIScene.hpp"
#include "game/ui/UIScene_HelpAndOptionsMenu.hpp"
#include "game/ui/fuiFile.hpp"
#include "game/util/ResourceLocation.hpp"
#include "game/world/Level.hpp"
#include "game/world/block/Block.hpp"
#include "game/world/block/BlockPos.hpp"
#include "game/world/block/BlockState.hpp"
#include "game/world/block/Material.hpp"
#include "game/world/generation/AbstractArmorLayer.hpp"
#include "game/world/generation/Player.hpp"
#include "platform/pc/PcContent.hpp"
#include "platform/pc/PcModContent.hpp"
#include "platform/pc/PcMods.hpp"
#include "platform/pc/PcScriptsInternal.hpp"
#include "platform/pc/PcUpdate114.hpp"

extern ConsoleUIController gConsoleUIController;

namespace
{
const PcNativeHost* s_host = 0;

void Log(const std::string& text) { s_host->log(text.c_str()); }
std::wstring Wide(const std::string& s) { return PcScripts::Wide(s.data(), s.size()); }

// ---- What the mods' content.lua files declared. Filled while the game starts and read only after Resolve(),
// so the game's threads can use it without locks.

struct GearMaterial
{
    std::string repair, texture;
    int level, durability, enchantability, armourDurability;
    float speed, damage, toughness;
    int protection[4]; // by EquipmentSlot index: feet, legs, chest, head
    Item::Tier* tier;
    ArmorItem::ArmorMaterial* armour;
    Item* repairItem;
    ResourceLocation *outer, *inner;
};
std::map<std::string, GearMaterial*> s_materials; // "mod:id"

enum
{
    eSword, eShovel, ePickaxe, eAxe, eHoe, eHelmet, eChestplate, eLeggings, eBoots, eKindCount
};
const char* const kKinds[eKindCount + 1] = {"sword",      "shovel",   "pickaxe", "axe", "hoe", "helmet",
                                            "chestplate", "leggings", "boots",   0};

struct Gear
{
    int kind;
    GearMaterial* material;
    const wchar_t* sprite;
};
std::vector<Gear> s_gear;

struct Named
{
    std::string mod, name;
};
struct Mining
{
    Named block;
    int level;
};
struct Ore
{
    Named block, in;
    int dimension, tries, size, minY, maxY;
    Block *ore, *replaces;
};
struct UpgradeRule
{
    Named from, to;
};
std::vector<Mining> s_mining;
std::vector<Ore> s_ores;
std::vector<UpgradeRule> s_upgradeRules;
std::vector<Named> s_fireproofNames;

std::map<const Item::Tier*, GearMaterial*> s_byTier;
std::map<const ArmorItem::ArmorMaterial*, GearMaterial*> s_byArmour;
std::map<Block*, int> s_mineLevel;
std::set<std::pair<Item*, Item*> > s_upgrades; // from, to
std::set<Item*> s_upgradeFrom, s_upgradeTo, s_fireproof;

// ---- Items. The game asks for an item through a plain function, so each piece of gear needs its own.

// shortcut: 256 pieces of gear for all mods together, raise kMaxGear if anyone gets there.
const int kMaxGear = 256;

void* MakeGear(int n)
{
    const Gear& gear = s_gear[n];
    GearMaterial* m = gear.material;
    // Ordinal and render index 3 are diamond's: they pick the model, ArmorTexture swaps the picture.
    if (m->tier == 0)
    {
        m->tier = new Item::Tier(m->level, m->durability, m->speed, m->damage, m->enchantability, 3);
        m->armour = new ArmorItem::ArmorMaterial(L"tumble", m->armourDurability, m->protection, m->enchantability,
                                                 SoundEvents::ARMOR_EQUIP_DIAMOND, m->toughness);
        s_byTier[m->tier] = m;
        s_byArmour[m->armour] = m;
    }
    Item* item = 0;
    switch (gear.kind)
    {
    case eSword: item = new SwordItem(m->tier); break;
    case eShovel: item = new ShovelItem(m->tier); break;
    case ePickaxe: item = new PickaxeItem(m->tier); break;
    case eAxe: item = new AxeItem(m->tier); break;
    case eHoe: item = new HoeItem(m->tier); break;
    case eHelmet: item = new ArmorItem(m->armour, 3, EquipmentSlot::HEAD); break;
    case eChestplate: item = new ArmorItem(m->armour, 3, EquipmentSlot::CHEST); break;
    case eLeggings: item = new ArmorItem(m->armour, 3, EquipmentSlot::LEGS); break;
    case eBoots: item = new ArmorItem(m->armour, 3, EquipmentSlot::FEET); break;
    }
    item->setIconName(gear.sprite);
    return item;
}

typedef void* (*MakeFn)(int);
MakeFn s_make[kMaxGear];
template <int N> void* Make(int) { return MakeGear(N); }
template <int From, int Count> struct FillMake
{
    static void Run()
    {
        FillMake<From, Count / 2>::Run();
        FillMake<From + Count / 2, Count - Count / 2>::Run();
    }
};
template <int From> struct FillMake<From, 1>
{
    static void Run() { s_make[From] = Make<From>; }
};

// ---- The tumble table. A bad value stops the script with a message in latest.log, as the game's own do.
// luaL_error jumps out of the function, so nothing with a destructor may be alive when it is called.

const char* Str(lua_State* L, const char* what, const char* key, const char* fallback)
{
    lua_getfield(L, 1, key);
    if (lua_isnil(L, -1) && fallback == 0)
        luaL_error(L, "%s needs \"%s\"", what, key);
    if (!lua_isnil(L, -1) && lua_type(L, -1) != LUA_TSTRING)
        luaL_error(L, "%s: \"%s\" must be text", what, key);
    const char* s = lua_isnil(L, -1) ? fallback : lua_tostring(L, -1);
    lua_pop(L, 1); // the table still holds it
    return s;
}

double Num(lua_State* L, int table, const char* what, const char* key, double fallback, double lo, double hi)
{
    lua_getfield(L, table, key);
    if (!lua_isnil(L, -1) && lua_type(L, -1) != LUA_TNUMBER)
        luaL_error(L, "%s: \"%s\" must be a number", what, key);
    const double v = lua_isnil(L, -1) ? fallback : lua_tonumber(L, -1);
    if (!(v >= lo && v <= hi))
        luaL_error(L, "%s: \"%s\" must be from %f to %f", what, key, lo, hi);
    lua_pop(L, 1);
    return v;
}

int OneOf(lua_State* L, const char* what, const char* key, const char* value, const char* const* names)
{
    for (int i = 0; names[i] != 0; ++i)
        if (strcmp(value, names[i]) == 0)
            return i;
    return luaL_error(L, "%s: \"%s\" can not be \"%s\"", what, key, value);
}

void Table(lua_State* L)
{
    luaL_checkstack(L, 32, "tumble");
    luaL_checktype(L, 1, LUA_TTABLE);
    lua_settop(L, 1);
}

Named Name(lua_State* L, const char* name)
{
    Named n;
    n.mod = PcScripts::StateOf(L)->modId;
    n.name = name;
    return n;
}

std::string MaterialKey(lua_State* L, const char* id)
{
    return strchr(id, ':') != 0 ? std::string(id) : PcScripts::StateOf(L)->modId + ":" + id;
}

int LuaMaterial(lua_State* L)
{
    const char* what = "tumble.material";
    Table(L);
    const char* id = Str(L, what, "id", 0);
    const char* repair = Str(L, what, "repair", "");
    const char* texture = Str(L, what, "armor_texture", "");
    // Defaults are diamond's.
    const int level = (int)Num(L, 1, what, "level", 3, 0, 3);
    const int durability = (int)Num(L, 1, what, "durability", 1561, 1, 32000);
    const double speed = Num(L, 1, what, "speed", 8, 0, 1000);
    const double damage = Num(L, 1, what, "damage", 3, 0, 1000);
    const int enchantability = (int)Num(L, 1, what, "enchantability", 10, 0, 1000);
    const int armourDurability = (int)Num(L, 1, what, "armor_durability", 33, 1, 2000);
    const double toughness = Num(L, 1, what, "toughness", 2, 0, 1000);
    int protection[4] = {3, 6, 8, 3};
    lua_getfield(L, 1, "armor");
    if (lua_istable(L, -1))
    {
        protection[0] = (int)Num(L, 2, what, "boots", 3, 0, 100);
        protection[1] = (int)Num(L, 2, what, "leggings", 6, 0, 100);
        protection[2] = (int)Num(L, 2, what, "chestplate", 8, 0, 100);
        protection[3] = (int)Num(L, 2, what, "helmet", 3, 0, 100);
    }
    else if (!lua_isnil(L, -1))
        luaL_error(L, "%s: \"armor\" is a table such as {helmet = 3, chestplate = 8, leggings = 6, boots = 3}", what);
    if (s_materials.count(MaterialKey(L, id)) != 0)
        luaL_error(L, "%s: \"%s\" is declared twice", what, id);

    GearMaterial* m = new GearMaterial();
    if (*repair != 0)
        m->repair = PcScripts::StateOf(L)->modId + "\n" + repair;
    m->texture = texture;
    m->level = level;
    m->durability = durability;
    m->speed = (float)speed;
    m->damage = (float)damage;
    m->enchantability = enchantability;
    m->armourDurability = armourDurability;
    m->toughness = (float)toughness;
    memcpy(m->protection, protection, sizeof(protection));
    s_materials[MaterialKey(L, id)] = m;
    return 0;
}

int LuaGear(lua_State* L)
{
    const char* what = "tumble.gear";
    Table(L);
    const char* id = Str(L, what, "id", 0);
    const char* kindName = Str(L, what, "kind", 0);
    const char* material = Str(L, what, "material", 0);
    const char* name = Str(L, what, "name", id);
    const char* texture = Str(L, what, "texture", id);
    const int kind = OneOf(L, what, "kind", kindName, kKinds);
    if (s_materials.count(MaterialKey(L, material)) == 0)
        luaL_error(L, "%s \"%s\": there is no material \"%s\" (tumble.material makes it)", what, id, material);
    if ((int)s_gear.size() >= kMaxGear)
        luaL_error(L, "%s: more than %d tools and armour pieces", what, kMaxGear);
    const wchar_t* sprite =
        PcModContentAddNativeTexture(PC_NATIVE_ATLAS_ITEMS, PcScripts::StateOf(L)->modId, texture);
    if (sprite == 0)
        luaL_error(L, "%s: a texture is a file name in textures/ without \".png\" (not \"%s\")", what, texture);
    if (!PcModContentAddNativeItem(PcScripts::StateOf(L)->modId, id, name, PC_NATIVE_TAB_TOOLS, s_make[s_gear.size()]))
        luaL_error(L, "%s: \"%s\" is not a valid id, or is declared twice", what, id);
    Gear gear = {kind, s_materials[MaterialKey(L, material)], sprite};
    s_gear.push_back(gear);
    return 0;
}

int LuaMiningLevel(lua_State* L)
{
    const char* what = "tumble.mining_level";
    Table(L);
    const char* block = Str(L, what, "block", 0);
    const int level = (int)Num(L, 1, what, "level", 3, 0, 3);
    Mining m = {Name(L, block), level};
    s_mining.push_back(m);
    return 0;
}

int LuaOre(lua_State* L)
{
    const char* what = "tumble.ore";
    static const char* const dimensions[] = {"overworld", "nether", "end", 0};
    static const char* const ground[] = {"stone", "netherrack", "end_stone"};
    static const int ids[] = {0, -1, 1};
    Table(L);
    const char* block = Str(L, what, "block", 0);
    const int d = OneOf(L, what, "dimension", Str(L, what, "dimension", "overworld"), dimensions);
    const char* in = Str(L, what, "replaces", ground[d]);
    const int tries = (int)Num(L, 1, what, "tries", 4, 1, 64);
    const int size = (int)Num(L, 1, what, "size", 4, 1, 64);
    const int minY = (int)Num(L, 1, what, "min_y", 1, 0, 255);
    const int maxY = (int)Num(L, 1, what, "max_y", 32, minY, 255);
    Ore ore = {Name(L, block), Name(L, in), ids[d], tries, size, minY, maxY, 0, 0};
    s_ores.push_back(ore);
    return 0;
}

int LuaFireproof(lua_State* L)
{
    Table(L);
    for (int i = 1; i <= (int)lua_rawlen(L, 1); ++i)
    {
        lua_rawgeti(L, 1, i);
        if (lua_type(L, -1) != LUA_TSTRING)
            luaL_error(L, "tumble.fireproof: a list of item names, such as {\"ruby\", \"ruby_sword\"}");
        s_fireproofNames.push_back(Name(L, lua_tostring(L, -1)));
        lua_pop(L, 1);
    }
    return 0;
}

int LuaUpgrade(lua_State* L)
{
    const char* what = "tumble.upgrade";
    Table(L);
    const char* from = Str(L, what, "from", 0);
    const char* with = Str(L, what, "with", 0);
    const char* to = Str(L, what, "to", 0);
    // The recipe itself is an ordinary one: content.recipe{result = to, group = "tools", ingredients = {from, with}}
    lua_getglobal(L, "content");
    lua_getfield(L, -1, "recipe");
    lua_newtable(L);
    lua_pushstring(L, to);
    lua_setfield(L, -2, "result");
    lua_pushstring(L, "tools");
    lua_setfield(L, -2, "group");
    lua_newtable(L);
    lua_pushstring(L, from);
    lua_rawseti(L, -2, 1);
    lua_pushstring(L, with);
    lua_rawseti(L, -2, 2);
    lua_setfield(L, -2, "ingredients");
    lua_call(L, 1, 0);
    UpgradeRule rule = {Name(L, from), Name(L, to)};
    s_upgradeRules.push_back(rule);
    return 0;
}

PcScripts::OpenApiFn s_openGameApi = 0;
void OpenApi(lua_State* L)
{
    static const luaL_Reg functions[] = {{"material", LuaMaterial},   {"gear", LuaGear},
                                         {"mining_level", LuaMiningLevel}, {"ore", LuaOre},
                                         {"fireproof", LuaFireproof}, {"upgrade", LuaUpgrade},
                                         {0, 0}};
    s_openGameApi(L);
    lua_newtable(L);
    PcScripts::SetFunctions(L, functions);
    lua_setglobal(L, "tumble");
}

// The game runs each content.lua through this one function.
bool (*s_runOnce)(PcScripts::Side, const PcMod&, PcScripts::OpenApiFn) = 0;
bool RunOnce(PcScripts::Side side, const PcMod& mod, PcScripts::OpenApiFn openApi)
{
    if (side != PcScripts::eSide_Content)
        return s_runOnce(side, mod, openApi);
    const size_t gear = s_gear.size(), mining = s_mining.size(), ores = s_ores.size(),
                 upgrades = s_upgradeRules.size(), fireproof = s_fireproofNames.size();
    s_openGameApi = openApi;
    const bool ok = s_runOnce(side, mod, OpenApi);
    if (!ok) // the game drops everything a failed script declared; so does Tumble
    {
        s_gear.erase(s_gear.begin() + gear, s_gear.end());
        s_mining.erase(s_mining.begin() + mining, s_mining.end());
        s_ores.erase(s_ores.begin() + ores, s_ores.end());
        s_upgradeRules.erase(s_upgradeRules.begin() + upgrades, s_upgradeRules.end());
        s_fireproofNames.erase(s_fireproofNames.begin() + fireproof, s_fireproofNames.end());
    }
    return ok;
}

// ---- Names to things, once the game has registered everything. As in content.lua, a name without a mod is
// the mod's own if it has one, else the game's.

template <class Registry> bool Find(Registry& registry, const Named& n, ResourceLocation* found)
{
    const std::string tries[2] = {n.mod + ":" + n.name, "minecraft:" + n.name};
    const bool full = n.name.find(':') != std::string::npos;
    for (int i = 0; i < (full ? 1 : 2); ++i)
    {
        *found = ResourceLocation(Wide(full ? n.name : tries[i]));
        if (registry.containsKey(*found))
            return true;
    }
    Log(n.mod + " names \"" + n.name + "\", which does not exist");
    return false;
}
Item* FindItem(const Named& n)
{
    ResourceLocation at(std::wstring(L"air"));
    return Find(Item::itemRegistry, n, &at) ? Item::itemRegistry.get(at) : 0;
}
Block* FindBlock(const Named& n)
{
    ResourceLocation at(std::wstring(L"air"));
    return Find(*Block::blockRegistry, n, &at) ? Block::blockRegistry->get(at) : 0;
}

void Resolve()
{
    for (std::map<std::string, GearMaterial*>::iterator it = s_materials.begin(); it != s_materials.end(); ++it)
    {
        GearMaterial* m = it->second;
        const size_t split = m->repair.find('\n');
        if (split != std::string::npos)
        {
            Named n = {m->repair.substr(0, split), m->repair.substr(split + 1)};
            m->repairItem = FindItem(n);
        }
        if (!m->texture.empty())
        {
            m->outer = new ResourceLocation(Wide("armor/" + m->texture + "_1"));
            m->inner = new ResourceLocation(Wide("armor/" + m->texture + "_2"));
        }
    }
    for (size_t i = 0; i < s_mining.size(); ++i)
        if (Block* b = FindBlock(s_mining[i].block))
            s_mineLevel[b] = s_mining[i].level;
    for (size_t i = 0; i < s_ores.size(); ++i)
    {
        s_ores[i].ore = FindBlock(s_ores[i].block);
        s_ores[i].replaces = FindBlock(s_ores[i].in);
    }
    for (size_t i = 0; i < s_upgradeRules.size(); ++i)
    {
        Item* from = FindItem(s_upgradeRules[i].from);
        Item* to = FindItem(s_upgradeRules[i].to);
        if (from == 0 || to == 0)
            continue;
        s_upgrades.insert(std::make_pair(from, to));
        s_upgradeFrom.insert(from);
        s_upgradeTo.insert(to);
    }
    for (size_t i = 0; i < s_fireproofNames.size(); ++i)
        if (Item* item = FindItem(s_fireproofNames[i]))
            s_fireproof.insert(item);
    char line[160];
    snprintf(line, sizeof(line), "%u materials, %u tools and armour, %u ores, %u upgrades, %u fireproof items",
             (unsigned)s_materials.size(), (unsigned)s_gear.size(), (unsigned)s_ores.size(),
             (unsigned)s_upgrades.size(), (unsigned)s_fireproof.size());
    Log(line);
}

// ---- Materials: repair item, what a pickaxe can mine, the picture of worn armour.

Item* (*s_tierItem)(const Item::Tier*) = 0;
Item* TierItem(const Item::Tier* self)
{
    std::map<const Item::Tier*, GearMaterial*>::const_iterator it = s_byTier.find(self);
    return it != s_byTier.end() ? it->second->repairItem : s_tierItem(self);
}

Item* (*s_materialItem)(const ArmorItem::ArmorMaterial*) = 0;
Item* MaterialItem(const ArmorItem::ArmorMaterial* self)
{
    std::map<const ArmorItem::ArmorMaterial*, GearMaterial*>::const_iterator it = s_byArmour.find(self);
    return it != s_byArmour.end() ? it->second->repairItem : s_materialItem(self);
}

bool (*s_canMine)(PickaxeItem*, const BlockState*) = 0;
bool CanMine(PickaxeItem* self, const BlockState* state)
{
    std::map<Block*, int>::const_iterator it = s_mineLevel.find(state->getBlock());
    return it != s_mineLevel.end() ? self->getTier()->getLevel() >= it->second : s_canMine(self, state);
}

ResourceLocation* (*s_armorTexture)(AbstractArmorLayer*, ArmorItem*, bool, bool) = 0;
ResourceLocation* ArmorTexture(AbstractArmorLayer* self, ArmorItem* armor, bool inner, bool overlay)
{
    std::map<const ArmorItem::ArmorMaterial*, GearMaterial*>::const_iterator it =
        s_byArmour.find(armor->getMaterial());
    if (it != s_byArmour.end() && it->second->outer != 0 && !overlay)
        return inner ? it->second->inner : it->second->outer;
    return s_armorTexture(self, armor, inner, overlay);
}

// ---- Upgrades keep what the old piece had: enchantments, name, repair cost and wear.

void CarryOver(const not_null_ptr<ItemInstance>& from, const not_null_ptr<ItemInstance>& to)
{
    CompoundTag* tag = from->getTag();
    to->setTag(tag != 0 ? tag->copy() : 0);
    to->setAuxValue(from->getDamageValue());
}

// Crafting grids (the classic crafting screens) hand the recipe the real items.
not_null_ptr<ItemInstance> (*s_assemble)(ShapelessRecipe*, boost::shared_ptr<CraftingContainer>) = 0;
not_null_ptr<ItemInstance> Assemble(ShapelessRecipe* self, boost::shared_ptr<CraftingContainer> grid)
{
    not_null_ptr<ItemInstance> result = s_assemble(self, grid);
    if (!grid || result->isEmpty() || s_upgradeTo.count(result->getItem()) == 0)
        return result;
    for (unsigned int i = 0; i < grid->getContainerSize(); ++i)
    {
        not_null_ptr<ItemInstance> in = grid->getItem(i);
        if (!in->isEmpty() && s_upgrades.count(std::make_pair(in->getItem(), result->getItem())) != 0)
        {
            CarryOver(in, result);
            break;
        }
    }
    return result;
}

// The console crafting list only names a recipe, so compare the inventory before and after.
struct Upgrade
{
    boost::shared_ptr<Player> player;
    std::vector<std::pair<unsigned int, not_null_ptr<ItemInstance> > > olds, copies;
    std::set<ItemInstance*> had;

    explicit Upgrade(boost::shared_ptr<Player> p) : player(p)
    {
        for (unsigned int i = 0; i < player->mInventory->getContainerSize(); ++i)
        {
            not_null_ptr<ItemInstance> in = player->mInventory->getItem(i);
            if (in->isEmpty())
                continue;
            if (s_upgradeFrom.count(in->getItem()) != 0)
            {
                olds.push_back(std::make_pair(i, in));
                copies.push_back(std::make_pair(i, in->copy()));
            }
            if (s_upgradeTo.count(in->getItem()) != 0)
                had.insert(&*in);
        }
    }
    void Finish()
    {
        for (unsigned int i = 0; i < player->mInventory->getContainerSize(); ++i)
        {
            not_null_ptr<ItemInstance> out = player->mInventory->getItem(i);
            if (out->isEmpty() || had.count(&*out) != 0 || s_upgradeTo.count(out->getItem()) == 0)
                continue;
            for (size_t d = 0; d < olds.size(); ++d)
            {
                not_null_ptr<ItemInstance> now = player->mInventory->getItem(olds[d].first);
                const bool used = &*now != &*olds[d].second || now->isEmpty();
                if (used && s_upgrades.count(std::make_pair(copies[d].second->getItem(), out->getItem())) != 0)
                {
                    CarryOver(copies[d].second, out);
                    olds.erase(olds.begin() + d);
                    copies.erase(copies.begin() + d);
                    break;
                }
            }
        }
    }
};

not_null_ptr<ItemInstance> (*s_craft)(GameMode*, int, int, boost::shared_ptr<Player>) = 0;
not_null_ptr<ItemInstance> Craft(GameMode* self, int recipe, int category, boost::shared_ptr<Player> player)
{
    Upgrade upgrade(player);
    not_null_ptr<ItemInstance> result = s_craft(self, recipe, category, player);
    upgrade.Finish();
    return result;
}

boost::shared_ptr<ItemInstance> (*s_craftStack)(GameMode*, std::vector<std::pair<int, int> >&, int,
                                                boost::shared_ptr<Player>) = 0;
boost::shared_ptr<ItemInstance> CraftStack(GameMode* self, std::vector<std::pair<int, int> >& stack, int category,
                                           boost::shared_ptr<Player> player)
{
    Upgrade upgrade(player);
    boost::shared_ptr<ItemInstance> result = s_craftStack(self, stack, category, player);
    upgrade.Finish();
    return result;
}

// ---- Fireproof items do not burn when dropped, and float up in lava.

bool Fireproof(ItemEntity* self)
{
    not_null_ptr<ItemInstance> in = self->getItem();
    return !in->isEmpty() && s_fireproof.count(in->getItem()) != 0;
}

bool (*s_hurtDrop)(ItemEntity*, const DamageSource*, float) = 0;
bool HurtDrop(ItemEntity* self, const DamageSource* source, float damage)
{
    if (source->isFire() && Fireproof(self))
        return false;
    return s_hurtDrop(self, source, damage);
}

void (*s_tickDrop)(ItemEntity*) = 0;
void TickDrop(ItemEntity* self)
{
    const bool fireproof = Fireproof(self);
    if (fireproof)
        self->mFireImmune = true;
    s_tickDrop(self);
    if (fireproof && self->isInLava())
        self->mYd = 0.06;
}

// ---- Ores.

// shortcut: only chunks generated after a mod is installed get its ores, and a vein stays inside its chunk.
void Decorated(void* level, int chunkX, int chunkZ, int dimension, void*)
{
    Level* lvl = static_cast<Level*>(level);
    for (size_t o = 0; o < s_ores.size(); ++o)
    {
        const Ore& ore = s_ores[o];
        if (ore.dimension != dimension || ore.ore == 0 || ore.replaces == 0)
            continue;
        for (int t = 0; t < ore.tries; ++t)
        {
            int x = rand() % 16, z = rand() % 16, y = ore.minY + rand() % (ore.maxY - ore.minY + 1);
            for (int n = 0; n < ore.size; ++n)
            {
                const BlockPos pos(chunkX * 16 + x, y, chunkZ * 16 + z);
                if (lvl->getBlockState(pos)->getBlock() == ore.replaces)
                    lvl->setBlock(pos, ore.ore->defaultBlockState(), 2, false);
                int* const axis[3] = {&x, &y, &z};
                const int a = rand() % 3;
                *axis[a] += rand() % 2 * 2 - 1;
                x &= 15;
                z &= 15;
                y = y < ore.minY ? ore.minY : y > ore.maxY ? ore.maxY : y;
            }
        }
    }
}

// ---- Joining. Players and host must have the same mods that change gameplay, and the game counts every mod
// with a DLL as one. While no other mod uses Tumble it changes nothing, so it takes itself off that list; when one
// does, it stays on, because both sides then need it.
void LeaveJoinCheckIfUnused()
{
    if (!s_gear.empty() || !s_mining.empty() || !s_ores.empty() || !s_upgradeRules.empty()
        || !s_fireproofNames.empty())
        return;
    const std::vector<PcMod>& mods = PcModsLoaded();
    for (size_t i = 0; i < mods.size(); ++i)
        if (mods[i].directory == s_host->modDirectory)
            const_cast<PcMod&>(mods[i]).gameplayFiles = 0;
    PcContentInitialise(); // makes the list again
}

// ---- The Mods menu. Turning a mod off renames its mod.json to mod.json.off, which the game then skips.

struct Entry
{
    std::string directory;
    std::wstring name;
    bool loaded, self;
    std::wstring details;
    int title;
};
std::vector<Entry> s_entries;
int s_screen = 0, s_turnOn = 0, s_turnOff = 0;

bool Exists(const std::string& path)
{
    struct stat st;
    return stat(path.c_str(), &st) == 0;
}

// Only for mods that are off: the game reads the others' mod.json itself.
std::string ReadName(const std::string& path, const std::string& fallback)
{
    char text[4096];
    FILE* f = fopen(path.c_str(), "rb");
    if (f == 0)
        return fallback;
    text[fread(text, 1, sizeof(text) - 1, f)] = 0;
    fclose(f);
    const char* at = strstr(text, "\"name\"");
    at = at != 0 ? strchr(at + 6, '"') : 0;
    const char* end = at != 0 ? strchr(at + 1, '"') : 0;
    return end != 0 && end > at + 1 ? std::string(at + 1, end) : fallback;
}

void AddEntry(const std::string& directory, const std::string& name, const std::string& details, bool loaded)
{
    Entry e;
    e.directory = directory;
    e.name = Wide(name);
    e.loaded = loaded;
    e.self = loaded && directory == s_host->modDirectory;
    e.title = PcModContentAddName(name.c_str());
    e.details = Wide(details);
    for (size_t i = e.details.size(); i > 0; --i) // the message box formats its text
        if (e.details[i - 1] == L'%')
            e.details.insert(i, 1, L'%');
    s_entries.push_back(e);
}

void ListMods()
{
    const std::vector<PcMod>& mods = PcModsLoaded();
    std::set<std::string> roots;
    for (size_t i = 0; i < mods.size(); ++i)
    {
        const PcMod& m = mods[i];
        std::string details = m.description;
        std::string by;
        for (size_t a = 0; a < m.authors.size(); ++a)
            by += (a != 0 ? ", " : "By ") + m.authors[a];
        if (!by.empty())
            details += (details.empty() ? "" : " ") + by + ".";
        if (m.gameplayFiles != 0)
            details += std::string(details.empty() ? "" : " ") + "You can only join games that have it too.";
        AddEntry(m.directory, m.version.empty() ? m.name : m.name + " " + m.version, details, true);
        roots.insert(m.directory.substr(0, m.directory.rfind('/')));
    }
    for (std::set<std::string>::iterator root = roots.begin(); root != roots.end(); ++root)
    {
        DIR* dir = opendir(root->c_str());
        if (dir == 0)
            continue;
        while (dirent* d = readdir(dir))
        {
            const std::string folder = *root + "/" + d->d_name;
            if (!Exists(folder + "/mod.json") && Exists(folder + "/mod.json.off"))
                AddEntry(folder, ReadName(folder + "/mod.json.off", d->d_name), "", false);
        }
        closedir(dir);
    }
}

bool IsOn(const Entry& e) { return Exists(e.directory + "/mod.json"); }

std::wstring Label(const Entry& e)
{
    const bool on = IsOn(e);
    if (on == e.loaded)
        return on ? e.name : e.name + L" (off)";
    return e.name + (on ? L" (on after restart)" : L" (off after restart)");
}

class ModsScreen : public UIScene
{
public:
    ModsScreen(int pad, UILayer* layer) : UIScene(pad, layer), mPressed(0)
    {
        s_open = this;
        initialiseMovie();
        mList.init(0);
        Fill();
        gConsoleUIController.TouchBoxRebuild(this);
    }
    virtual ~ModsScreen()
    {
        if (s_open == this)
            s_open = 0;
    }
    // The How to Play list, with the mods in it.
    virtual std::wstring getMoviePath()
    {
        return gApp.GetLocalPlayerCount() > 1 ? L"HowToPlayMenuSplit" : L"HowToPlayMenu";
    }
    virtual unsigned int mapElementsAndNames()
    {
        mList.setupControl(this, m_movie->getRootNode(), "HowToList");
        m_controls.push_back(&mList);
        return 1;
    }
    // Not s_screen: the game keeps touch areas in a table with a row for each of its own screens only.
    virtual int getSceneType() { return EUIScene_HowToPlayMenu; }
    virtual void updateTooltips()
    {
        gConsoleUIController.SetTooltips(m_playerId, IDS_TOOLTIPS_SELECT, IDS_TOOLTIPS_BACK, -1, -1, -1, -1, -1, -1,
                                         -1, -1, -1, -1, -1, -1, -1, -1, false, false);
    }
    virtual void updateComponents()
    {
        const bool inMenus = Minecraft::GetInstance()->mLevel == NULL;
        m_layer->showComponent(m_playerId, EUIScene_Panorama, inMenus);
        m_layer->showComponent(m_playerId, EUIScene_Logo, inMenus || gApp.GetLocalPlayerCount() == 1);
    }
    virtual void handleReload()
    {
        Fill();
        mList.setCurrentSelection(mPressed, false, true);
        gConsoleUIController.TouchBoxRebuild(this);
    }
    virtual void handleInput(int, int action, bool repeat, bool pressed, bool released, bool&)
    {
        gConsoleUIController.AnimateKeyPress(m_playerId, action, repeat, pressed, released);
        switch (action)
        {
        case EControllerActions_MenuCancel:
            if (pressed)
                navigateBack();
            break;
        case EControllerActions_MenuUp:
        case EControllerActions_MenuDown:
        case EControllerActions_MenuPageUp:
        case EControllerActions_MenuPageDown:
        case EControllerActions_MenuOk:
            sendInputToMovie(action, repeat, pressed, released);
            break;
        }
    }
    virtual void handlePress(int, int item)
    {
        if (item < 0 || item >= (int)s_entries.size())
            return;
        mPressed = item;
        const Entry& e = s_entries[item];
        const bool on = IsOn(e);
        // The message box keeps these pointers.
        static std::wstring text;
        static int buttons[2];
        text = e.details;
        if (!e.self)
        {
            text += text.empty() ? L"" : L" ";
            text += on ? L"If you turn it off, its blocks and items disappear from worlds you open without it."
                       : L"This mod is off.";
            text += L" Changes happen when you restart the game.";
        }
        // Tumble can not turn itself off: this menu would be gone too.
        buttons[0] = e.self ? IDS_CONFIRM_OK : on ? s_turnOff : s_turnOn;
        buttons[1] = IDS_CONFIRM_CANCEL;
        gConsoleUIController.PlayUISFX(SoundEvents::UI_PRESS);
        gConsoleUIController.RequestAlertMessage(e.title, e.title, buttons, e.self ? 1 : 2, m_playerId, Answered,
                                                 reinterpret_cast<void*>((size_t)item), &text[0], true);
    }

private:
    void Fill()
    {
        for (size_t i = 0; i < s_entries.size(); ++i)
            mList.addItem(Label(s_entries[i]), (int)i);
    }
    static int Answered(void* item, int, C4JStorage::EMessageResult result)
    {
        const size_t i = reinterpret_cast<size_t>(item);
        const Entry& e = s_entries[i];
        if (result != C4JStorage::EMessageResult_Accept || e.self)
            return 0;
        const std::string on = e.directory + "/mod.json", off = on + ".off";
        const bool wasOn = IsOn(e);
        if (rename(wasOn ? on.c_str() : off.c_str(), wasOn ? off.c_str() : on.c_str()) != 0)
            Log("could not rename " + (wasOn ? on : off));
        if (s_open != 0)
            s_open->mList.setButtonLabel((int)i, Label(e));
        return 0;
    }

    static ModsScreen* s_open;
    UIControl_ButtonList mList;
    int mPressed;
};
ModsScreen* ModsScreen::s_open = 0;

void* MakeModsScreen(int pad, void*, void* layer) { return new ModsScreen(pad, static_cast<UILayer*>(layer)); }

// Help & Options has a sixth button (Reinstall Content) that it always removes: keep it, as Mods.
const int kModsButton = 5;
struct ControlName : UIControl
{
    static const std::string& Of(UIControl* c) { return c->*(&ControlName::m_name); }
};

void (*s_removeControl)(UIScene*, UIControl_Base*, bool) = 0;
void RemoveControl(UIScene* self, UIControl_Base* control, bool destroy)
{
    if (self->getSceneType() == EUIScene_HelpAndOptionsMenu && ControlName::Of(control) == "Button6")
        static_cast<UIControl_Button*>(control)->init(UIString(L"Mods"), kModsButton);
    else
        s_removeControl(self, control, destroy);
}

struct SceneOf : UIScene
{
    static int Player(UIScene* s) { return s->*(&SceneOf::m_playerId); }
};

void (*s_helpPress)(UIScene_HelpAndOptionsMenu*, int, int) = 0;
void HelpPress(UIScene_HelpAndOptionsMenu* self, int control, int child)
{
    if (control == kModsButton)
        gConsoleUIController.NavigateToScene(SceneOf::Player(self), (EUIScene)s_screen, NULL, EUILayer_Scene,
                                             EUIGroup_PlayerDefault);
    else
        s_helpPress(self, control, child);
}

// The game turns each texture's place in the sheet into whole pixels by cutting off the fraction. With the rows mods add,
// 160 can come out as 159.9999, and that texture is one pixel off: go a hair over, the exact place is worked out next.
void (*s_addModSprites)(TextureAtlas*) = 0;
void AddModSprites(TextureAtlas* self)
{
    s_addModSprites(self);
    for (boost::unordered_map<std::wstring, TextureAtlasSprite*>::iterator it = self->mSprites.begin();
         it != self->mSprites.end(); ++it)
    {
        it->second->mV0 += 0.00001f;
        it->second->mV1 += 0.00001f;
    }
}

// Item icons are shapes made once for the sheets' own height (39 and 18 rows; 34 and 17 without the 1.14 update). In the
// taller sheets mods make, they reach into the texture below: squeeze them back. Set from scratch, so two mods can do it.
struct Icon { float u, v, scale; } s_icon = {0.0f, 0.0f, 0.0f}; // scale 0: not drawing one
unsigned long long (*s_renderItem3D)(ItemInHandRenderer*, Tesselator*, float, float, float, float, int, int, float,
                                     ItemInHandRenderer::eItemRenderMode);
unsigned long long RenderItem3D(ItemInHandRenderer* self, Tesselator* t, float u0, float v0, float u1, float v1, int width,
                                int height, float depth, ItemInHandRenderer::eItemRenderMode mode)
{
    const bool blocks = mode == ItemInHandRenderer::ITEM_RENDER_MODE_NONE || mode == ItemInHandRenderer::ITEM_RENDER_MODE_GUI;
    const bool items = mode == ItemInHandRenderer::ITEM_RENDER_MODE_3D || mode == ItemInHandRenderer::ITEM_RENDER_MODE_FLAT;
    if ((blocks || items) && height > 0)
    {
        const int rows = PcUpdate114Enabled() ? (blocks ? 39 : 18) : (blocks ? 34 : 17);
        s_icon.u = u0;
        s_icon.v = v0;
        s_icon.scale = rows * (width / 16) / (float)height;
    }
    const unsigned long long result = s_renderItem3D(self, t, u0, v0, u1, v1, width, height, depth, mode);
    s_icon.scale = 0.0f;
    return result;
}

void (*s_callList)(int);
void CallList(int list)
{
    if (s_icon.scale != 0.0f) // between the game's own translate and the shape, in the texture matrix
    {
        GlStateManager::loadIdentity();
        GlStateManager::translatef(s_icon.u, s_icon.v, 0.0f);
        GlStateManager::scalef(1.0f, s_icon.scale, 1.0f);
    }
    s_callList(list);
}
}


extern "C" __declspec(dllexport) int PcNativeModRegister(const PcNativeRegister* reg)
{
    FillMake<0, kMaxGear>::Run();
    const struct
    {
        const char* name;
        void* replacement;
        void* original;
    } hooks[] = {
        {"PcScripts::RunOnce", (void*)&RunOnce, &s_runOnce},
        {"Item::Tier::getTierItem() const", (void*)&TierItem, &s_tierItem},
        {"ArmorItem::ArmorMaterial::getTierItem() const", (void*)&MaterialItem, &s_materialItem},
        {"PickaxeItem::canDestroySpecial", (void*)&CanMine, &s_canMine},
        {"AbstractArmorLayer::getArmorLocation", (void*)&ArmorTexture, &s_armorTexture},
        {"ShapelessRecipe::assemble", (void*)&Assemble, &s_assemble},
        {"GameMode::handleCraftItem", (void*)&Craft, &s_craft},
        {"GameMode::handleStackedCraftItem", (void*)&CraftStack, &s_craftStack},
        {"ItemEntity::hurt", (void*)&HurtDrop, &s_hurtDrop},
        {"ItemEntity::tick", (void*)&TickDrop, &s_tickDrop},
        {"UIScene::removeControl", (void*)&RemoveControl, &s_removeControl},
        {"UIScene_HelpAndOptionsMenu::handlePress", (void*)&HelpPress, &s_helpPress},
        {"TextureAtlas::AddModSprites", (void*)&AddModSprites, &s_addModSprites},
        {"ItemInHandRenderer::renderItem3D", (void*)&RenderItem3D, &s_renderItem3D},
        {"GlStateManager::callList", (void*)&CallList, &s_callList},
    };
    for (size_t i = 0; i < sizeof(hooks) / sizeof(hooks[0]); ++i)
        if (!reg->hookFunction(hooks[i].name, hooks[i].replacement, static_cast<void**>(hooks[i].original)))
            return 1; // the log has the reason; half a Tumble would break the mods that use it
    return 0;
}

PC_NATIVE_MOD_RECORD
{
    s_host = host;
    LeaveJoinCheckIfUnused();
    Resolve();
    host->onChunkDecorated(Decorated, 0);
    s_turnOn = PcModContentAddName("Turn on");
    s_turnOff = PcModContentAddName("Turn off");
    ListMods();
    s_screen = host->addScreen(MakeModsScreen, 0);
    return 0;
}
