#include "SaveSystem.h"
#include <pspkernel.h>
#include <pspiofilemgr.h>

namespace ac {

static const char* SAVE_DIR = "ms0:/PSP/SAVEDATA/ACSTRLF";
static const char* SAVE_FILE = "ms0:/PSP/SAVEDATA/ACSTRLF/DATA.BIN";
static constexpr uint32_t SAVE_MAGIC = 0x4143534Cu; // "ACSL"

struct SaveHeader {
    uint32_t magic;
    uint32_t version;
    EconomyData eco;
};

bool SaveSystem::load(EconomyData& outData) const {
    SceUID fd = sceIoOpen(SAVE_FILE, PSP_O_RDONLY, 0777);
    if (fd < 0) return false;
    SaveHeader hdr{};
    int n = sceIoRead(fd, &hdr, sizeof(hdr));
    sceIoClose(fd);
    if (n != static_cast<int>(sizeof(hdr)) || hdr.magic != SAVE_MAGIC || hdr.version != 1) return false;
    outData = hdr.eco;
    return true;
}

bool SaveSystem::save(const EconomyData& data) const {
    sceIoMkdir("ms0:/PSP/SAVEDATA", 0777);
    sceIoMkdir(SAVE_DIR, 0777);
    SceUID fd = sceIoOpen(SAVE_FILE, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    if (fd < 0) return false;
    SaveHeader hdr{SAVE_MAGIC, 1, data};
    int n = sceIoWrite(fd, &hdr, sizeof(hdr));
    sceIoClose(fd);
    return (n == static_cast<int>(sizeof(hdr)));
}

} // namespace ac
