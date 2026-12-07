#include "SatouScene.h"
#include "BossHitDebugDraw.h"
#include "Input.h"
#include "TextManager.h"
#include <cmath>
#include "LineManager.h"
#include "GameTime.h"
#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

using namespace TuboEngine;

namespace {
	constexpr float kDegToRad = 3.14159265f / 180.0f;

	// ステージ（地面の円）をラインで描く
	void DrawStageCircle(float radius, const TuboEngine::Math::Vector4& color) {
		constexpr int kDivisions = 96;
		constexpr float kTwoPi = 6.28318530718f;
		LineManager* lm = LineManager::GetInstance();
		for (int i = 0; i < kDivisions; ++i) {
			const float a0 = kTwoPi * static_cast<float>(i) / kDivisions;
			const float a1 = kTwoPi * static_cast<float>(i + 1) / kDivisions;
			lm->DrawLine({ std::cos(a0) * radius, 0.0f, std::sin(a0) * radius }, { std::cos(a1) * radius, 0.0f, std::sin(a1) * radius }, color);
		}
	}
} // namespace


// =============================================================================
//  Initialize
// =============================================================================
void SatouScene::Initialize() {
	// ※ Camera はグローバルにも前方宣言があるため TuboEngine:: を明示する。
	camera_ = std::make_unique<TuboEngine::UniversalCamera>();
	SetupCamera();
	debugCamera_ = std::make_unique<DebugCamera>();

	axis_ = std::make_unique<Object3d>();
	axis_->Initialize("axis/axis.obj");
	axis_->SetCamera(camera_->GetCamera());
	axis_->SetPosition({ 0.0f, 0.0f, 0.0f });

	warningRenderer_.Initialize(camera_->GetCamera());

	boss_ = std::make_unique<Boss>();
	boss_->Initialize(camera_->GetCamera(), { 0.0f, 0.0f, 0.0f });
	boss_->SetStageRadius(stageRadius_);

	player_ = std::make_unique<Player>();
	player_->Initialize(camera_->GetCamera());
	// ボスを中心に旋回させる
	//player_->SetOrbitCenter(boss_->GetCenter());
	//player_->SetDistanceRange(minDistance_, stageRadius_);
	
	
	// 攻撃が当たったら自機にダメージ（無敵・ダッシュ中の判定は Player 側で行う）
	boss_->SetHitCallback([this](float damage) { player_->TakeDamage(damage); });

	// 追従先 = 自機、ロックオン先 = ボス。
	// ロックオン中のカメラは「自機の後ろから、ボスの方向」を向くので、ボス → 自機 → カメラ が一直線に並ぶ
	camera_->AddTarget("player", [this] { return player_->GetPlayerData().transform.translate; });
	camera_->AddTarget("boss", [this] { return boss_->GetCenter(); });
	camera_->SetTarget("player", 0.0f);
	camera_->SetViewMode(TuboEngine::UniversalCamera::ViewMode::Behind, 0.0f);
	camera_->LockOn("boss", 0.0f);
	camera_->Update(0.0f);
}

// =============================================================================
//  Update
// =============================================================================
void SatouScene::Update() {
	const float dt = TuboEngine::Time::DeltaTime();

	// カメラ（ボス → 自機 → カメラ の一直線）。
	// Object3d は Update 時のカメラで行列を作るので、オブジェクトより先に更新する（追従は前フレームの位置）
	camera_->Update(dt);
	debugCamera_->Update(camera_->GetCamera());
	axis_->Update();
	warning_.Update((1.0f / 60.0f) * warnTimeScale_);
	warningRenderer_.Update(warning_);

	// プレイヤ―更新処理（移動・ダッシュ・HP）。ボスを中心に旋回する
	//player_->SetOrbitCenter(boss_->GetCenter());
	//player_->SetDistanceRange(minDistance_, stageRadius_);
	player_->Update();

	// ボス：自機の位置と大きさを渡して更新（攻撃範囲のラインもここで描かれる）
	const Math::Vector3 playerPos = player_->GetPlayerData().transform.translate; // 位置の取り方は、前回直した方（モデルから取る形）に揃える
	boss_->SetStageRadius(stageRadius_);
	boss_->SetTarget(playerPos, playerRadius_);
	boss_->Update(dt);
	DrawStageCircle(stageRadius_, { 0.6f, 0.6f, 0.6f, 1.0f });

	TextManager::GetInstance()->UpdateAll();
}

