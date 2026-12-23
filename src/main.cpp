#include <hk/container/FixedString.h>
#include <hk/diag/ipclogger.h>
#include <hk/hook/Trampoline.h>

#include <cstring>

#include <nn/account.h>
#include <nn/fs.h>
#include <sead/filedevice/nin/seadNinSaveFileDeviceNin.h>
#include <sead/filedevice/seadFileDevice.h>
#include <sead/gfx/seadColor.h>
#include <sead/heap/seadExpHeap.h>
#include <sead/heap/seadHeapMgr.h>

#include "Library/Bgm/BgmLineFunction.h"
#include "Library/Effect/EffectSystem.h"
#include "Library/LiveActor/ActorInitUtil.h"
#include "Library/LiveActor/LiveActor.h"
#include "Library/LiveActor/LiveActorKit.h"
#include "Library/Nerve/NerveStateBase.h"
#include "Library/Nerve/NerveUtil.h"
#include "Library/Scene/SceneUtil.h"
#include "Library/Se/SeFunction.h"
#include "MapObj/PeachWorldGate.h"
#include "Project/Memory/MemorySystem.h"
#include "Project/SaveData/SaveDataSequenceRead.h"
#include "Project/SaveData/SaveDataSequenceWrite.h"

#include "Layout/MenuSelectParts.h"
#include "MapObj/CapMessageShowInfo.h"
#include "MapObj/ChangeStageInfo.h"
#include "Scene/SceneAudioSystemPauseController.h"
#include "Scene/StageScene.h"
#include "Scene/StageSceneStateOption.h"
#include "Scene/StageSceneStatePauseMenu.h"
#include "Sequence/GameSequenceInfo.h"
#include "Sequence/HakoniwaSequence.h"
#include "System/GameDataFile.h"
#include "System/GameDataFunction.h"
#include "System/GameDataHolder.h"
#include "Util/PlayerHackFunction.h"

namespace al {
    bool calcFindFluidSurface(sead::Vector3f* surfacePos, sead::Vector3f* surfaceNormal, const al::LiveActor* actor, const sead::Vector3f& trans, const sead::Vector3f& gravity, const char* type, bool isFlat, bool isDisplacement, f32 radius);
}

static void initHeap() {
    nn::fs::MountSdCardForDebug("sd");
}

HkTrampoline motorcycleCollider = [](TrampolineStatic(), al::LiveActor* actor) -> void {
    orig(actor);
    rs::trySnapTransToSnapMoveArea(actor, true, { 0.0f, 1.0f, 0.0f }, 100.0f);
};

bool calcFindWaterSurfaceFlat(sead::Vector3f* surfacePos, sead::Vector3f* surfaceNormal,
    const al::LiveActor* actor, const sead::Vector3f& trans,
    const sead::Vector3f& gravity, f32 radius) {
    if (!surfacePos || !surfaceNormal)
        return false;
    return al::calcFindFluidSurface(surfacePos, surfaceNormal, actor, trans, gravity, "Water", true, false, radius);
}

void getUsername(hk::FixedString<0x20>* out) {
    char username[0x20] = "default";

    nn::account::Uid uid;
    nn::account::Nickname nickname;
    if (nn::account::GetLastOpenedUser(&uid).IsSuccess() && nn::account::GetNickname(&nickname, uid).IsSuccess()) {
        strncpy(username, nickname.m_Buffer, sizeof(username));
    }

    for (s32 i = 0; i < sizeof(username); i++) {
        const char* disallowedChars = "<>*?:|/\\";
        for (s32 j = 0; j < strlen(disallowedChars); j++)
            if (username[i] == disallowedChars[j])
                username[i] = '_';
    }

    *out = username;
}

HkTrampoline saveReadHook = [](TrampolineStatic(), void* thisPtr, sead::FileDevice* device, const char* name, void* flags) -> s32 {
    hk::FixedString<0x20> username;
    getUsername(&username);

    hk::FixedString<0x40> path("smo/floaty/save/");
    path.append(username.cstr());
    path.append("/");
    path.append(name);

    sead::NinSaveFileDevice newDevice("sd");
    return orig(thisPtr, &newDevice, path.cstr(), flags);
};

