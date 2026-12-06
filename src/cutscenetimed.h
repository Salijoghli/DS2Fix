#pragma once
// Generated from media/worlds.bin (build/tmp/unsafe3.py): in-game scenes whose level script runs timed steps
// alongside the scene (world-time DelayModule chains started together with the scene: spawns, move states, method calls,
// object toggles...), and when the last of them happens, in seconds after the scene starts. Skipping such a scene earlier
// would hand its script the "scene finished" before those steps ran (Z2_MD3_Rm04_Combat_Cine: the Lich's summons spawn
// 7.7-9.3 s in, after the finish had already set the fighters to combat, so they never got it). Only scenes played by a
// CinematicModule are covered; steps that only make sound or music are ignored. Generated offline (worlds.bin package
// dump, each CinematicModule's start output and its trigger's other outputs followed through Delay chains); only
// scenes whose last step comes after 1 s are listed. Pure data, used by cutscenelogic.h. Since the skip runs the
// script's delays on with its fast-forward (cutsceneskip.cpp, 4), these times only hold a skip when that isn't
// available (its game code not found); they are kept for that and for the log.
// That generator followed only Delay chains, so steps behind another module's output were missed: the level scripts
// hang their "walk Death into the room" chain off enablecharactercontrolmodule's InputDisabled output (output 2, fired
// by the scene start's "control off"; scripts.obsp: events Out, InputEnabled, InputDisabled). Z4_LD_08 Intro_Cine
// (the Samael boss intro): start -> control off -> 5 s -> Death "Special - Walk Forward"; the scene's own VisScript
// event EndWalk at 12.0 s sets him back to "Idle - Move". Skipped at 3.3 s, EndWalk fired in the fast-forward first
// and the walk came 1.7 s later, with nothing left to end it. tools/cutscenelate.py lists the scenes whose start chain
// (through those outputs) sets Death's move state after the time given here; the 7 where that state holds Death
// (a walk, a cinematic idle) or ends such a hold were raised / added (Intro_Cine, DLC60_Rm07_Construct_Intro_Cine_02,
// Z1_LD_Rm11_Intro_Cine_01, Z1_MD2_Rm09_Combat_Cine_01, Z1_MD2_Rm17_Cine_01, Z2_MD2_RM14_Undead_Abom_Reveal_Director,
// Z2_MD2_Rm11_DeadLord_Riveal_Cine_02). The others only set an idle late ("Scythe - Idle", "Alert to Idle"),
// harmless after a skip.

#include <cstdint>
#include <string_view>

