// No-op stand-ins for the fix modules' reload functions, so the settings registry can be unit tested without
// linking the hook code.
namespace fixes::fov { void Reload() {} }
namespace fixes::drawdistance { void Reload() {} }
namespace fixes::hud { void Reload() {} }
namespace fixes::framelimiter { void Reload() {} }
namespace fixes::gearscroll { void Reload() {} }
namespace fixes::introvideos { void Reload() {} }
namespace menu { void Reload() {} }
namespace fixes::waypoint { void Reload() {} }
namespace fixes::lightfade { void Reload() {} }
namespace fixes::postfx { void Reload() {} }
namespace fixes::cheats { void Reload() {} void AddGilt100k() {} void AddSkillPoint() {} void AddSkillPoints5() {} void LevelUp() {} void AddBoatmanCoins20() {} }
namespace fixes::itemhelp { void Reload() {} }