HkTrampoline saveWriteHook = [](TrampolineStatic(), void* thisPtr, sead::FileDevice* device, const char* filename) -> s32 {
    hk::FixedString<0x20> username;
    getUsername(&username);

    hk::FixedString<0x40> sdDirPath("sd:/smo/floaty/save/");
    sdDirPath.append(username.cstr());
    sdDirPath.append("/");

    hk::FixedString<0x40> path("smo/floaty/save/");
    path.append(username.cstr());
    path.append("/");
    path.append(filename);

    hk::FixedString<0x40> sdPath("sd:/");
    sdPath.append(path.cstr());

    nn::fs::DirectoryEntryType type;
    if (nn::fs::GetEntryType(&type, sdDirPath).IsFailure() || type != nn::fs::DirectoryEntryType_Directory) {
        nn::fs::CreateDirectory("sd:/smo/");
        nn::fs::CreateDirectory("sd:/smo/floaty/");
        nn::fs::CreateDirectory("sd:/smo/floaty/save/");
        nn::fs::CreateDirectory(sdDirPath.cstr());
    }

    sead::NinSaveFileDevice newDevice("sd");
    return orig(thisPtr, &newDevice, path.cstr());
};

HkTrampoline jumpingRopeNpcInitHook = [](TrampolineStatic(), al::LiveActor* thisPtr, const al::ActorInitInfo& initInfo) -> void {
    orig(thisPtr, initInfo);
    *(u32*)((ptr)thisPtr + 0x200) = 30;
    *(u32*)((ptr)thisPtr + 0x204) = 75;
};

void hakoniwaStateDemoOpeningKill(al::NerveStateBase* thisPtr, const al::Nerve* _balls) {
    thisPtr->kill();
}

HkTrampoline gameDataFileInitHook = [](TrampolineStatic(), GameDataFile* thisPtr, GameDataHolder* gameDataHolder) -> void {
    orig(thisPtr, gameDataHolder);
    thisPtr->mIsMeetCap = true;
};

HkReplace<void, StageSceneStatePauseMenu*> StageSceneStatePauseMenu_exeStartHelp = [](StageSceneStatePauseMenu* thisPtr) -> void {
    al::updateKitListPrev(thisPtr->getHost());
    al::updateKitList(thisPtr->getHost(), "カメラ");
    rs::requestGraphicsPresetAndCubeMapPause(thisPtr->getHost());
    al::updateKitList(thisPtr->getHost(), "シャドウマスク");
    al::updateKitList(thisPtr->getHost(), "グラフィックス要求者");
    al::updateKitList(thisPtr->getHost(), "２Ｄ（ポーズ無視）");
    al::updateKitListPost(thisPtr->getHost());

    if (al::isFirstStep(thisPtr)) {
        GameDataHolderAccessor accessor { thisPtr->getHost() };
        ChangeStageInfo info { accessor, "start", "CapAppearExStage" };

        GameDataHolderWriter writer { thisPtr->getHost() };
        GameDataFunction::tryChangeNextStage(writer, &info);

        thisPtr->getHost()->getLiveActorKit()->getEffectSystem()->set_69(false);
        thisPtr->mSceneAudioSystemPauseController->resume(0);
        alSeFunction::stopAllSe(thisPtr->getHost()->getAudioDirector(), 0);
        al::stopAllBgm(thisPtr->getHost(), 0);

        thisPtr->getHost()->kill();
    }
};

bool isAfterFirstOpen = false;

const char* hakoniwaSequenceLoadStageOther(HakoniwaSequence* thisPtr) {
    if (!isAfterFirstOpen) {
        isAfterFirstOpen = true;
        return "CapAppearExStage";
    } else
        return GameDataFunction::getNextStageName(thisPtr->mGameDataHolderAccessor);
}

HkTrampoline startSeHook = [](TrampolineStatic(), void* user, const sead::SafeString& name) -> void {
    hk::diag::logLine("al::startSe - %s", name.cstr());
    orig(user, name);
};

HkTrampoline tryStartSeHook = [](TrampolineStatic(), void* user, const sead::SafeString& name) -> bool {
    hk::diag::logLine("al::tryStartSe - %s", name.cstr());
    return orig(user, name);
};

HkTrampoline requestPlaySeHook = [](TrampolineStatic(), void* thisPtr, const char* name, f32 p2, const char* p3, void* p4, void* p5, bool p6, const char* p7, void* p8) -> void {
    hk::diag::logLine("al::SeKeeper::requestPlaySe - %s, %s, %s", name, p3, p7);
    orig(thisPtr, name, p2, p3, p4, p5, p6, p7, p8);
};

HkTrampoline returnTrue = [](TrampolineStatic()) -> bool {
    return true;
};

HkTrampoline returnFalse = [](TrampolineStatic()) -> bool {
    return false;
};

