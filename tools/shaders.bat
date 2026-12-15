@echo off
rem Recompiles DS2Fix's embedded shaders (src\fixes\shaders\*.hlsl -> *_ps.h). Needs fxc.exe from the Windows SDK.
rem The generated headers are committed, so a normal build doesn't need this.
setlocal
set "ROOT=%~dp0.."
set "FXC=C:\Program Files (x86)\Windows Kits\10\bin\10.0.26100.0\x64\fxc.exe"
if not exist "%FXC%" (
    echo fxc.exe not found at "%FXC%"
    exit /b 1
)
"%FXC%" /nologo /O3 /T ps_2_0 /E main /Vn kSharpenPS /Fh "%ROOT%\src\fixes\shaders\sharpen_ps.h" "%ROOT%\src\fixes\shaders\sharpen.hlsl" || exit /b 1
"%FXC%" /nologo /O3 /T ps_2_0 /E main /Vn kPhotoPS /Fh "%ROOT%\src\fixes\shaders\photo_ps.h" "%ROOT%\src\fixes\shaders\photo.hlsl" || exit /b 1
"%FXC%" /nologo /O3 /T ps_2_0 /E main /Vn kBloomAddPS /Fh "%ROOT%\src\fixes\shaders\bloom_add_ps.h" "%ROOT%\src\fixes\shaders\bloom_add.hlsl" || exit /b 1
"%FXC%" /nologo /O3 /T vs_3_0 /E main /Vn kFullscreenVS /Fh "%ROOT%\src\fixes\shaders\fullscreen_vs.h" "%ROOT%\src\fixes\shaders\fullscreen_vs.hlsl" || exit /b 1
"%FXC%" /nologo /O3 /T ps_3_0 /E main /Vn kAoPS /Fh "%ROOT%\src\fixes\shaders\ao_ps.h" "%ROOT%\src\fixes\shaders\ao.hlsl" || exit /b 1
"%FXC%" /nologo /O3 /T ps_3_0 /E main /Vn kAoBlurPS /Fh "%ROOT%\src\fixes\shaders\ao_blur_ps.h" "%ROOT%\src\fixes\shaders\ao_blur.hlsl" || exit /b 1
"%FXC%" /nologo /O3 /T ps_2_0 /E main /Vn kColorFilterPS /Fh "%ROOT%\src\fixes\shaders\colorfilter_ps.h" "%ROOT%\src\fixes\shaders\colorfilter.hlsl" || exit /b 1
"%FXC%" /nologo /O3 /T ps_2_0 /E main /Vn kFlashTilesPS /Fh "%ROOT%\src\fixes\shaders\flash_tiles_ps.h" "%ROOT%\src\fixes\shaders\flash_tiles.hlsl" || exit /b 1
"%FXC%" /nologo /O3 /T ps_2_0 /E main /Vn kFlashAdaptPS /Fh "%ROOT%\src\fixes\shaders\flash_adapt_ps.h" "%ROOT%\src\fixes\shaders\flash_adapt.hlsl" || exit /b 1
"%FXC%" /nologo /O3 /T ps_2_0 /E main /Vn kFlashApplyPS /Fh "%ROOT%\src\fixes\shaders\flash_apply_ps.h" "%ROOT%\src\fixes\shaders\flash_apply.hlsl" || exit /b 1
"%FXC%" /nologo /O3 /T ps_2_0 /E main /Vn kDotPS /Fh "%ROOT%\src\fixes\shaders\dot_ps.h" "%ROOT%\src\fixes\shaders\dot.hlsl" || exit /b 1
"%FXC%" /nologo /O3 /T vs_3_0 /E EdgeVS /Vn kSmaaEdgeVS /Fh "%ROOT%\src\fixes\shaders\smaa_edge_vs.h" "%ROOT%\src\fixes\shaders\smaa.hlsl" || exit /b 1
"%FXC%" /nologo /O3 /T ps_3_0 /E EdgePS /Vn kSmaaEdgePS /Fh "%ROOT%\src\fixes\shaders\smaa_edge_ps.h" "%ROOT%\src\fixes\shaders\smaa.hlsl" || exit /b 1
"%FXC%" /nologo /O3 /T vs_3_0 /E WeightVS /Vn kSmaaWeightVS /Fh "%ROOT%\src\fixes\shaders\smaa_weight_vs.h" "%ROOT%\src\fixes\shaders\smaa.hlsl" || exit /b 1
"%FXC%" /nologo /O3 /T ps_3_0 /E WeightPS /Vn kSmaaWeightPS /Fh "%ROOT%\src\fixes\shaders\smaa_weight_ps.h" "%ROOT%\src\fixes\shaders\smaa.hlsl" || exit /b 1
"%FXC%" /nologo /O3 /T vs_3_0 /E BlendVS /Vn kSmaaBlendVS /Fh "%ROOT%\src\fixes\shaders\smaa_blend_vs.h" "%ROOT%\src\fixes\shaders\smaa.hlsl" || exit /b 1
"%FXC%" /nologo /O3 /T ps_3_0 /E BlendPS /Vn kSmaaBlendPS /Fh "%ROOT%\src\fixes\shaders\smaa_blend_ps.h" "%ROOT%\src\fixes\shaders\smaa.hlsl" || exit /b 1
"%FXC%" /nologo /O3 /T ps_3_0 /E main /Vn kFsrEasuPS /Fh "%ROOT%\src\fixes\shaders\fsr_easu_ps.h" "%ROOT%\src\fixes\shaders\fsr_easu.hlsl" || exit /b 1
"%FXC%" /nologo /O3 /T ps_3_0 /E main /Vn kFsrRcasPS /Fh "%ROOT%\src\fixes\shaders\fsr_rcas_ps.h" "%ROOT%\src\fixes\shaders\fsr_rcas.hlsl" || exit /b 1
