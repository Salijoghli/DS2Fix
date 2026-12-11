#include <doctest/doctest.h>

#include "stalllogic.h"

using namespace stalllogic;

static Frame F(const char* mod, Mod kind, uint32_t func = 0x1000, const char* stub = "") {
    Frame f;
    f.module = mod;
    f.kind = kind;
    f.func = func;
    f.stub = stub;
    return f;
}

TEST_CASE("stall: sampling starts at 3x the usual frame, 25..45 ms") {
    CHECK(TriggerMs(16.7) == doctest::Approx(45.0));  // 60 fps: 50 ms, capped below the long frame line's floor
    CHECK(TriggerMs(10.0) == doctest::Approx(30.0));
    CHECK(TriggerMs(4.2) == doctest::Approx(25.0));   // 240 fps: not every missed v-sync
    CHECK(TriggerMs(0) == doctest::Approx(45.0));     // not measured yet
    CHECK(IntervalMs(0) == kFastIntervalMs);
    CHECK(IntervalMs(kFastSamples) == kSlowIntervalMs);
}

TEST_CASE("stall: module roles by name") {
    CHECK(ModuleRole("nvgpucomp64.dll", Mod::System) == Role::ShaderCompiler);
    CHECK(ModuleRole("nvd3dumx.dll", Mod::System) == Role::Driver);
    CHECK(ModuleRole("aticfx64.dll", Mod::System) == Role::Driver);
    CHECK(ModuleRole("igd9trinity64.dll", Mod::System) == Role::Driver);
    CHECK(ModuleRole("GameOverlayRenderer64.dll", Mod::Other) == Role::Overlay);
    CHECK(ModuleRole("ow-graphics-hook64.dll", Mod::Other) == Role::Overlay);
    CHECK(ModuleRole("graphics-hook64.dll", Mod::Other) == Role::Overlay);
    CHECK(ModuleRole("RTSSHooks64.dll", Mod::Other) == Role::Overlay);
    CHECK(ModuleRole("d3d9.dll", Mod::GameDir) == Role::Proxy);
    CHECK(ModuleRole("d3d9.dll", Mod::System) == Role::Direct3D);
    CHECK(ModuleRole("kernelbase.dll", Mod::System) == Role::None);
    CHECK(ModuleRole("Darksiders2.exe", Mod::Exe) == Role::None);
    CHECK(ModuleRole("dinput8.dll", Mod::Ours) == Role::None);
    CHECK(ModuleRole("webio.dll", Mod::System) == Role::None);
    CHECK(ModuleRole("amdxc64.dll", Mod::System) == Role::ShaderCompiler);
    CHECK(ModuleRole("ReShade64.dll", Mod::Other) == Role::Proxy);
    const char* product = nullptr;
    CHECK(ModuleRole("GameOverlayRenderer64.dll", Mod::Other, &product) == Role::Overlay);
    CHECK(product == std::string("Steam overlay"));
    CHECK(Classify({F("GameOverlayRenderer64.dll", Mod::Other), F("Darksiders2.exe", Mod::Exe)}).label ==
          "GameOverlayRenderer64.dll (Steam overlay)");
}

TEST_CASE("stall: system call stubs") {
    CHECK(SysClass("NtDelayExecution") == Sys::Sleep);
    CHECK(SysClass("NtWaitForSingleObject") == Sys::Wait);
    CHECK(SysClass("NtWaitForMultipleObjects") == Sys::Wait);
    CHECK(SysClass("NtWaitForAlertByThreadId") == Sys::LockWait);
    CHECK(SysClass("NtReadFile") == Sys::Io);
    CHECK(SysClass("NtCreateFile") == Sys::Io);
    CHECK(SysClass("") == Sys::None);
    CHECK(SysName("NtWaitForSingleObject") == "WaitForSingleObject");
    CHECK(SysName("NtDelayExecution") == "Sleep");
    CHECK(SysName("NtReadFile") == "disk I/O (ReadFile)");
}

TEST_CASE("stall: a sample is named after the driver / overlay on its stack, innermost first") {
    // Present -> DS2Fix's wrapper -> d3d9 -> the driver compiling a shader.
    std::vector<Frame> v = {F("nvgpucomp64.dll", Mod::System), F("nvd3dumx.dll", Mod::System),
                            F("d3d9.dll", Mod::System), F("dinput8.dll", Mod::Ours), F("Darksiders2.exe", Mod::Exe)};
    auto n = Classify(v);
    CHECK(n.label == "nvgpucomp64.dll (shader compile)");
    CHECK_FALSE(n.wait);
    // The driver waiting for the GPU.
    v = {F("ntdll.dll", Mod::System, 0x9d000, "NtWaitForSingleObject"), F("KERNELBASE.dll", Mod::System),
         F("nvd3dumx.dll", Mod::System), F("d3d9.dll", Mod::System), F("Darksiders2.exe", Mod::Exe)};
    CHECK(Classify(v).label == "nvd3dumx.dll (graphics driver, waiting)");
    // An overlay's hook doing its own work in Present.
    v = {F("ow-graphics-hook64.dll", Mod::Other), F("d3d9.dll", Mod::System), F("Darksiders2.exe", Mod::Exe)};
    CHECK(Classify(v).label == "ow-graphics-hook64.dll (Overwolf)");
    // A proxy d3d9 in the game folder.
    v = {F("d3d9.dll", Mod::GameDir), F("Darksiders2.exe", Mod::Exe)};
    CHECK(Classify(v).label == "d3d9.dll (proxy DLL)");
}