// =============================================================================
//  描画フェーズ
// =============================================================================
void SatouScene::Object3DDraw() {
	axis_->Draw();
	// プレイヤ―描画処理
	player_->Draw();
	using namespace BossHitDebug;
	using Vec3 = TuboEngine::Math::Vector3;

	const Vec3 boss = boss_->GetCenter();
	const Vec3 player = player_->GetPlayerObject()->GetPosition();

	// 角度(度) → 向きベクトル（0度 = +Z、時計回りに増える）
	auto dirOf = [](float deg) { return Vec3{ std::sin(deg * kDegToRad), 0.0f, std::cos(deg * kDegToRad) }; };

	// --- 形状データを作り、判定する（本番のGP-16〜24でもこの形で使う想定） ---
	BossHit::Circle circle{ boss, circleRadius_ };
	BossHit::Beam beam{ boss, dirOf(beamAngle_), beamLength_, beamWidth_ };
	BossHit::Fan fan{ boss, dirOf(bossYaw_), fanRadius_,BossHit::WarningRenderer::FanPresetRad(warnFanIdx_) };
	BossHit::Bullet bullet{ {bulletX_, 0.0f, bulletZ_}, bulletRadius_ };

	hitCircle_ = BossHit::HitCircle(circle, player, playerRadius_);
	hitBeam_ = BossHit::HitBeam(beam, player, playerRadius_);
	hitFan_ = BossHit::HitFan(fan, player, playerRadius_);
	hitBullet_ = BossHit::HitBullet(bullet, player, playerRadius_);

	// --- 描画（当たっていれば赤、外れていれば白） ---
	if (showCircle_) DrawCircle(circle, Color(hitCircle_));
	if (showBeam_) {
		DrawBeam(beam, Color(hitBeam_));
		// 自機の大きさ分を足した「実際に効く幅」を薄く表示
		DrawBeam(beam, { 0.5f, 0.5f, 0.5f, 1.0f }, playerRadius_);
	}
	if (showFan_) DrawFan(fan, Color(hitFan_));
	if (showBullet_) DrawBullet(bullet, Color(hitBullet_));

	if (warnStart_) {
		warnStart_ = false;
		BossHit::Shape s = (warnType_ == 0) ? BossHit::Shape{ circle }
			: (warnType_ == 1) ? BossHit::Shape{ beam }
		: BossHit::Shape{ fan };
		warning_.Start(s, warnTelegraph_, warnHitSec_);
	}

	if (warning_.IsActive()) {
		bool hitPhase = warning_.IsHitActive();
		DrawShape(warning_.GetShape(), { 1.0f, 0.4f, 0.4f, 1.0f });                               // 外枠
		DrawShape(warning_.GetFillShape(), hitPhase ? Vec4{ 1, 1, 1, 1 } : Vec4{ 1, 0, 0, 1 });     // 広がる塗り
		if (hitPhase) warnHitResult_ = BossHit::Hit(warning_.GetShape(), player, playerRadius_);
	}

	warningRenderer_.Draw();

	// 自機（緑の球）とボス位置（黄）
	TuboEngine::LineManager::GetInstance()->DrawSphere(player, playerRadius_, { 0.0f, 1.0f, 0.0f, 1.0f }, 16);
	TuboEngine::LineManager::GetInstance()->DrawSphere(boss, 0.3f, { 1.0f, 1.0f, 0.0f, 1.0f }, 8);
}

void SatouScene::SpriteDraw() {
	TextManager::GetInstance()->DrawAll();
	// ボスHPゲージの描画
	boss_->DrawUI();
	player_->DrawUI();
}

void SatouScene::ParticleDraw() {}

void SatouScene::SetupCamera()
{
	// 仕様書の値：自機の後方 10m、注視点は自機から 45% ボス寄り・高さ 2.5m、追従の速さ 8、画角 60°
	constexpr float kBackDistance = 10.0f; // 自機からカメラまでの水平距離
	constexpr float kPitchDeg = 20.0f;     // 見下ろす角度
	constexpr float kLookRatio = 0.45f;    // 注視点を自機からボス寄りにする割合
	constexpr float kDegToRad = 3.14159265f / 180.0f;
	const float cosPitch = std::cos(kPitchDeg * kDegToRad);

	TuboEngine::UniversalCamera::Preset& preset = camera_->GetPreset(TuboEngine::UniversalCamera::ViewMode::Behind);
	preset.distance = kBackDistance / cosPitch; // 注視点からの距離（斜め）
	preset.pitchDeg = kPitchDeg;
	preset.yawOffsetDeg = 0.0f; // 真後ろからずらさない（ずらすと一直線にならない）
	preset.lookHeight = 2.5f;   // 注視点の高さ
	preset.shoulder = 0.0f;     // 肩越しの横ずれなし（ずらすと一直線にならない）
	preset.lookAhead = 0.0f;
	preset.followYaw = true;
	preset.followSpeed = 8.0f; // 追従の速さ
	preset.fovDeg = 60.0f;     // 画角

	// 注視点がボス寄りにずれた分だけカメラを引き、自機とカメラの水平距離を一定（kBackDistance）に保つ
	camera_->lockOnLookWeight = kLookRatio;
	camera_->lockOnExtraDistance = kLookRatio / cosPitch;
	camera_->lockOnMaxExtraDistance = 1000.0f;
}

