#include "NDSCart.h"
#include "ds_hack_profiles.h"
#include <cassert>
#include <vector>
#include <cstring>
#include <cstdlib>
namespace Host {
    bool StopRequested = false;
    int LogLevel = 0;
    std::vector<uint8_t> saved;
    void SaveDirty(const uint8_t* data, uint32_t len) { saved.assign(data, data + len); }
}
namespace melonDS {
    class ARMv5;
    // This is a cartridge test: executing a CPU is an unexpected test failure.
    bool RecompRun(ARMv5*) { std::abort(); }
}
int main() {
    std::vector<melonDS::u8> rom(0x10000);
    std::memcpy(rom.data(), "POKEMON B2", 10);
    std::memcpy(rom.data() + 12, "IMWE", 4);
    uint32_t offset = 0x8000, entry = 0x02004000;
    std::memcpy(rom.data()+0x20, &offset, 4);
    std::memcpy(rom.data()+0x24, &entry, 4);
    std::memcpy(rom.data()+0x28, &entry, 4);
    auto original = rom;
    melonDS::NDSCart::NDSCartArgs args;
    const auto* profile = DsHackProfiles::Match(rom.data(), rom.size());
    assert(profile);
    args.ROMParamsCode = DsHackProfiles::CartridgeCode(*profile);
    args.RetailSaveMemType = profile->saveMemType;
    auto cart = melonDS::NDSCart::ParseROM(rom.data(), (uint32_t)rom.size(), nullptr, std::move(args));
    assert(cart);
    auto params = cart->GetROMParams();
    assert(params.GameCode == 0x45574D49u);
    assert(params.ROMSize == 0x20000000u);
    assert(params.SaveMemType == 7);
    assert(cart->GetSaveMemoryLength() == 1048576);
    assert(rom == original);
    cart->Reset();
    auto command = [&](std::initializer_list<uint8_t> bytes) {
        uint32_t pos = 0;
        for (uint8_t b : bytes) { cart->SPIWrite(b, pos, pos + 1 == bytes.size()); ++pos; }
    };
    command({0, 6}); // IR pass-through, write-enable flash.
    command({0, 0x0a, 0x0c, 0, 0, 0x5a});
    assert(cart->GetSaveMemory()[0xc0000] == 0x5a);
    assert(cart->GetSaveMemory()[0x40000] == 0xff); // Must not wrap at vanilla's 512 KiB.
    assert(Host::saved.size() == 1048576);
    melonDS::NDSCart::NDSCartArgs reload;
    reload.ROMParamsCode = DsHackProfiles::CartridgeCode(*profile);
    reload.RetailSaveMemType = profile->saveMemType;
    reload.SRAMLength = (uint32_t)Host::saved.size();
    reload.SRAM = std::make_unique<uint8_t[]>(reload.SRAMLength);
    std::memcpy(reload.SRAM.get(), Host::saved.data(), reload.SRAMLength);
    auto reopened = melonDS::NDSCart::ParseROM(rom.data(), (uint32_t)rom.size(), nullptr, std::move(reload));
    assert(reopened && reopened->GetSaveMemory()[0xc0000] == 0x5a);
}
