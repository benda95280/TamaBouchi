#include "BenchmarkScene.h"
#include "GlobalMappings.h"
#include "Renderer.h"
#include "SceneManager.h"
#include "DebugUtils.h"
#include <U8g2lib.h>
#include <stdio.h>

BenchmarkScene::BenchmarkScene() {
    _autoCreateDialog = false;
    managesOwnDrawing = false;
}

void BenchmarkScene::onSceneInit() {
    _testData.init();
    _pages = {
        &_page0,
        &_page1,
        &_page2,
        &_page3,
        &_page4,
        &_page5,
        &_page6,
        &_page7,
        &_page8,
        &_page9,
        &_page10,
        &_page11,
        &_page12,
        &_page13,
        &_page14,
        &_page15
    };
}

void BenchmarkScene::onSceneEnter() {
    _currentPage = 0;
    runAllBenchmarks();
}

void BenchmarkScene::onSceneExit() {}
void BenchmarkScene::onSceneUpdate(unsigned long) {}

void BenchmarkScene::registerSceneInputs() {
    registerInput(EDGE_Button::LEFT, EDGE_Event::CLICK, [this]() {
        _currentPage = (_currentPage - 1 + TOTAL_PAGES) % TOTAL_PAGES;
        debugPrintf(DebugFeature::SYSTEM, "[Benchmark] Switched to Page %d/%d\r\n", _currentPage + 1, TOTAL_PAGES);
    });

    registerInput(EDGE_Button::RIGHT, EDGE_Event::CLICK, [this]() {
        _currentPage = (_currentPage + 1) % TOTAL_PAGES;
        debugPrintf(DebugFeature::SYSTEM, "[Benchmark] Switched to Page %d/%d\r\n", _currentPage + 1, TOTAL_PAGES);
    });

    registerInput(EDGE_Button::OK, EDGE_Event::CLICK, [this]() {
        runAllBenchmarks();
    });

    registerInput(EDGE_Button::OK, EDGE_Event::LONG_PRESS, [this]() {
        if (_gameContext && _gameContext->sceneManager) {
            _gameContext->sceneManager->popScene();
        }
    }, DLG_KEY_CANCEL);
}

void BenchmarkScene::runAllBenchmarks() {
    debugPrint(DebugFeature::SYSTEM, "\n=======================================================");
    debugPrintf(DebugFeature::SYSTEM, "=== FULL MASTER BENCHMARK SUITE (Pages 1 to %d) ===\r\n", TOTAL_PAGES);

    for (auto* page : _pages) {
        debugPrintf(DebugFeature::SYSTEM, "\r\n%s\r\n", page->getConsoleHeader());
        page->run(_testData);

        const BenchResult* res = page->getResults();
        size_t count = page->getResultCount();
        for (size_t i = 0; i < count; ++i) {
            debugPrintf(DebugFeature::SYSTEM, "  %-15s: %5u us | %5.1f cyc/op | %4.1fx\r\n",
                        res[i].name, res[i].totalUs, res[i].avgCycles, res[i].speedupVsBase);
        }
    }

    debugPrint(DebugFeature::SYSTEM, "=======================================================\n");
}

void BenchmarkScene::onSceneDraw(Renderer& renderer) {
    U8G2* u8g2 = static_cast<U8G2*>(renderer.getNativeDisplay());
    if (!u8g2) return;

    u8g2->setFont(FONT_SMALL);
    u8g2->setFontPosTop();
    u8g2->setDrawColor(1);

    if (_currentPage >= 0 && _currentPage < TOTAL_PAGES) {
        IBenchmarkPage* page = _pages[_currentPage];
        drawResultsPage(renderer, page->getTitle(), page->getResults(), page->getResultCount());
    }
}

void BenchmarkScene::drawResultsPage(Renderer& renderer, const char* title, const BenchResult* results, size_t count) {
    int rX = renderer.getXOffset();
    int rY = renderer.getYOffset();
    U8G2* u8g2 = static_cast<U8G2*>(renderer.getNativeDisplay());

    // Title banner
    u8g2->drawStr(rX + 2, rY + 1, title);
    u8g2->drawHLine(rX + 2, rY + 8, SCREEN_WIDTH - 4);

    // Results table (compact 6-7px line height)
    char buf[48];
    for (size_t i = 0; i < count; ++i) {
        int rowY = rY + 10 + static_cast<int>(i * 6);
        snprintf(buf, sizeof(buf), "%-11s:%3uus|%4.1fcy|%2.1fx",
                 results[i].name, results[i].totalUs, results[i].avgCycles, results[i].speedupVsBase);
        u8g2->drawStr(rX + 2, rowY, buf);
    }

    // Bottom navigation bar
    u8g2->drawHLine(rX + 2, rY + 54, SCREEN_WIDTH - 4);
    u8g2->drawStr(rX + 2, rY + 56, "L/R:Page OK:Run [Hold=X]");
}