// =============================================================================
//  ImGui（Debug ビルドのみ）
// =============================================================================
void SatouScene::ImGuiDraw() {
#ifdef USE_IMGUI
	axis_->DrawImGui("3D Object : axis");
	if (ImGui::Begin("Player")) {
		ImGui::DragFloat("Stage radius", &stageRadius_, 0.1f, 1.0f, 100.0f);
		ImGui::DragFloat("Min distance", &minDistance_, 0.1f, 0.0f, stageRadius_);
		ImGui::Separator();
		player_->DrawImGui();
	}
	boss_->DrawImGui();
	player_->DrawImGuiHPGauge();
	//ImGui::Begin("BossHit Test");


	debugCamera_->DrawImGui();

	if (ImGui::CollapsingHeader("Player", ImGuiTreeNodeFlags_DefaultOpen)) {
		ImGui::SliderFloat("x", &playerX_, -15.0f, 15.0f);
		ImGui::SliderFloat("z", &playerZ_, -15.0f, 15.0f);
		ImGui::SliderFloat("radius", &playerRadius_, 0.1f, 2.0f);
	}

	auto hitText = [](const char* name, bool hit) {
		ImGui::TextColored(hit ? ImVec4(1, 0.2f, 0.2f, 1) : ImVec4(0.7f, 0.7f, 0.7f, 1), "%s : %s", name, hit ? "HIT" : "-");
		};

	if (ImGui::CollapsingHeader("Circle", ImGuiTreeNodeFlags_DefaultOpen)) {
		ImGui::Checkbox("show##c", &showCircle_);
		ImGui::SliderFloat("radius##c", &circleRadius_, 0.5f, 15.0f);
		//hitText("circle", hitCircle_);
	}
	if (ImGui::CollapsingHeader("Beam", ImGuiTreeNodeFlags_DefaultOpen)) {
		ImGui::Checkbox("show##b", &showBeam_);
		ImGui::SliderFloat("angle(deg)##b", &beamAngle_, -180.0f, 180.0f);
		ImGui::SliderFloat("length##b", &beamLength_, 1.0f, 20.0f);
		ImGui::SliderFloat("width##b", &beamWidth_, 0.2f, 6.0f);
		//hitText("beam", hitBeam_);
	}
	if (ImGui::CollapsingHeader("Fan", ImGuiTreeNodeFlags_DefaultOpen)) {
		ImGui::Checkbox("show##f", &showFan_);
		ImGui::SliderFloat("boss yaw(deg)##f", &bossYaw_, -180.0f, 180.0f);
		ImGui::SliderFloat("radius##f", &fanRadius_, 0.5f, 15.0f);
		static const char* kFanLabels[] = { "30", "45", "60", "90", "120", "180", "270" };
		static_assert(IM_ARRAYSIZE(kFanLabels) == BossHit::WarningRenderer::kFanPresetCount, "プリセット数とラベル数を揃える");
		ImGui::Combo("angle(deg)##f", &warnFanIdx_, kFanLabels, IM_ARRAYSIZE(kFanLabels));

		//hitText("fan", hitFan_);
	}
	if (ImGui::CollapsingHeader("Bullet", ImGuiTreeNodeFlags_DefaultOpen)) {
		ImGui::Checkbox("show##u", &showBullet_);
		ImGui::SliderFloat("x##u", &bulletX_, -15.0f, 15.0f);
		ImGui::SliderFloat("z##u", &bulletZ_, -15.0f, 15.0f);
		ImGui::SliderFloat("radius##u", &bulletRadius_, 0.1f, 3.0f);
		hitText("bullet", hitBullet_);
	}
	if (ImGui::CollapsingHeader("Warning", ImGuiTreeNodeFlags_DefaultOpen)) {
		ImGui::Combo("shape", &warnType_, "Circle\0Beam\0Fan\0");
		ImGui::SliderFloat("telegraph(s)", &warnTelegraph_, 0.2f, 5.0f);
		ImGui::SliderFloat("hit window(s)", &warnHitSec_, 0.02f, 0.5f);
		ImGui::SliderFloat("time scale", &warnTimeScale_, 0.1f, 2.0f);
		if (ImGui::Button("Start")) warnStart_ = true;
		ImGui::SameLine();
		if (ImGui::Button("Cancel")) warning_.Cancel();
		ImGui::Text("progress: %.2f", warning_.GetProgress());
		ImGui::TextColored(warnHitResult_ ? ImVec4(1, 0.2f, 0.2f, 1) : ImVec4(0.7f, 0.7f, 0.7f, 1),
			"last hit: %s", warnHitResult_ ? "HIT" : "MISS");
	}
	if (ImGui::CollapsingHeader("Boss -> Player", ImGuiTreeNodeFlags_DefaultOpen)) {
		ImGui::DragFloat("Stage radius", &stageRadius_, 0.1f, 1.0f, 100.0f);
		ImGui::Text("hits: %d  last: %.1f  total: %.1f", bossHitCount_, lastBossDamage_, totalBossDamage_);
		if (ImGui::Button("Reset hits")) { bossHitCount_ = 0; lastBossDamage_ = 0.0f; totalBossDamage_ = 0.0f; }
	}
	ImGui::End();
#endif
}

// =============================================================================
//  Finalize
// =============================================================================
void SatouScene::Finalize() {
	// TextManager はシングルトンでシーンを越えて生存するため、退場時に片付ける。
	TextManager::GetInstance()->ClearAllTexts();
	TextManager::GetInstance()->ClearAllSprites();
}