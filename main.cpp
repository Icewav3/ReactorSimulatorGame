#include <memory>
#include "raylib.h"
#include "Classes/Management/CanvasManager.h"
#include "Classes/Management/GameManager.h"
#include "Classes/Reactor/ReactorManager.h"
#include "Classes/UI/DebugOverlay.h"
#include "Classes/UI/KineticsPanel.h"
#include "Classes/UI/VirtualScreen.h"
#ifdef REACTOR_DEBUG
#include "implot.h"
#include "rlImGui.h"
#endif

int main() {
	constexpr int kInitialWidth = 1920;
	constexpr int kInitialHeight = 1080;

	SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_BORDERLESS_WINDOWED_MODE);
	InitWindow(kInitialWidth, kInitialHeight, "Reactor Simulator");
	SetTargetFPS(60);

	// Win11 + FLAG_BORDERLESS_WINDOWED_MODE: the GL framebuffer draws into a
	// ~25px title-bar strip that GetMousePosition reports below. Correcting at
	// the raylib input layer fixes every consumer at once (VirtualScreen AND
	// rlImGui, which reads GetMouseX/Y directly). Single source of truth.
	SetMouseOffset(0, 25);

	// Virtual framebuffer must be created after InitWindow (needs GL context).
	VirtualScreen::Init();

#ifdef REACTOR_DEBUG
	// Dear ImGui + ImPlot debug tooling. rlImGui owns the imgui context + raylib
	// backend; ImPlot rides on that same context, so create it after rlImGuiSetup.
	rlImGuiSetup(true);
	ImPlot::CreateContext();
#endif

	GameManager gameManager;
	CanvasManager canvasManager;
	std::unique_ptr<ReactorManager> reactorManager;

#ifdef REACTOR_DEBUG
	// Transient "snapshot saved" confirmation (F2). Holds the seconds remaining
	// on the flash and the index of the last dump so the toast can show #N.
	float snapshotFlash = 0.0f;
	int   snapshotCount = 0;
#endif

	while (!WindowShouldClose()) {
		const float deltaTime = GetFrameTime();
		const GameScene currentScene = gameManager.GetCurrentScene();
		DebugOverlay::Update();

#ifdef REACTOR_DEBUG
		// F2: append a full sim snapshot to reactor_snapshot.txt for calibration.
		if (reactorManager && IsKeyPressed(KEY_F2)) {
			snapshotCount = reactorManager->DumpDebugSnapshot(GetTime());
			snapshotFlash = 3.0f; // seconds the on-screen toast stays up
			TraceLog(LOG_INFO, "F2: reactor snapshot appended to reactor_snapshot.txt");
		}
#endif

		if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) {
			switch (currentScene) {
				case GameScene::MAIN_MENU:
					gameManager.SetScene(GameScene::INTRO_SEQUENCE);
					break;

				case GameScene::INTRO_SEQUENCE:
					reactorManager = std::make_unique<ReactorManager>();
					gameManager.Reset();
					canvasManager.ResetPlayConsole();
					gameManager.SetScene(GameScene::PLAYING);
					break;

				case GameScene::END_SCREEN:
					reactorManager.reset();
					gameManager.Reset();
					break;

				case GameScene::PLAYING:
					break;
			}
		}

		if (currentScene == GameScene::PLAYING && reactorManager) {
			gameManager.Update(deltaTime, reactorManager.get());
			reactorManager->Update(deltaTime);
		}

		BeginDrawing();
		VirtualScreen::Begin();

		switch (currentScene) {
			case GameScene::MAIN_MENU:
				canvasManager.RenderMainMenu();
				break;

			case GameScene::INTRO_SEQUENCE:
				canvasManager.RenderIntroSequence();
				break;

			case GameScene::PLAYING:
				if (reactorManager) {
					canvasManager.RenderPlayMode(reactorManager.get(), &gameManager, deltaTime);
				}
				break;

			case GameScene::END_SCREEN:
				canvasManager.RenderEndScreen(gameManager.GetStatistics());
				break;
		}

		DebugOverlay::DrawHUD();
		VirtualScreen::End();
		VirtualScreen::Present();

#ifdef REACTOR_DEBUG
		// ImGui pass — real screen space, on top of the presented frame (after
		// Present, before EndDrawing). The kinetics panel rides the same F3 toggle
		// as the rest of the debug overlay.
		rlImGuiBegin();
		if (reactorManager && DebugOverlay::IsEnabled()) {
			KineticsPanel::Draw(reactorManager->GetReactor(),
			                    reactorManager->GetMutableTunables());
		}
		rlImGuiEnd();

		// Snapshot toast — drawn last so it sits on top of everything, in real
		// window space (VirtualScreen already presented). Fades out over its
		// final second. Anchored bottom-left (clear of the top-left debug HUDs)
		// with small fonts so the absolute path doesn't clip off-screen.
		if (snapshotFlash > 0.0f) {
			snapshotFlash -= deltaTime;
			const float k = snapshotFlash < 1.0f ? snapshotFlash : 1.0f; // 0..1 fade
			const unsigned char a = static_cast<unsigned char>(255.0f * k);
			const int sh = GetScreenHeight();
			DrawText(TextFormat("\xE2\x97\x8F SNAPSHOT #%d SAVED", snapshotCount),
			         14, sh - 44, 20, Color{230, 40, 40, a});
			DrawText(TextFormat("%s/reactor_snapshot.txt", GetWorkingDirectory()),
			         14, sh - 22, 14, Color{220, 220, 220, a});
		}
#endif
		EndDrawing();
	}

#ifdef REACTOR_DEBUG
	ImPlot::DestroyContext();
	rlImGuiShutdown();
#endif
	VirtualScreen::Shutdown();
	CloseWindow();
	return 0;
}