HkTrampoline returnVoid = [](TrampolineStatic()) -> void {
    return;
};

HkTrampoline return101 = [](TrampolineStatic()) -> f32 {
    return 101.0;
};

HkTrampoline createSceneResourceHeapHook = [](TrampolineStatic(), al::MemorySystem* thisPtr, const char*, bool isDirectionReverse) -> void {
    thisPtr->mSceneResourceHeap = sead::FrameHeap::create(0x35700000, "SceneHeapResource", nullptr, 8,
        isDirectionReverse ? sead::Heap::cHeapDirection_Reverse : sead::Heap::cHeapDirection_Forward, true);

    thisPtr->mSceneResourceHeap->enableWarning(false);
};

// GameDataFunction::getCurrentStageName();

HkReplace<al::LiveActor*, const char*> createPeachWorldGate = [](const char* name) -> al::LiveActor* {
    return new PeachWorldGate(name);
};

extern "C" void hkMain() {
    // {
        // nn::fs::DirectoryEntryType entryType;
        // if (nn::fs::GetEntryType(&entryType, "sd:/smo/floaty/burgy").IsFailure()) {
            // HK_ABORT_UNLESS_R(hk::diag::ipclogger::IpcLogger::initialize());
        // }
    // }

    hk::diag::logLine("Buh -w-");

    hk::hook::writeBranchAtSym<"$heap_create_hook">(initHeap);

    // make motorcycle interact with SnapMoveArea
    motorcycleCollider.installAtSym<"_ZN10Motorcycle14updateColliderEv">();

    // fix motorcycle crashing when it lands in water
    hk::hook::writeBranchLinkAtSym<"$water_motorcycle">(calcFindWaterSurfaceFlat);

    // change number of jumps required in jump rope
    jumpingRopeNpcInitHook.installAtSym<"_ZN14JumpingRopeNpc4initERKN2al13ActorInitInfoE">();

    // override save directory
    // saveReadHook.installAtPtr(&al::SaveDataSequenceRead::read);
    // saveWriteHook.installAtPtr(&al::SaveDataSequenceWrite::write);

    // skip intro cutscene on new save file
    hk::hook::writeBranchAtSym<"$hakoniwa_state_demo_opening_kill">(hakoniwaStateDemoOpeningKill);

    // make new save file put you in cascade instead of cap
    hk::hook::a64::assemble<"mov w1, #1">().installAtSym<"$hakoniwa_sequence_load_stage_first">();

    // make existing save file always put you in peach's castle
    ptr loadStageOtherAddr = hk::util::lookupSymbol<"$hakoniwa_sequence_load_stage_other">();
    hk::hook::a64::assemble<"nop">().installAtMainOffset(0x50f568);
    hk::hook::writeBranchLinkAtPtr(loadStageOtherAddr, hakoniwaSequenceLoadStageOther);
    
    // stop tank enemy from shooting mario
    hk::hook::a64::assemble<"nop">().installAtSym<"$tank_no_turn">();
    
    // set cappy to be already met and on mario's head
    gameDataFileInitHook.installAtSym<"_ZN12GameDataFile14initializeDataEv">();
    
    // turn action guide button into peach's castle warp button
    StageSceneStatePauseMenu_exeStartHelp.installAtSym<"_ZN24StageSceneStatePauseMenu12exeStartHelpEv">();
    
    // make all costumes unlocked in the closet
    returnTrue.installAtSym<"_ZN2rs11isHaveClothE22GameDataHolderAccessorPKc">();
    returnTrue.installAtSym<"_ZN2rs9isHaveCapE22GameDataHolderAccessorPKc">();
    
    // Kill World Resource Loader !
    returnFalse.installAtSym<"_ZN19WorldResourceLoader33requestLoadWorldHomeStageResourceEii">();
    return101.installAtSym<"_ZNK19WorldResourceLoader15calcLoadPercentEv">();
    returnVoid.installAtSym<"_ZN19WorldResourceLoader12loadResourceEv">();
    hk::ro::getMainModule()->writeRo<u32>(0x5145c8, 0x9FD20771);
    createSceneResourceHeapHook.installAtSym<"_ZN2al12MemorySystem23createSceneResourceHeapEPKcb">();

    // stop music at PeachWorldGate
    // hk::hook::a64::assemble<"nop">().installAtMainOffset(0x2dd9c8);
    createPeachWorldGate.installAtSym<"_ZN2al19createActorFunctionI14PeachWorldGateEEPNS_9LiveActorEPKc">();

    // dont let rock break on cactus
    hk::hook::a64::assemble<"nop">().installAtMainOffset(0x2ac05c);

    

    // hk::hook::writeBranchAtSym<"_ZN15MenuSelectPartsC1EPKcPN2al11LayoutActorEPNS2_9LiveActorERKNS2_14LayoutInitInfoEi">(MenuSelectPartsC1EPKcPN2al11LayoutActorEPNS2_9LiveActorERKNS2_14LayoutInitInfoEi)
    // hk::hook::writeBranchAtSym<"_ZN15MenuSelectParts6updateEv">(MenuSelectParts::update);
    // hk::hook::writeBranchAtSym<"_ZN15MenuSelectParts6appearEi">(MenuSelectParts6appearEi)
    // hk::hook::writeBranchAtSym<"_ZN15MenuSelectParts33startActionPartsIllustSelectIndexEv">(_ZN15MenuSelectParts33startActionPartsIllustSelectIndexEv)
    // hk::hook::writeBranchAtSym<"_ZN15MenuSelectParts10appearWaitEv">(_ZN15MenuSelectParts10appearWaitEv)
    // hk::hook::writeBranchAtSym<"_ZN15MenuSelectParts16setSelectMessageEiPKDs">(_ZN15MenuSelectParts16setSelectMessageEiPKDs)
    // hk::hook::writeBranchAtSym<"_ZNK15MenuSelectParts16isDecideContinueEv">(_ZNK15MenuSelectParts16isDecideContinueEv)
    // hk::hook::writeBranchAtSym<"_ZNK15MenuSelectParts11isDecideEndEv">(_ZNK15MenuSelectParts11isDecideEndEv)
    // hk::hook::writeBranchAtSym<"_ZNK15MenuSelectParts16isSelectContinueEv">(_ZNK15MenuSelectParts16isSelectContinueEv)
    // hk::hook::writeBranchAtSym<"_ZNK15MenuSelectParts15isDecideSettingEv">(_ZNK15MenuSelectParts15isDecideSettingEv)
    // hk::hook::writeBranchAtSym<"_ZNK15MenuSelectParts15isSelectSettingEv">(_ZNK15MenuSelectParts15isSelectSettingEv)
    // hk::hook::writeBranchAtSym<"_ZNK15MenuSelectParts12isDecideSaveEv">(_ZNK15MenuSelectParts12isDecideSaveEv)
    // hk::hook::writeBranchAtSym<"_ZNK15MenuSelectParts12isSelectSaveEv">(_ZNK15MenuSelectParts12isSelectSaveEv)
    // hk::hook::writeBranchAtSym<"_ZNK15MenuSelectParts20isDecideSeparatePlayEv">(_ZNK15MenuSelectParts20isDecideSeparatePlayEv)
    // hk::hook::writeBranchAtSym<"_ZNK15MenuSelectParts20isSelectSeparatePlayEv">(_ZNK15MenuSelectParts20isSelectSeparatePlayEv)
    // hk::hook::writeBranchAtSym<"_ZNK15MenuSelectParts12isDecideHelpEv">(_ZNK15MenuSelectParts12isDecideHelpEv)
    // hk::hook::writeBranchAtSym<"_ZNK15MenuSelectParts12isSelectHelpEv">(_ZNK15MenuSelectParts12isSelectHelpEv)
    // hk::hook::writeBranchAtSym<"_ZNK15MenuSelectParts15isDecideNewGameEv">(_ZNK15MenuSelectParts15isDecideNewGameEv)
    // hk::hook::writeBranchAtSym<"_ZNK15MenuSelectParts15isSelectNewGameEv">(_ZNK15MenuSelectParts15isSelectNewGameEv)
    // hk::hook::writeBranchAtSym<"_ZNK15MenuSelectParts14calcPartsIndexEi">(_ZNK15MenuSelectParts14calcPartsIndexEi)
    // hk::hook::writeBranchAtSym<"_ZN15MenuSelectParts27startActionMarioSelectIndexEv">(_ZN15MenuSelectParts27startActionMarioSelectIndexEv)
    // hk::hook::writeBranchAtSym<"_ZN15MenuSelectParts16startActionMarioEPN2al9LiveActorEPKc">(_ZN15MenuSelectParts16startActionMarioEPN2al9LiveActorEPKc)
    // hk::hook::writeBranchAtSym<"_ZNK15MenuSelectParts15isInvalidSelectEv">(_ZNK15MenuSelectParts15isInvalidSelectEv)
}
