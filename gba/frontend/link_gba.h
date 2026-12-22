// LINK CABLE (SETTINGS): a second GBA game run beside the first, the two joined by a link cable, as two
// GBAs with a cable between them, so they can trade and battle at a Pokemon Center's Cable Club. mGBA's
// own link (its lockstep coordinator, as its Multiplayer window uses), but both games in this one
// program: each runs a little in turn, and one that has got ahead of the other waits (its user's sleep)
// until the other catches up (wake). The second game keeps its own save; its sound is off; its picture
// is the GBA's own, 240 x 160.
#pragma once
#include <mgba/core/core.h>
#include <mgba/core/config.h>
#include <mgba/core/lockstep.h>
#include <mgba/internal/gba/gba.h>
#include <mgba/internal/gba/sio/lockstep.h>
#include <mgba-util/audio-buffer.h>
#include <mgba-util/vfs.h>
#include <fcntl.h>
#include <string>
#include <vector>

namespace GbaLink
{
struct Link
{
    struct User
    {
        struct mLockstepUser d;
        Link* link = nullptr;
        int who = 0;
    };
    bool on = false;
    bool controlP2 = false;     // (the buttons play the second game)
    std::string name;           // (the second game's)
    std::vector<uint32_t> video; // (its picture, 240 x 160)
    struct mCore* main = nullptr;
    struct mCore* other = nullptr;
    struct GBASIOLockstepCoordinator coord;
    struct GBASIOLockstepDriver drv[2];
    User user[2];
    bool asleep[2] = { false, false };
    std::vector<uint8_t> rom; // (the second game's ROM: the core reads it from here)

    static void Sleep(struct mLockstepUser* u) { User* s = (User*)u; s->link->asleep[s->who] = true; }
    static void Wake(struct mLockstepUser* u) { User* s = (User*)u; s->link->asleep[s->who] = false; }
    static int RequestedId(struct mLockstepUser* u) { return ((User*)u)->who; }
    static void IdChanged(struct mLockstepUser*, int) {}

    bool Start(struct mCore* mainCore, const std::vector<uint8_t>& romBytes, const std::string& savePath, const std::string& gameName, std::string& error)
    {
        if (on || !mainCore) { error = "THE CABLE IS ALREADY IN"; return false; }
        rom = romBytes;
        other = mCoreCreate(mPLATFORM_GBA);
        if (!other || !other->init(other)) { error = "CAN'T START THE SECOND GAME"; other = nullptr; return false; }
        mCoreInitConfig(other, nullptr);
        struct mCoreOptions opts{};
        opts.useBios = false;
        opts.skipBios = true;
        opts.volume = 0;
        opts.sampleRate = 48000;
        opts.audioBuffers = 4096;
        mCoreConfigLoadDefaults(&other->config, &opts);
        mCoreConfigSetDefaultValue(&other->config, "idleOptimization", "detect");
        mCoreLoadForeignConfig(other, &other->config); // (not the mGBA program's config.ini: main.cpp)
        video.assign(240 * 160, 0xFF000000u);
        other->setVideoBuffer(other, video.data(), 240);
        other->setAudioBufferSize(other, 4096);
        struct VFile* vf = VFileMemChunk(rom.data(), rom.size());
        if (!vf || !other->loadROM(other, vf)) { error = "CAN'T LOAD THE SECOND GAME"; other->deinit(other); other = nullptr; return false; }
        if (struct VFile* sv = VFileOpen(savePath.c_str(), O_CREAT | O_RDWR)) other->loadSave(other, sv);
        other->reset(other);
        main = mainCore;
        GBASIOLockstepCoordinatorInit(&coord);
        struct mCore* cores[2] = { main, other };
        for (int i = 0; i < 2; i++)
        {
            user[i].link = this;
            user[i].who = i;
            user[i].d.sleep = Sleep;
            user[i].d.wake = Wake;
            user[i].d.requestedId = RequestedId;
            user[i].d.playerIdChanged = IdChanged;
            asleep[i] = false;
            GBASIOLockstepDriverCreate(&drv[i], &user[i].d);
        }
        for (int i = 0; i < 2; i++)
        {
            GBASIOLockstepCoordinatorAttach(&coord, &drv[i]);
            cores[i]->setPeripheral(cores[i], mPERIPH_GBA_LINK_PORT, &drv[i].d);
        }
        name = gameName;
        controlP2 = false;
        on = true;
        fprintf(stderr, "[link] %s joined by a cable (%d attached)\n", gameName.c_str(), (int)GBASIOLockstepCoordinatorAttached(&coord));
        return true;
    }
    // One frame of the first game (its keys already set), the second running beside it.
    void RunFrame(uint16_t keys)
    {
        if (!on) { main->runFrame(main); return; }
        if (controlP2) { main->setKeys(main, 0); other->setKeys(other, keys); }
        else other->setKeys(other, 0);
        const uint32_t start = main->frameCounter(main);
        for (int turns = 0; main->frameCounter(main) == start && turns < 400000; turns++)
        {
            bool ran = false;
            if (!asleep[0]) { main->runLoop(main); ran = true; }
            if (!asleep[1]) { other->runLoop(other); ran = true; }
            if (!ran) asleep[0] = asleep[1] = false; // (both waiting on the other: let them go)
        }
        if (struct mAudioBuffer* b = other->getAudioBuffer(other)) mAudioBufferClear(b);
    }
    // The cable out: the second game's save finished if it was writing one, then the game stopped
    // (which writes its save out).
    void Stop()
    {
        if (!on) return;
        struct GBA* gba = (struct GBA*)other->board;
        other->setKeys(other, 0);
        for (int i = 0; i < 300 && gba->memory.savedata.dirty; i++) other->runFrame(other);
        struct mCore* cores[2] = { main, other };
        for (int i = 0; i < 2; i++)
        {
            cores[i]->setPeripheral(cores[i], mPERIPH_GBA_LINK_PORT, nullptr);
            GBASIOLockstepCoordinatorDetach(&coord, &drv[i]);
        }
        GBASIOLockstepCoordinatorDeinit(&coord);
        other->deinit(other);
        other = nullptr;
        main = nullptr;
        on = false;
        controlP2 = false;
        rom.clear();
        fprintf(stderr, "[link] the cable is out\n");
    }
};
}
