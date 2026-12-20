#pragma once
// Hooks into local test tools that live only on the developer's PC (not in the public repo). With their files present
// CMake defines DS2FIX_LOCAL_TOOLS and the real ones are used; otherwise these do nothing.
#ifdef DS2FIX_LOCAL_TOOLS
#include "framecap.h"
#include "testchannel.h"
#else
namespace framecap {
inline bool Recording() { return false; }
template <class... A> inline void OnDraw(A&&...) {}
template <class... A> inline void AfterDraw(A&&...) {}
template <class... A> inline void OnClear(A&&...) {}
template <class... A> inline void OnStretchRect(A&&...) {}
template <class... A> inline void OnColorFill(A&&...) {}
template <class... A> inline void OnSetRenderTarget(A&&...) {}
template <class... A> inline void OnSetDepthStencil(A&&...) {}
template <class... A> inline void OnPresent(A&&...) {}
inline void AfterPresent() {}
inline void OnBeforeReset() {}
template <class... A> inline void OnDarkening(A&&...) {}
}  // namespace framecap
namespace testchannel {
template <class... A> inline void Install(A&&...) {}
}  // namespace testchannel
#endif
