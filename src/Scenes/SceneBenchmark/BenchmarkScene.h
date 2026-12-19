#pragma once

#include "../BaseGameScene.h"
#include "BenchmarkCommon.h"

// Pages 0 to 7
#include "Pages/BenchPage0_InvSqrt.h"
#include "Pages/BenchPage1_VecNorm.h"
#include "Pages/BenchPage2_SqrtAtan2.h"
#include "Pages/BenchPage3_MathRange.h"
#include "Pages/BenchPage4_SinPrng.h"
#include "Pages/BenchPage5_CoordCache.h"
#include "Pages/BenchPage6_FbLines.h"
#include "Pages/BenchPage7_CompressClip.h"

// Pages 8 to 15 (New Proposals)
#include "Pages/BenchPage8_BitReverse.h"
#include "Pages/BenchPage9_Unpack2Bpp.h"
#include "Pages/BenchPage10_ParticleSimd.h"
#include "Pages/BenchPage11_SlotAlloc.h"
#include "Pages/BenchPage12_CollisionAABB.h"
#include "Pages/BenchPage13_FastItoa.h"
#include "Pages/BenchPage14_PageFlipBlit.h"
#include "Pages/BenchPage15_StringHash.h"

// Pages 16 to 21 (Section 3 Performance Proposals)
#include "Pages/BenchPage16_FpuMacros.h"
#include "Pages/BenchPage17_PixelBlit.h"
#include "Pages/BenchPage18_WeatherRender.h"
#include "Pages/BenchPage19_NoisePrecomp.h"
#include "Pages/BenchPage20_LoopsAndLookup.h"
#include "Pages/BenchPage21_GeometryAndGauges.h"
#include "Pages/BenchPage22_SerialBurst.h"
#include "Pages/BenchPage23_RenderHotLoops.h"
#include "Pages/BenchPage24_GaugeAndSunLoops.h"
#include "Pages/BenchPage25_GaugeAndRleAlts.h"
#include "Pages/BenchPage26_ScanlineAndDither.h"
#include "Pages/BenchPage27_LotA_Render.h"
#include "Pages/BenchPage28_LotA_MasksMath.h"
#include "Pages/BenchPage29_RngCompare.h"
#include "Pages/BenchPage30_PrequelHotPaths.h"
#include "Pages/BenchPage31_AuditOpts.h"
#include "Pages/BenchPage32_BgCacheOpts.h"

class BenchmarkScene : public BaseGameScene {
public:
    BenchmarkScene();
    ~BenchmarkScene() override = default;

    void onSceneInit() override;
    void onSceneEnter() override;
    void onSceneExit() override;
    void onSceneUpdate(unsigned long deltaTime) override;
    void onSceneDraw(Renderer& renderer) override;
    void registerSceneInputs() override;

private:
    static constexpr int TOTAL_PAGES = 33;
    int _currentPage = 0;

    BenchmarkTestData _testData;

    BenchPage0_InvSqrt       _page0;
    BenchPage1_VecNorm       _page1;
    BenchPage2_SqrtAtan2     _page2;
    BenchPage3_MathRange     _page3;
    BenchPage4_SinPrng       _page4;
    BenchPage5_CoordCache    _page5;
    BenchPage6_FbLines       _page6;
    BenchPage7_CompressClip  _page7;
    BenchPage8_BitReverse    _page8;
    BenchPage9_Unpack2Bpp    _page9;
    BenchPage10_ParticleSimd _page10;
    BenchPage11_SlotAlloc    _page11;
    BenchPage12_CollisionAABB _page12;
    BenchPage13_FastItoa     _page13;
    BenchPage14_PageFlipBlit _page14;
    BenchPage15_StringHash   _page15;
    BenchPage16_FpuMacros    _page16;
    BenchPage17_PixelBlit    _page17;
    BenchPage18_WeatherRender _page18;
    BenchPage19_NoisePrecomp  _page19;
    BenchPage20_LoopsAndLookup _page20;
    BenchPage21_GeometryAndGauges _page21;
    BenchPage22_SerialBurst   _page22;
    BenchPage23_RenderHotLoops _page23;
    BenchPage24_GaugeAndSunLoops _page24;
    BenchPage25_GaugeAndRleAlts _page25;
    BenchPage26_ScanlineAndDither _page26;
    BenchPage27_LotA_Render       _page27;
    BenchPage28_LotA_MasksMath    _page28;
    BenchPage29_RngCompare        _page29;
    BenchPage30_PrequelHotPaths   _page30;
    BenchPage31_AuditOpts         _page31;
    BenchPage32_BgCacheOpts       _page32;

    std::array<IBenchmarkPage*, TOTAL_PAGES> _pages;

    void runAllBenchmarks();
    void drawResultsPage(Renderer& renderer, const char* title, const BenchResult* results, size_t count);
};