namespace cutscenetimed {
struct Entry {
    std::string_view name;
    float lastStep;  // seconds after the scene starts
};
inline constexpr Entry kScenes[] = {
    {"CR_CenterSequence_Cine", 5.0f},  // setcharactermovestate Idle
    {"CR_LootCine", 2.0f},  // objectalignmodule Force Move Death
    {"CS_DL_Soul3", 2.0f},  // executeeventmodule Remove Soul from Death
    {"Crypt_Rm02_cinematic_01", 2.5f},  // InvokeMethodModule Crypt_Rm02_portcullislantern_01
    {"Crypt_Rm03_cinematic_01", 1.8f},  // SetLinkImpassableModule Make Passable
    {"DLC1_Crypt_Rm10_Cine_01", 10.0f},  // setcharactermovestate 
    {"DLC1_Spire_Rm04_RmCine_01", 4.0f},  // setcharactermovestate Death Scythe - Idle
    {"DLC2_Ext_01_cinematic_01", 2.0f},  // InvokeMethodModule DLC2_Ext_01_Spikes_01
    {"DLC2_Rm05_cinematic_01", 5.0f},  // InvokeMethodModule DLC2_Rm05_Spikes
    {"DLC2_Rm05_cinematic_02", 3.5f},  // InvokeMethodModule DLC2_Rm05_Spikes_06
    {"DLC2_Rm07_cinematic_01", 3.5f},  // commitsavedatamodule 
    {"DLC2_SD_Rm05_cinematic_02", 8.0f},  // AnimatorModule DLC2_SD_Rm05_flipwall_01
    {"DLC3_Rm01_cinematic_01", 15.0f},  // setcharactermovestate Idle - Move
    {"DLC3_Rm09_cinematic_01", 6.0f},  // setcharactermovestate Idle - Move
    {"DLC60_Rm07_Construct_Intro_Cine_02", 3.0f},  // setcharactermovestate Idle - Move (ends Death's walk forward)
    {"DLC60_Rm07_Sorcerer_Cine_01", 7.0f},  // setcharactermovestate Attack - BOMBTurret Start
    {"DLC60_Rm08_Cinematic_01", 7.5f},  // setcharactermovestate Set Death to Scythe - Idle pose
    {"DLC60_Rm08_Cinematic_02", 3.5f},  // SpawnMonsterEventModule DLC60_Rm08_Enc_01c
    {"DLC60_Rm12_Cinematic_01", 4.0f},  // InvokeMethodModule Turn On Ambient FX
    {"DLC90_Rm02_MageReveal_Cine_01", 12.5f},  // ObjectToggleModule Demon Barriers
    {"DLC90_Rm12a_DemonBarrierOff_Cine_01", 2.0f},  // commitsavedatamodule 
    {"Intro_Cine", 5.0f},  // setcharactermovestate Special - Walk Forward (Death; ended by the scene's EndWalk)
    {"Pre-Cinematic", 2.0f},  // setcharactermovestate Sets Death to Stop Walking Forward
    {"Rm09_Reveal_Cine", 4.0f},  // SaveDataModule Gates Down
    {"Spire_Rm04_cinematic_01", 3.0f},  // InvokeMethodModule Portcullis
    {"Spire_Rm08_ENC01_cinematic_01", 6.8f},  // ObjectToggleModule Spire_Rm08_ENC01_AI_blocker_01
    {"Youngin_Rm08_HeartstoneIntro_Cine", 12.0f},  // aifollowpathmodule 
    {"Z0_CF_Rm00_Cine_01", 8.3f},  // setcharactermovestate FidgetB
    {"Z0_CF_Rm00_cinematic_01", 2.5f},  // setcharactermovestate 
    {"Z0_CF_Rm06_cinematic_01", 21.0f},  // setcharactermovestate Idle - Move
    {"Z0_OS_08_01_Cin_01", 4.3f},  // InvokeMethodModule 
    {"Z0_Tut_Cin_VertBeam", 2.0f},  // AnimatorModule FIDGET02 - Z0_CF_Rm02_CrowFather_01
    {"Z1_LD_RM03_ENC01_Cine_01", 4.5f},  // setcharactermovestate 
    {"Z1_LD_Rm01_DoorClose_Cine", 5.0f},  // LoaderModule 
    {"Z1_LD_Rm06_Scaffolding_Cine", 2.0f},  // AnimatorModule Scaffolding Group - Anim 2 - Burn
    {"Z1_LD_Rm07_cinematic_02", 6.1f},  // ObjectMoverModule Z1_LD_Rm07_KillReg_Wpt_Up
    {"Z1_LD_Rm08_cinematic_01", 13.0f},  // setcharactermovestate Death Idle
    {"Z1_LD_Rm10_WaterHigh_Cine", 2.0f},  // ObjectMoverModule Z1_LD_Rm10_WaterReg
    {"Z1_LD_Rm10_cinematic_01", 4.0f},  // AnimatorModule Z1_LD_Rm10_Bridge_01 - Up
    {"Z1_LD_Rm11_Intro_Cine_01", 4.0f},  // setcharactermovestate Idle - Move (ends Death's walk forward)
    {"Z1_LD_Rm12_CorruptedC_Scene_cinematic", 13.0f},  // titledisplaycharactermodule 
    {"Z1_MD1_RM01_Intro_Cine", 6.2f},  // setcharactermovestate Set Idle
    {"Z1_MD1_RM02_ENC01_Cine_02", 7.5f},  // setcharactermovestate 
    {"Z1_MD1_RM04_ENC01_Cine_01", 13.6f},  // SpawnMonsterEventModule Construct Spawn 1a
    {"Z1_MD1_RM05_ENC01_Cine_01", 2.8f},  // InvokeMethodModule 
    {"Z1_MD1_RM05_ENC01_Cine_02", 7.5f},  // SpawnMonsterEventModule Spawn Stalker
    {"Z1_MD1_Rm01_PortOpen_Cine", 3.0f},  // enablecharactercontrolmodule 
    {"Z1_MD1_Rm07_Pillar_Cine", 7.0f},  // ObjectToggleModule 
    {"Z1_MD2_RM02_Intro_Cine", 1.4f},  // setcharactermovestate Force Idle
    {"Z1_MD2_Rm02_Water_Cine_01", 3.0f},  // AnimatorModule 
    {"Z1_MD2_Rm02_Water_Cine_02", 8.0f},  // autosavemodule 
    {"Z1_MD2_Rm07_Water_Cinematic", 3.6f},  // SwitchModule 
    {"Z1_MD2_Rm09_Combat_Cine_01", 3.0f},  // setcharactermovestate Idle - Move (ends Death's walk forward)
    {"Z1_MD2_Rm09_Combat_Cine_02", 2.0f},  // setcharactermovestate Scythe - Idle
    {"Z1_MD2_Rm10_Cine", 5.0f},  // LoaderModule Load water layers
    {"Z1_MD2_Rm13_Water_Cine", 3.6f},  // SwitchModule 
    {"Z1_MD2_Rm17_Cine_01", 7.1f},  // setcharactermovestate Idle - Move (ends Death's walk forward)
    {"Z1_MD3_RM02_ENC01_Sentinel_Cine_01", 9.0f},  // headtracktarget 
    {"Z1_MD3_RM03_Run_Cine_01", 6.1f},  // SpawnMonsterEventModule Spawn Crazy Wave Part 4
    {"Z1_MD3_RM07_Intro_Cine", 12.3f},  // setfactionoverride 
    {"Z1_MD3_Rm09_Construct_Cine", 2.5f},  // InvokeMethodModule Z1_MD1_Rm09_Spikes_03-04 = turnOn
    {"Z1_OS_06_BN_Cine_01", 10.0f},  // setcharactermovestate 
    {"Z1_OS_08_03_Cin_SpikeGate", 1.5f},  // InvokeMethodModule 
    {"Z1_OS_Tree_CS09a_FinalShotCinematic", 1.6f},  // WorldLoadModule 
    {"Z1_SD1_RM04_Intro_Cine_00", 5.5f},  // AnimatorModule 
    {"Z1_SD1_Rm04_Pulled_Lever_Cine_01", 4.5f},  // AnimatorModule Z1_SD1_Rm04_FlipWall_04
    {"Z1_SD1_Rm07_Combat_Ends_Cine_01", 3.0f},  // InvokeMethodModule Gate 04 Opens
    {"Z1_SD1_Rm09_Combat_Ends_Cine_02", 1.5f},  // InvokeMethodModule Gate Opens
    {"Z1_SD2_GhornIntro_Cine_02", 14.6f},  // setfactionoverride 
    {"Z1_SD2_Rm06_Pulled_Lever_Cine_01", 7.0f},  // InvokeMethodModule Gates 5/6 Open
    {"Z1_SD2_Rm08_Gates_Open_Cine_03", 3.0f},  // ObjectToggleModule Damage Region
    {"Z1_SD2_Rm08_LavaJet_Reveal_Cine_04", 6.5f},  // AnimatorModule 
    {"Z1_SD2_Rm09_cine_01", 10.8f},  // setcharactermovestate GhornBossIntroEnd
    {"Z2_Cat_Rm09_Rare_Chest_Reveal_Cine", 3.0f},  // ObjectMoverModule Z2_Cat_Rm09_Chest_Rare
    {"Z2_LD_Rm04_Enc01_Cine_01", 3.5f},  // setcharactermovestate Death Cinematic Idle
    {"Z2_LD_Rm04_Enc01_Cine_02", 6.0f},  // AnimatorModule Taunt_A - Throw head back & roar
    {"Z2_LD_Rm06_cinematic_03", 2.5f},  // InvokeMethodModule 
    {"Z2_LD_Rm08_Enc01_Cin_01", 7.8f},  // SpawnMonsterEventModule Wave 1 - Prowler
    {"Z2_LD_Rm10_cinematic_01", 18.0f},  // setcharactermovestate Idle - Move
    {"Z2_LD_Rm11_cinematic_01", 4.5f},  // SaveDataModule Z2_LD_Rm11_Introcinematic
    {"Z2_LD_Rm_13_Cin_New_02", 5.5f},  // InvokeMethodModule Spikes ON
    {"Z2_LD_Tn06_cinematic_01", 4.5f},  // AnimatorModule Up
    {"Z2_LD_Tn09_Enc01_Cin", 5.0f},  // setcharactermovestate Death Idle
    {"Z2_LD_Tn09_cinematic_02", 3.5f},  // InvokeMethodModule 
    {"Z2_MD1_MQ2_Statue_Cine", 6.7f},  // InvokeMethodModule Z2_MD1_Rm03_To_Rm11_Portcullis
    {"Z2_MD1_RM05t_Cine_02", 5.1f},  // SpawnMonsterEventModule Soldiers Wave 1b
    {"Z2_MD1_RM07_ENC01_cinematic", 2.0f},  // setcharactermovestate Death Scythe
    {"Z2_MD1_RM07_ENC01_cinematic_02", 5.0f},  // setcharactermovestate Death Scythe
    {"Z2_MD1_RM10_ENC01_Intro_Cine", 3.4f},  // SpawnMonsterEventModule Wave 1 - Archers
    {"Z2_MD1_RM12_Enc01_swarm_cine", 4.6f},  // setcharactermovestate Special - Alert R End
    {"Z2_MD1_RM17_ENC01_cinematic", 2.0f},  // setcharactermovestate Death Scythe
    {"Z2_MD1_Rm03_Boss_Cinematic_01", 11.2f},  // setcharactermovestate Scythe - Idle
    {"Z2_MD1_Rm03_Boss_Cinematic_02", 4.5f},  // InvokeMethodModule Open Portcullis - Z2_MD1_Rm03_To_Rm04_P
    {"Z2_MD1_Rm04_Cine", 5.5f},  // InvokeMethodModule Portcullis Close
    {"Z2_MD1_Rm05T_SkeleWall_Cine", 4.6f},  // SpawnMonsterEventModule Skeleton Wall (Set 2 - B)
    {"Z2_MD1_Rm06_Skele_Intro_Cine_New", 7.0f},  // setcharactermovestate Idle
    {"Z2_MD1_Rm12_cinematic_01", 4.0f},  // TriggerEventModule trigger to spawn Rm13 hallway guys
    {"Z2_MD2_RM14_Undead_Abom_Reveal_Director", 7.5f},  // setcharactermovestate Scythe - Idle (ends Idle - Cinematic)
    {"Z2_MD2_Rm10_Abom_Cine", 5.0f},  // SpawnMonsterEventModule Spawn another Abom
    {"Z2_MD2_Rm11_DeadLord_Riveal_Cine_02", 9.0f},  // setcharactermovestate Special - Idle (Death)
    {"Z2_MD2_Rm14_Cine", 6.5f},  // AnimatorModule Z2_MD_Rm14_GH_Cage_01 Raise
    {"Z2_MD2_Rm17_BossDeadCin", 2.1f},  // commitsavedatamodule Resume saves
    {"Z2_MD3_Rm01_Door_Cine", 2.0f},  // InvokeMethodModule 
    {"Z2_MD3_Rm02_Lift_Cine", 4.0f},  // AnimatorModule 
    {"Z2_MD3_Rm03_Cin01", 1.7f},  // InvokeMethodModule 
    {"Z2_MD3_Rm03_Cin02", 1.7f},  // objectivesetstatusmodule 
    {"Z2_MD3_Rm03_Cin03", 1.7f},  // objectivesetstatusmodule 
    {"Z2_MD3_Rm04_Combat_Cine", 11.5f},  // setcharactermovestate Tavi Idles
    {"Z2_MD3_Rm07_Prison_Enc_Cin", 5.0f},  // setcharactermovestate Death Idle
    {"Z2_MD3_Rm09_UpperSwitch_Cine", 4.2f},  // AnimatorModule 
    {"Z2_MD3_Rm_11_Cine_01", 4.2f},  // objectalignmodule Move Death to enc start point
    {"Z2_MD3_Rm_11_Cine_02", 4.5f},  // setcharactermovestate 
    {"Z2_MD3_cinematic", 4.0f},  // questcheckstatusmodule quest_z2mq3b_the_judicator Complete
    {"Z2_OS_08_03_PP_FailUP_Cine_01", 3.5f},  // ObjectMoverModule 
    {"Z2_OS_08_N_PresPlat_08_Cine", 3.5f},  // AnimatorModule 
    {"Z2_OS_08_a_EnterCinematic", 6.0f},  // autosavemodule 
    {"Z2_OS_Rn03b_cinematic_02", 16.0f},  // InvokeMethodModule Z2_OS_Rn03b_spikes_02
    {"Z2_OS_Rn03c_cinematic_01", 6.5f},  // InvokeMethodModule Spikes
    {"Z2_OS_Rn06c_PuzzleComplete_Cinematic", 3.0f},  // AnimatorModule 
    {"Z2_Town_Dck_cinematic_01", 20.0f},  // setcharactermovestate Idle - Move
    {"Z2_Twn_Dck_chancellor_reveal_cine", 4.0f},  // SpawnMonsterEventModule spawn chancellor
    {"Z3_Earth_10_Nos_Cine", 6.0f},  // storesavedatamodule 
    {"Z3_LD_RM06_Enc02_Cin", 11.0f},  // ObjectToggleModule Z3_LD_Rm06_AyfidBlocker_Group
    {"Z3_LD_RM06_Enc04_Cin", 2.6f},  // InvokeMethodModule gates on
    {"Z3_LD_Rm04_Cinematic_01", 3.0f},  // setcharactermovestate Death Idle
    {"Z3_LD_Rm12_SycoReveal_Cine_01", 7.0f},  // setcharactermovestate IntroAlarm
    {"Z3_LD_Rm15_Intro", 6.1f},  // titledisplaycharactermodule 
    {"Z3_MD3_Rm08_Round1_Cine", 1.8f},  // AnimatorModule Scythe - Idle anim
    {"Z4_LD_05_FlipWall_Cine", 5.5f},  // enablecharactercontrolmodule 
    {"Z4_LD_06pst_MaelstromIntro_Cine", 4.0f},  // setcharactermovestate Do Intro Taunt
    {"Z4_OS_Tree_WS_Key_cinematic", 33.7f},  // objectalignmodule 
    {"Z4_ThroneWalk_Cine", 4.0f},  // ObjectMoverModule 
    {"Z5_WS_Cinema18", 94.5f},  // PlayVideoModule 
};

// Scenes whose start output sends a character walking to a waypoint (aifollowpathmodule) whose arrival output runs
// more script, while their finish output sets that character's behavior, cancelling a walk not done yet: the arrival
// chain then never runs. z3_Earth_Rm03/Rm05_AngelBarrier_Cine: Uriel walks to the barrier, on arrival plays
// "Cine - RemoveBarrier" and 1.5 s later the barrier is deactivated; the 6 s scene's finish sets her ambient, so a
// skip (or, in the game alone, a slow walk) left the barrier up. A skip first completes the walk (see
// cutsceneskip.cpp). Generated by tools/cutscenewalks.py (worlds.bin): the scene, the walk module's input the scene's
// start output goes to, the character, the waypoint's position, and the walk module's links (output, input) that
// identify it at run time.
struct WalkLink {
    int output, input;
};
struct Walk {
    std::string_view scene;
    int startInput;
    std::string_view character;
    float end[3];
    int links;
    WalkLink link[4];
};
inline constexpr Walk kWalks[] = {
    // Z3_Earth_03_OpenBarrier: Uriel.setBehaviorCinematic -> Uriel move state 'Cine - RemoveBarrier' -> 1.5 s delay
    // -> Z3_Earth_03_Barrier2.deactivate
    {"z3_Earth_Rm03_AngelBarrier_Cine", 0, "Uriel", {-2096.7f, -499.0f, -190.7f}, 1, {{1, 0}}},
    // Z3_Earth_05_OpenBarrier: Uriel.setBehaviorCinematic -> Uriel move state 'Cine - RemoveBarrier' -> 1.5 s delay
    // -> Z3_Earth_05_Barrier1.deactivate
    {"z3_Earth_Rm05_AngelBarrier_Cine", 0, "Uriel", {-4904.3f, -4176.2f, -553.8f}, 1, {{1, 0}}},
};
}  // namespace cutscenetimed