TEST_CASE("stall: waits, sleeps and disk I/O name their caller") {
    std::vector<Frame> v = {F("ntdll.dll", Mod::System, 0x9d000, "NtWaitForSingleObject"),
                            F("KERNELBASE.dll", Mod::System), F("Darksiders2.exe", Mod::Exe, 0x9e65ac)};
    auto n = Classify(v);
    CHECK(n.label == "WaitForSingleObject in exe+0x9e65ac");
    CHECK(n.wait);  // stall.cpp then samples the render thread
    v = {F("ntdll.dll", Mod::System, 0x9d000, "NtDelayExecution"), F("KERNELBASE.dll", Mod::System),
         F("dinput8.dll", Mod::Ours, 0x4120)};
    n = Classify(v);
    CHECK(n.label == "Sleep in DS2Fix+0x4120");
    CHECK_FALSE(n.wait);
    v = {F("ntdll.dll", Mod::System, 0x9d000, "NtReadFile"), F("KERNELBASE.dll", Mod::System),
         F("Darksiders2.exe", Mod::Exe, 0x1234)};
    CHECK(Classify(v).label == "disk I/O (ReadFile) in exe+0x1234");
    v = {F("ntdll.dll", Mod::System, 0x9d000, "NtWaitForAlertByThreadId"), F("Darksiders2.exe", Mod::Exe, 0x50)};
    n = Classify(v);
    CHECK(n.label == "lock / condition wait in exe+0x50");
    CHECK(n.wait);
}

TEST_CASE("stall: busy in the game, DS2Fix, Direct3D or a system DLL") {
    CHECK(Classify({F("Darksiders2.exe", Mod::Exe, 0x9bf77c)}).label == "game code exe+0x9bf77c");
    CHECK(Classify({F("dinput8.dll", Mod::Ours, 0x200)}).label == "DS2Fix code +0x200");
    CHECK(Classify({F("d3d9.dll", Mod::System), F("Darksiders2.exe", Mod::Exe)}).label == "d3d9.dll (Direct3D)");
    CHECK(Classify({F("ntdll.dll", Mod::System, 0x9d000, "NtWaitForSingleObject"), F("d3d9.dll", Mod::System),
                    F("Darksiders2.exe", Mod::Exe)})
              .label == "d3d9.dll (Direct3D, waiting)");
    CHECK(Classify({F("ucrtbase.dll", Mod::System), F("Darksiders2.exe", Mod::Exe, 0x77)}).label ==
          "ucrtbase.dll from exe+0x77");
    CHECK(Classify({}).label == "?");
}

TEST_CASE("stall: a frame's tally and the minute summary") {
    Tally t;
    for (int i = 0; i < 8; ++i) t.Add("nvgpucomp64.dll (shader compile)");
    t.Add("d3d9.dll (Direct3D)", 2);
    CHECK(t.Text() == "nvgpucomp64.dll (shader compile) 80%, d3d9.dll (Direct3D) 20%");
    t.Add("a");
    t.Add("b");
    t.Add("c");
    CHECK(t.Text(2) == "nvgpucomp64.dll (shader compile) 62%, d3d9.dll (Direct3D) 15%, other 23%");
    CHECK(Tally{}.Text().empty());
    Tally m;
    for (int i = 0; i < 4; ++i) m.Add("ow-graphics-hook64.dll (Overwolf)");
    m.Add("game code exe+0x10", 2);
    CHECK(MinuteText(m) == "stalls: 6, mostly in ow-graphics-hook64.dll (Overwolf) (4), then game code exe+0x10 (2)");
    CHECK(MinuteText(Tally{}).empty());
    Tally e;
    e.Add("a");
    e.Add("b");
    e.Add("c");
    CHECK(MinuteText(e) == "stalls: 3, each in another place, e.g. a; b");
}

TEST_CASE("stall: a wait passed through one of DS2Fix's import hooks names the game's caller too") {
    std::vector<Frame> v = {F("ntdll.dll", Mod::System, 0x9d000, "NtWaitForSingleObject"),
                            F("KERNELBASE.dll", Mod::System), F("dinput8.dll", Mod::Ours, 0xf1220),
                            F("Darksiders2.exe", Mod::Exe, 0x9f1000)};
    CHECK(Classify(v).label == "WaitForSingleObject in DS2Fix+0xf1220 from exe+0x9f1000");
}
