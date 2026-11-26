// No-op stand-ins for the fix modules' reload functions, so the settings registry can be unit tested without
// linking the hook code.
namespace fixes::fov { void Reload() {} }
namespace fixes::hud { void Reload() {} }
namespace fixes::framelimiter { void Reload() {} }
namespace fixes::gearscroll { void Reload() {} }
namespace menu { void Reload() {} }
namespace fixes::waypoint { void Reload() {} }
