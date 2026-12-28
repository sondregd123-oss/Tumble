// Test build only (EXTRA=-DTUMBLE_TEST): run a creative world with Netherite installed; the log gets one
// "check" line per feature, each ending in ok or FAILED.
#include "game/item/Recipe.hpp"
#include "game/item/Recipes.hpp"
#include "game/network/ServerGamePacketListenerImpl.hpp"
#include "game/server/MinecraftServer.hpp"
#include "game/server/ServerLevel.hpp"
#include "game/server/ServerPlayer.hpp"
#include "game/server/ServerPlayerGameMode.hpp"
#include "game/world/block/Blocks.hpp"
#include "game/world/generation/MultiplayerLocalPlayer.hpp"
#include "game/world/generation/PlayerList.hpp"

namespace
{
int s_ticks = 0;
boost::shared_ptr<ItemEntity> s_dropNew, s_dropOld;

void Check(const char* what, bool ok) { Log(std::string("check ") + what + (ok ? ": ok" : ": FAILED")); }
Item* I(const wchar_t* name) { return Item::itemRegistry.get(ResourceLocation(std::wstring(name))); }
Block* B(const wchar_t* name) { return Block::blockRegistry->get(ResourceLocation(std::wstring(name))); }

void GiveUpgrade(Inventory* inv)
{
    for (unsigned int i = 0; i < 36; ++i)
        inv->removeItem(i, 64);
    boost::shared_ptr<ItemInstance> old(new ItemInstance(I(L"minecraft:diamond_sword"), 1, 100));
    CompoundTag* tag = new CompoundTag();
    tag->putInt(L"RepairCost", 7);
    old->setTag(tag);
    inv->add(not_null_ptr<ItemInstance>(old));
    inv->add(not_null_ptr<ItemInstance>(new ItemInstance(I(L"netherite:netherite_ingot"), 1, 0)));
}
bool Upgraded(Inventory* inv)
{
    for (unsigned int i = 0; i < 36; ++i)
    {
        not_null_ptr<ItemInstance> in = inv->getItem(i);
        if (!in->isEmpty() && in->getItem() == I(L"netherite:netherite_sword"))
            return in->getDamageValue() == 100 && in->getTag() != 0;
    }
    return false;
}

void TestTick(void*)
{
    ++s_ticks;
    if (gMinecraftServer == 0 || gMinecraftServer->getPlayers()->getPlayers()->empty())
        return;
    boost::shared_ptr<ServerPlayer> p = (*gMinecraftServer->getPlayers()->getPlayers())[0];
    Inventory* inv = p->mInventory.get();
    Level* lvl = p->mLevel;
    const BlockPos at((int)p->mX + 6, (int)p->mY + 8, (int)p->mZ);
    if (s_ticks == 100)
    {
        PickaxeItem* diamond = static_cast<PickaxeItem*>(I(L"minecraft:diamond_pickaxe"));
        PickaxeItem* iron = static_cast<PickaxeItem*>(I(L"minecraft:iron_pickaxe"));
        PickaxeItem* ours = static_cast<PickaxeItem*>(I(L"netherite:netherite_pickaxe"));
        const BlockState* debris = B(L"netherite:ancient_debris")->defaultBlockState();
        Check("mining level", diamond->canDestroySpecial(debris) && ours->canDestroySpecial(debris)
                                  && ours->canDestroySpecial(Blocks::obsidian->defaultBlockState())
                                  && !iron->canDestroySpecial(debris));
        Check("repair item", ours->getTier()->getTierItem() == I(L"netherite:netherite_ingot"));
        Check("vanilla repair item", diamond->getTier()->getTierItem() == I(L"minecraft:diamond"));
        Check("durability", ours->getMaxDamage() == 2031);
    }
    if (s_ticks == 110)
    {
        GiveUpgrade(inv);
        std::vector<int> slots;
        slots.push_back(0);
        slots.push_back(1);
        p->mGameMode->handleCustomCraftItem(slots, p);
        Check("upgrade in a crafting grid", Upgraded(inv));
    }
    if (s_ticks == 120)
    {
        GiveUpgrade(inv);
        Recipes* all = Recipes::getInstance();
        const int n = (int)all->getRecipes(Recipes::eRecipeCategory_Crafting)->size();
        Recipe::INGREDIENTS_REQUIRED* in = all->getRecipeIngredientsArray(Recipes::eRecipeCategory_Crafting);
        for (int r = 0; r < n; ++r)
        {
            if (in[r].recipe == 0)
                continue;
            not_null_ptr<ItemInstance> made = in[r].recipe->assemble(boost::shared_ptr<CraftingContainer>());
            if (!made->isEmpty() && made->getItem() == I(L"netherite:netherite_sword"))
            {
                p->mGameMode->handleCraftItem(r, Recipes::eRecipeCategory_Crafting, p);
                break;
            }
        }
        Check("upgrade in the crafting list", Upgraded(inv));
    }
    if (s_ticks == 130)
    {
        for (int x = -1; x <= 1; ++x)
            for (int z = -1; z <= 1; ++z)
                for (int y = -1; y <= 1; ++y)
                    lvl->setBlock(BlockPos(at.x + x, at.y + y, at.z + z),
                                  (x || z || y < 0 ? Blocks::stone : Blocks::lava)->defaultBlockState(), 2, false);
        s_dropNew.reset(new ItemEntity(lvl, at.x + 0.5, at.y + 0.1, at.z + 0.5, not_null_ptr<ItemInstance>(
            new ItemInstance(I(L"netherite:netherite_ingot"), 1, 0))));
        s_dropOld.reset(new ItemEntity(lvl, at.x + 0.5, at.y + 0.1, at.z + 0.5, not_null_ptr<ItemInstance>(
            new ItemInstance(I(L"minecraft:diamond_sword"), 1, 0))));
        lvl->addEntity(s_dropNew);
        lvl->addEntity(s_dropOld);
        const EquipmentSlot* slots[4] = {EquipmentSlot::HEAD, EquipmentSlot::CHEST, EquipmentSlot::LEGS,
                                         EquipmentSlot::FEET};
        const wchar_t* const worn[4] = {L"netherite:netherite_helmet", L"netherite:netherite_chestplate",
                                        L"netherite:netherite_leggings", L"netherite:netherite_boots"};
        for (int i = 0; i < 4; ++i)
            p->setItemSlot(slots[i], not_null_ptr<ItemInstance>(new ItemInstance(I(worn[i]), 1, 0)));
        const wchar_t* const bar[] = {L"pickaxe", L"axe", L"shovel", L"hoe", L"scrap", L"ingot", L"block"};
        for (int i = 0; i < 7; ++i)
            inv->add(not_null_ptr<ItemInstance>(
                new ItemInstance(I((std::wstring(L"netherite:netherite_") + bar[i]).c_str()), 1, 0)));
        inv->add(not_null_ptr<ItemInstance>(new ItemInstance(B(L"netherite:ancient_debris"), 1)));
    }
    if (s_ticks == 220)
        Check("fireproof", !s_dropNew->mRemoved && s_dropOld->mRemoved);
    if (s_ticks == 230) // through a real portal: the game needs one to find the way
    {
        const int bx = (int)p->mX, by = (int)p->mY + 1, bz = (int)p->mZ;
        for (int x = -1; x <= 2; ++x)
            for (int y = -1; y <= 3; ++y)
                lvl->setBlock(BlockPos(bx + x, by + y, bz),
                              (x == -1 || x == 2 || y == -1 || y == 3 ? Blocks::obsidian : (Block*)Blocks::portal)
                                  ->defaultBlockState(), 2, false);
        p->mConnection->teleport(bx + 0.5, by, bz + 0.5, 0.0f, 0.0f, true, true);
    }
    if (s_ticks == 560)
    {
        int found = 0;
        for (int x = -48; x <= 48; ++x)
            for (int z = -48; z <= 48; ++z)
                for (int y = 8; y <= 22; ++y)
                    found += lvl->getBlockState(BlockPos((int)p->mX + x, y, (int)p->mZ + z))->getBlock()
                             == B(L"netherite:ancient_debris");
        char line[64];
        snprintf(line, sizeof(line), "nether ore (%d in dimension %d)", found, p->mDimension);
        Check(line, p->mDimension == -1 && found > 0);
    }
}
void TestFrame(void*)
{
    if (Minecraft::GetInstance() != 0 && s_ticks > 130 && Minecraft::GetInstance()->mLocalPlayers[0])
        Minecraft::GetInstance()->mLocalPlayers[0]->SetThirdPersonView(2);
}
void StartTest()
{
    s_host->onHostTick(TestTick, 0);
    s_host->onFrame(TestFrame, 0);
}
}
