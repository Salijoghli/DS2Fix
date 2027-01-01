#include "padbindslogic.h"
#include <string>

// No-op stand-ins for the fix modules' reload functions, so the settings registry can be unit tested without
// linking the hook code.
namespace fixes::fov { void Reload() {} }
namespace fixes::renderer { bool DxvkAvailable() { return true; } bool VulkanOff() { return false; } std::string VulkanOffText() { return ""; } void TryVulkanAgain() {} const char* TryAgainStatus() { return ""; } }
namespace fixes::camera { void Reload() {} }
namespace fixes::blackbars { void Reload() {} }
namespace fixes::drawdistance { void Reload() {} }
namespace fixes::enemyinfo { void Reload() {} }
namespace fixes::possessedarmor { void Reload() {} }
namespace fixes::turnspeed { void Reload() {} }
namespace fixes::hud { float g_stubMinimapCorner = 0; float TakeMinimapCorner() { float x = g_stubMinimapCorner; g_stubMinimapCorner = 0; return x; } void Reload() {} bool PresetLayout(int, float (*)[3]) { return false; } }
namespace fixes::framelimiter { void Reload() {} }
namespace fixes::audio { void Reload() {} }
namespace fixes::captions { void Reload() {} }
namespace fixes::narration { void Reload() {} }
namespace fixes::gearscroll { void Reload() {} }
namespace fixes::keycombos { void Reload() {} }
namespace fixes::keymove { void Reload() {} bool SmoothEnabled() { return false; } }
namespace fixes::accessinput { void Reload() {} bool RemapOn() { return false; } }
namespace fixes::buttonart { void Reload() {} }
namespace fixes::padbinds { void Reset() {} bool Changeable(int) { return false; } ::padbinds::GearMode GearModeNow() { return ::padbinds::GearMode::Off; } void SetGear(::padbinds::GearMode) {} ::padbinds::Layout Current() { return {}; } ::padbinds::Gear GearButtons() { return {}; } }
namespace fixes::gun { void Reload() {} }
namespace fixes::introvideos { void Reload() {} }
namespace fixes::savebackup { void Reload() {} bool Enabled() { return true; } }
namespace fixes::cutsceneskip { void Reload() {} }
namespace menu { void Reload() {} }
namespace diag { void ExportPrompt() {} const char* ExportStatus() { return ""; } const char* ExportPageStatus() { return ""; } }
namespace menu::cameditor { void Open() {} bool Available() { return true; } }
namespace menu::bosslist { void Open() {} bool Available() { return true; } }
namespace fixes::waypoint { void Reload() {} }
namespace fixes::collectibles { void Reload() {} }
namespace fixes::inventory { void Reload() {} }
namespace fixes::lightfade { void Reload() {} }
namespace fixes::postfx { void Reload() {} }
namespace fixes::sacrifice { void Reload() {} bool Enabled() { return true; } }
namespace fixes::shop { void Reload() {} }
namespace fixes::cutweapons { void Reload() {} }
namespace fixes::randomizer { void Reload() {} bool Enabled() { return false; } }
namespace fixes::cheats { void Reload() {} void AddGilt100k() {} void AddSkillPoint() {} void LevelUp() {} void MaxLevel() {} void AddBoatmanCoins20() {} bool Enabled() { return false; } void CollectBookOfTheDead() {} void CollectLostRelics() {} void CollectStonebites() {} void CollectGnomes() {} void CollectArbiterScrolls() {} const char* LostRelicsStatus() { return ""; } const char* StonebitesStatus() { return ""; } }
namespace fixes::levelscaling { void Reload() {} bool Enabled() { return false; } }
namespace fixes::appearance { void Reload() {} bool ChoiceAvailable(const wchar_t*, const wchar_t*) { return true; } const char* StatusShoulders() { return ""; } const char* StatusChest() { return ""; } const char* StatusGloves() { return ""; } const char* StatusBoots() { return ""; } const char* StatusPrimary() { return ""; } const char* StatusSecondary() { return ""; } }
namespace fixes::appearancemenu { void OpenCatalogAction() {} bool CatalogAvailable() { return true; } }
// The longest texts the rows can show.
namespace fixes::lookset { void Reload() {} const char* PadText(const wchar_t* c) { return c && *c == L'W' ? "LB+D-pad down" : "Off"; } }
namespace fixes::modversion { void Reload() {} }
namespace fixes::warhunt { void Reload() {} }
namespace fixes::subtitles { void Reload() {} bool BackgroundOn() { return true; } }
namespace fixes::menutext { void Reload() {} }
namespace fixes::stonetable { void Reload() {} }
namespace buildcheck { bool NoticeActive() { return false; } std::string NoticeText() { return ""; } void ShowNotice() {} }
