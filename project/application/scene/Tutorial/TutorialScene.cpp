#include "TutorialScene.h"
#include "Player/MeleeFeature.h"
#include "GameScenes.h"
#include "Game/GameScene.h"
#include "GameTime.h"
#include "Input.h"
#include "LineManager.h"
#include "SceneManager.h"
#include "TextManager.h"
#include "TextObject.h"
#include "WinApp.h"
#include "EditorObjects.h"
#include "Player/Equipment/EquipmentManager.h"
#include <algorithm>
#include <cmath>
#include <string>
#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

using namespace TuboEngine;

namespace {
	// テキストのレイアウト（TextManager の JSON）
	constexpr char kTextLayoutPath[] = "Resources/Text/Tutorial.json";

	// ステップの id（テキストの name「step_<id>_title」「step_<id>_body」に使う。enum Step の並びと対応）
	constexpr const char* kStepIds[] = { "move", "melee", "ranged", "power", "shield", "core" };

	// ボスの攻撃をゆっくりにする倍率（仕様書 6-2：チュートリアル中の速度倍率）
	constexpr float kTutorialBossSpeed = 0.6f;
	// ボスが待機に戻ってから、次の全方位爆撃を出すまでの時間（秒）
	constexpr float kBossAttackInterval = 1.5f;

	// 移動のステップを達成するのに動く距離（m）
	constexpr float kMoveDistanceGoal = 15.0f;
	// 出力の調整のステップを達成するのに変える配分の量（4 部位の差の合計）
	constexpr float kEnergyChangeGoal = 30.0f;

	// テキストのフェードインの長さ（秒）
	constexpr float kTextFadeTime = 0.3f;

	// 地面の高さ / プレイヤー（block.obj は 2x2x2 の箱）の中心から足元までの高さ（GameScene と同じ）
	constexpr float kGroundHeight = 0.0f;
	constexpr float kPlayerHalfHeight = 1.0f;

	// ステージの縁をラインで描く（GameScene と同じ）
	void DrawStageCircle(float radius, const Math::Vector4& color) {
		constexpr int kDivisions = 96;
		constexpr float kTwoPi = 6.28318530718f;
		LineManager* lm = LineManager::GetInstance();
		for (int i = 0; i < kDivisions; ++i) {
			const float a0 = kTwoPi * static_cast<float>(i) / kDivisions;
			const float a1 = kTwoPi * static_cast<float>(i + 1) / kDivisions;
			lm->DrawLine({ std::cos(a0) * radius, kGroundHeight, std::sin(a0) * radius },
				{ std::cos(a1) * radius, kGroundHeight, std::sin(a1) * radius }, color);
		}
	}

	// 決定入力（Enter / A ボタン / START）のトリガー
	bool TriggerDecide() {
		Input* in = Input::GetInstance();
		bool decide = in->TriggerKey(DIK_RETURN) || in->TriggerKey(DIK_NUMPADENTER);
		XINPUT_STATE cur{}, prev{};
		if (in->GetJoystickState(0, cur) && in->GetJoystickStatePrevious(0, prev)) {
			auto trigger = [&](WORD mask) { return (cur.Gamepad.wButtons & mask) && !(prev.Gamepad.wButtons & mask); };
			if (trigger(XINPUT_GAMEPAD_A) || trigger(XINPUT_GAMEPAD_START)) {
				decide = true;
			}
		}
		return decide;
	}
} // namespace

// =============================================================================
//  Initialize
// =============================================================================
void TutorialScene::Initialize() {
	pendingScene_ = -1;
	fadeScreen_ = std::make_unique<FadeScreen>();
	fadeScreen_->Initialize(); // 入場は黒からフェードイン

	// ---- カメラ（GameScene と同じプリセットを使う） ----
	camera_ = std::make_unique<TuboEngine::UniversalCamera>();
	if (!camera_->LoadPresets("Resources/Camera/presets.json", /*logIfMissing*/ false)) {
		auto& behind = camera_->GetPreset(TuboEngine::UniversalCamera::ViewMode::Behind);
		behind.distance = 16.0f;
		behind.pitchDeg = 22.0f;
		behind.lookHeight = 1.0f;
		behind.fovDeg = 35.0f;
	}

	// ---- 地形 ----
	terrain_ = std::make_unique<Object3d>();
	terrain_->Initialize("terrain/terrain.obj");
	terrain_->SetCamera(camera_->GetCamera());
	terrain_->SetPosition({ 0.0f, kGroundHeight, 0.0f });
	terrain_->SetScale({ stageRadius_, 1.0f, stageRadius_ });

	// ---- プレイヤー ----
	player_ = std::make_unique<Player>();
	player_->Initialize(camera_->GetCamera());
	{
		Object3d* playerObject = player_->GetPlayerObject();
		Math::Vector3 pos = playerObject->GetPosition();
		pos.y = kGroundHeight + kPlayerHalfHeight;
		playerObject->SetPosition(pos);
	}

	// ---- 装備（シールド・近距離攻撃・遠距離攻撃） ----
	EquipmentManager::GetInstance()->Initialize(camera_->GetCamera());

	// ---- ブースター ----
	booster_ = std::make_unique<PlayerBooster>();
	// プレイヤー機のモデル。読めたら、噴射の位置を背中の噴射口に合わせる（コーンのノズルは描かない）
	if (playerMech_.Initialize(camera_->GetCamera())) {
		booster_->SetMountOffset(0, PlayerMech::kBoosterMountRight);
		booster_->SetMountOffset(1, PlayerMech::kBoosterMountLeft);
		booster_->SetNozzleScale({ 0.15f, 0.2f, 0.15f });
	} else {
		booster_->SetMountOffset(0, { 0.6f, 0.3f, -1.0f });  // 右
		booster_->SetMountOffset(1, { -0.6f, 0.3f, -1.0f }); // 左
	}
	booster_->Initialize(player_->GetPlayerObject(), camera_->GetCamera());
	booster_->SetGroundHeight(kGroundHeight);

	// ---- ボス：自分では攻撃を選ばず、ステップに合わせて攻撃を出す。チュートリアル中はゆっくり ----
	boss_ = std::make_unique<Boss>();
	boss_->SetAutoAttack(false);
	boss_->Initialize(camera_->GetCamera(), { 0.0f, kGroundHeight, 0.0f });
	boss_->SetStageRadius(stageRadius_);
	boss_->SetSpeedScale(kTutorialBossSpeed);
	boss_->SetHitCallback([this](float damage) { OnBossHit(damage); });
	// チュートリアルではボスは倒れない（HP は 1 より下げない）
	boss_->SetHpFloor(1.0f);

	// ---- レティクル（出力配分のゲージ付き） ----
	TuboEngine::WinApp* winApp = TuboEngine::WinApp::GetInstance();
	reticle_.SetCenter({ winApp->GetClientWidth() * 0.5f, winApp->GetClientHeight() * 0.5f });
	reticle_.Initialize();

	// ---- カメラの追従対象。チュートリアルは最初からボスにロックオンしておく（Q で切り替えられる） ----
	camera_->AddTarget("player", [this] {
		Math::Vector3 pos = player_->GetPlayerObject()->GetPosition();
		pos.y -= kPlayerHalfHeight;
		return pos;
		});
	camera_->AddTarget("boss", [this] { return boss_->GetObject3d()->GetPosition(); });
	camera_->SetTarget("player", 0.0f);
	camera_->SetViewMode(TuboEngine::UniversalCamera::ViewMode::Behind, 0.0f);
	camera_->LockOn("boss", 0.0f);
	camera_->Update(0.0f);

	// ---- テキスト（すべて JSON に定義してある） ----
	TextManager::GetInstance()->LoadTextLayout(kTextLayoutPath);
	RefreshTextRefs();

	EnterStep(kStepMove);
}

// =============================================================================
//  Update
// =============================================================================
void TutorialScene::Update() {
	const float dt = TuboEngine::Time::DeltaTime();
	stepTimer_ += dt;

	// ImGui の TextManager パネルでレイアウトを読み込み直したら、テキストを取り直す
	if (TextManager::GetInstance()->GetLayoutRevision() != textRevision_) {
		RefreshTextRefs();
	}

	// ---- キャラクター ----
	UpdateBossForStep(dt);
	UpdateCharacters(dt);

	// ---- 進行（フェードアウト中は受け付けない） ----
	if (pendingScene_ < 0) {
		UpdateStepProgress();
		if (step_ < kStepCount) {
			// 達成したら次へ。Enter キーはどのステップでも「次へ」（仮）
			if (IsStepCompleted(step_) || Input::GetInstance()->TriggerKey(DIK_RETURN)) {
				EnterStep(NextStep(step_, +1));
			}
		} else if (stepTimer_ >= kTextFadeTime && TriggerDecide()) {
			// 完了の表示中に決定で戦闘へ（登場演出から）
			GoToBattle();
		}
	}

	// ---- テキスト ----
	UpdateTextVisual();
	TextManager::GetInstance()->UpdateAll();

	// ---- フェード（真っ黒になったらシーンを切り替える） ----
	fadeScreen_->Update();
	if (pendingScene_ >= 0 && fadeScreen_->IsFadeOuting()) {
		SceneManager::GetInstance()->ChangeScene(pendingScene_);
	}
}

// =============================================================================
//  キャラクター（GameScene::Update と同じ流れ）
// =============================================================================
void TutorialScene::UpdateCharacters(float dt) {
	// ---- Q でボスにロックオン切り替え ----
	if (Input::GetInstance()->TriggerKey(DIK_Q)) {
		if (camera_->IsLockedOn()) {
			camera_->ClearLockOn();
		} else {
			camera_->LockOn("boss");
		}
	}
	if (camera_->IsLockedOn()) {
		const Math::Vector3 bossPos = boss_->GetObject3d()->GetPosition();
		player_->GetMovement()->SetLockOnTarget(bossPos);
		booster_->SetFaceTarget(bossPos);
	} else {
		player_->GetMovement()->ClearLockOnTarget();
		booster_->ClearFaceTarget();
	}

	// ---- プレイヤー ----
	player_->Update();
	ClampPlayerToStage();

	booster_->Update(player_->GetEnergyOutput()->GetBoosterOutputRate(), player_->GetMovement()->IsDashing());
	Object3d* playerObject = player_->GetPlayerObject();
	Math::Vector3 playerRotate = playerObject->GetRotation();
	playerRotate.y = booster_->GetYaw();
	playerObject->SetRotation(playerRotate);
	playerObject->Update();

	// プレイヤー機の見た目（足元の位置と向き、出力配分で発光の強さを変える）
	{
		Math::Vector3 foot = playerObject->GetPosition();
		foot.y -= kPlayerHalfHeight;
		playerMech_.Update(dt, foot, playerRotate.y, player_->GetEnergyOutput()->GetEnergyData(), player_->GetMovement()->IsDashing());
	}

	const PlayerEnergyData& energy = player_->GetEnergyOutput()->GetEnergyData();
	// 遠距離ビーム：機体の砲口からボスの背中のコアへ
	if (AttackRanged* ranged = EquipmentManager::GetInstance()->GetAttackRanged()) {
		ranged->SetTarget(boss_->GetModelNodePosition("Core", {0.0f, 4.0f, -1.45f}));
		if (playerMech_.IsLoaded()) {
			ranged->SetMuzzle(playerMech_.GetModel().GetNodeWorldPosition("FarMuzzle"));
		} else {
			ranged->ClearMuzzle();
		}
	}
	// 装備はプレイヤーの Transform に追従させる（GameScene と同じ組み立て方）
	TuboEngine::Transform playerTransform{};
	playerTransform.translate = playerObject->GetPosition();
	playerTransform.rotate = playerObject->GetRotation();
	playerTransform.scale = playerObject->GetScale();
	EquipmentManager::GetInstance()->Update(energy, playerTransform);

	// ---- ボス ----
	Math::Vector3 playerFoot = playerObject->GetPosition();
	playerFoot.y = kGroundHeight;
	boss_->SetStageRadius(stageRadius_);
	boss_->SetTarget(playerFoot, playerRadius_);
	boss_->Update(dt);

	// ---- 遠距離ビームの当たり判定（ボスの胴体・背中のコア）----
	//   正面から撃つと胴体の装甲で弾かれ（効かない）、背後から撃つとコアに当たる（効く・のけぞる）。1 発で 1 回だけ
	if (AttackRanged* ranged = EquipmentManager::GetInstance()->GetAttackRanged(); ranged->IsBeamActive()) {
		const Math::Vector3 start = ranged->GetBeamStart();
		const Math::Vector3 end = ranged->GetBeamEnd();
		const Boss::RayHit hit = boss_->RaycastHurt(start, end);
		if (hit.IsHit()) {
			ranged->SetBeamEnd(hit.point); // ビームは当たった所で止める
			const Math::Vector3 direction = { end.x - start.x, end.y - start.y, end.z - start.z };
			boss_->SetBeamContact(hit, direction);
			if (ranged->ConsumeHit()) {
				// ダメージはコアに当たったときだけ。胴体（正面）は装甲で弾かれて効かない
				const float damage = hit.part == Boss::HurtPart::Core ? ranged->GetEffectiveMaxDamage() * boss_->GetFarAttackBonus() : 0.0f;
				boss_->ReceiveHit(damage, hit, direction);
				// チュートリアルの達成判定
				rangedHit_ = true;
				if (hit.part == Boss::HurtPart::Core && boss_->IsRecovering()) {
					coreHitInRecovery_ = true;
				}
			}
		}
	}

	camera_->Update(dt);

	// ---- レティクル（出力の調整のステップで配分を確認できるように、ゲージも出す） ----
	reticle_.SetOutputs({ energy.fight, energy.beam, energy.shield, energy.booster });
	// 遠距離攻撃のゲージ（内側の円）：撃っている → 冷却中 → ためている → 撃てる の順に見る
	if (const AttackRanged* ranged = EquipmentManager::GetInstance()->GetAttackRanged()) {
		if (ranged->IsBeamActive()) {
			reticle_.SetRangedGauge(Reticle::RangedState::Firing, ranged->GetBeamRemainRatio());
		} else if (ranged->IsCoolingDown()) {
			reticle_.SetRangedGauge(Reticle::RangedState::Cooldown, ranged->GetCooldownProgress());
		} else if (ranged->IsCharging()) {
			reticle_.SetRangedGauge(Reticle::RangedState::Charging, ranged->GetChargeRatio());
		} else {
			reticle_.SetRangedGauge(Reticle::RangedState::Ready, 1.0f);
		}
	}
	if (camera_->IsLockedOn()) {
		Math::Vector3 aim = boss_->GetObject3d()->GetPosition();
		aim.y += lockOnAimHeight_;
		reticle_.SetLockOn(aim, *camera_->GetCamera());
	} else {
		reticle_.ClearLockOn();
	}
	reticle_.Update(dt);

	terrain_->Update();
	DrawStageCircle(stageRadius_, { 0.6f, 0.6f, 0.6f, 1.0f });
}

void TutorialScene::ClampPlayerToStage() {
	Object3d* playerObject = player_->GetPlayerObject();
	Math::Vector3 pos = playerObject->GetPosition();
	const Math::Vector3 center = boss_->GetCenter();
	const float dx = pos.x - center.x;
	const float dz = pos.z - center.z;
	const float limit = (std::max)(stageRadius_ - playerRadius_, 0.0f);
	const float dist = std::sqrt(dx * dx + dz * dz);
	if (dist > limit && dist > 0.0001f) {
		pos.x = center.x + dx / dist * limit;
		pos.z = center.z + dz / dist * limit;
		playerObject->SetPosition(pos);
	}
}

void TutorialScene::OnBossHit(float damage) {
	PlayerHP* hp = player_->GetHP();
	if (hp->IsInvincible() || player_->GetState() == PlayerState::Dead) {
		return;
	}
	// シールドが先に受け止め、吸収しきれなかった分だけ HP が減る（GameScene と同じ）
	const float remaining = EquipmentManager::GetInstance()->GetShield()->TakeDamage(damage);
	if (remaining > 0.0f) {
		// チュートリアルでは倒れないよう、HP は 1 より下げない
		const float hpDamage = (std::min)(remaining, hp->GetCurrentHP() - 1.0f);
		if (hpDamage > 0.0f) {
			player_->TakeDamage(hpDamage);
		}
	} else if (step_ == kStepShieldGuard) {
		// シールドだけで受けきった
		shieldGuarded_ = true;
	}
}

// =============================================================================
//  進行
// =============================================================================
int TutorialScene::NextStep(int step, int direction) {
	int next = step + direction;
	// 近距離攻撃を止めている間は、そのステップを飛ばす（MeleeFeature.h）
	if (next == kStepMelee && !kMeleeEnabled) {
		next += direction;
	}
	return std::clamp(next, 0, static_cast<int>(kStepComplete));
}

void TutorialScene::EnterStep(int step) {
	if (step == kStepMelee && !kMeleeEnabled) {
		step = kStepRanged;
	}
	step_ = std::clamp(step, 0, static_cast<int>(kStepComplete));
	stepTimer_ = 0.0f;

	// 判定用の値をリセット
	movedDistance_ = 0.0f;
	lastPlayerPos_ = player_->GetPlayerObject()->GetPosition();
	energyAtStepStart_ = player_->GetEnergyOutput()->GetEnergyData();
	energyChanged_ = 0.0f;
	shieldGuarded_ = false;
	rangedHit_ = false;
	coreHitInRecovery_ = false;
	bossIdleTimer_ = 0.0f;

	// 防御・弱点のステップ以外では、ボスは攻撃しない（出している攻撃も止めて待機に戻す）
	if (!IsBossAttackStep(step_)) {
		boss_->StopAttack();
	}
}

bool TutorialScene::HasRealCheck(int step) {
	return step == kStepMove || step == kStepRanged || step == kStepPowerLever || step == kStepShieldGuard || step == kStepCoreAttack;
}

void TutorialScene::UpdateStepProgress() {
	// 移動：XZ 平面で動いた距離を足していく
	const Math::Vector3 pos = player_->GetPlayerObject()->GetPosition();
	const float dx = pos.x - lastPlayerPos_.x;
	const float dz = pos.z - lastPlayerPos_.z;
	movedDistance_ += std::sqrt(dx * dx + dz * dz);
	lastPlayerPos_ = pos;

	// 出力の調整：ステップが始まったときの配分から、4 部位をどれだけ変えたか
	const PlayerEnergyData& now = player_->GetEnergyOutput()->GetEnergyData();
	energyChanged_ = std::abs(now.shield - energyAtStepStart_.shield) + std::abs(now.fight - energyAtStepStart_.fight) +
		std::abs(now.beam - energyAtStepStart_.beam) + std::abs(now.booster - energyAtStepStart_.booster);
}

bool TutorialScene::IsStepCompleted(int step) const {
	// 判定の無いステップは false（Update の Enter キーで進む）。要素ができたら case ごとに本物の判定に差し替える
	switch (step) {
	case kStepMove:
		// ボスの周りを動き回った
		return movedDistance_ >= kMoveDistanceGoal;
	case kStepMelee:
		// 案：近距離攻撃がボスに当たった（弾かれてもよい）
		return false;
	case kStepRanged:
		// 遠距離攻撃（ビーム）がボスに当たった
		return rangedHit_;
	case kStepPowerLever:
		// 出力の配分を一定以上変えた
		return energyChanged_ >= kEnergyChangeGoal;
	case kStepShieldGuard:
		// 全方位爆撃をシールドだけで受けきり、ボスが硬直に入った（そのまま弱点のステップへつなげる）
		return shieldGuarded_ && boss_->IsRecovering();
	case kStepCoreAttack:
		// ボスの硬直中に、背中のコアへビームが当たった
		return coreHitInRecovery_;
	default:
		return false;
	}
}

void TutorialScene::UpdateBossForStep(float dt) {
	if (!IsBossAttackStep(step_)) {
		return;
	}
	// 待機に戻ったら、少し間をあけて全方位爆撃を出す（防御の練習と、その後の硬直で弱点を狙う練習をくり返せるように）
	if (!boss_->IsIdle()) {
		bossIdleTimer_ = 0.0f;
		return;
	}
	bossIdleTimer_ += dt;
	if (bossIdleTimer_ >= kBossAttackInterval) {
		boss_->RequestAttack(Boss::AttackType::OmniBomb);
		bossIdleTimer_ = 0.0f;
	}
}

void TutorialScene::GoToBattle() {
	GameScene::RequestIntroOnEnter();
	pendingScene_ = GAME;
	fadeScreen_->FadeOut();
}

// =============================================================================
//  テキスト
// =============================================================================
void TutorialScene::RefreshTextRefs() {
	TextManager* tm = TextManager::GetInstance();
	auto fetch = [tm](const std::string& name) {
		TextRef ref;
		ref.text = tm->GetTextByName(name);
		if (ref.text) {
			ref.baseColor = ref.text->GetColor();
		}
		return ref;
		};
	for (int i = 0; i < kStepCount; ++i) {
		stepTitles_[i] = fetch(std::string("step_") + kStepIds[i] + "_title");
		stepBodies_[i] = fetch(std::string("step_") + kStepIds[i] + "_body");
	}
	label_ = fetch("tutorial_label");
	hint_ = fetch("hint");
	completeTitle_ = fetch("complete_title");
	completeBody_ = fetch("complete_body");
	textRevision_ = tm->GetLayoutRevision();
}

void TutorialScene::UpdateTextVisual() {
	const float fade = std::clamp(stepTimer_ / kTextFadeTime, 0.0f, 1.0f);

	// visible なら JSON の色で表示（切り替え直後はフェードイン）、そうでなければ透明にする
	auto show = [](TextRef& ref, bool visible, float alpha) {
		if (!ref.text) {
			return;
		}
		Math::Vector4 color = ref.baseColor;
		color.w = visible ? ref.baseColor.w * alpha : 0.0f;
		ref.text->SetColor(color);
		};

	const bool complete = step_ >= kStepCount;
	for (int i = 0; i < kStepCount; ++i) {
		show(stepTitles_[i], i == step_, fade);
		show(stepBodies_[i], i == step_, fade);
	}
	show(label_, !complete, 1.0f);
	// 「Enter で次へ」は判定がまだ無いステップだけ、ゆっくり明滅させて出す
	show(hint_, !complete && !HasRealCheck(step_), 0.55f + 0.45f * std::sin(stepTimer_ * 3.0f));
	show(completeTitle_, complete, fade);
	show(completeBody_, complete, fade);
}

// =============================================================================
//  描画
// =============================================================================
void TutorialScene::Object3DDraw() {
	terrain_->Draw();
	boss_->Draw();
	if (playerMech_.IsLoaded()) {
		playerMech_.Draw();
	} else {
		player_->Draw();
		booster_->Draw(); // コーンのノズル（モデルには噴射口が付いているので、読めたときは描かない）
	}
	EquipmentManager::GetInstance()->Draw(); // シールド（プレイヤーを包むので後に描く）
}

void TutorialScene::SpriteDraw() {
	reticle_.Draw();
	// ボスの HP ゲージ（コアに当てると減る。チュートリアルでは 1 より下がらない）
	boss_->DrawUI();
	player_->DrawUI();
	TextManager::GetInstance()->DrawAll();
	fadeScreen_->Draw(); // 一番手前
}

void TutorialScene::ParticleDraw() {
	boss_->DrawEffects(); // ボスの攻撃のエフェクト（危険範囲・ビーム・弾など）
	booster_->DrawParticles();
	EquipmentManager::GetInstance()->DrawEffects(); // 遠距離ビーム（光の帯）
}

// =============================================================================
//  ImGui（Debug ビルドのみ）
// =============================================================================
void TutorialScene::ImGuiDraw() {
#ifdef USE_IMGUI
	if (ImGui::Begin("Tutorial")) {
		static const char* kStepNames[] = { "1. 移動", "2. 近距離攻撃", "3. 遠距離攻撃", "4. 出力の調整", "5. シールドで防御", "6. 弱点を攻撃", "完了" };
		ImGui::Text("Step : %s", kStepNames[step_]);
		switch (step_) {
		case kStepMove:
			ImGui::Text("移動した距離 : %.1f / %.1f m", movedDistance_, kMoveDistanceGoal);
			break;
		case kStepPowerLever:
			ImGui::Text("配分を変えた量 : %.1f / %.1f", energyChanged_, kEnergyChangeGoal);
			break;
		case kStepShieldGuard:
			ImGui::Text("シールドで受けきった : %s", shieldGuarded_ ? "YES（硬直に入ったら次へ）" : "NO");
			break;
		case kStepRanged:
			ImGui::Text("ビームが当たった : %s", rangedHit_ ? "YES" : "NO");
			break;
		case kStepCoreAttack:
			ImGui::Text("硬直中にコアへ当たった : %s", coreHitInRecovery_ ? "YES" : "NO");
			break;
		case kStepMelee:
			ImGui::TextDisabled("達成の判定は仮：Enter キーで次へ");
			break;
		default:
			break;
		}
		if (ImGui::Button("< 前へ") && step_ > 0) {
			EnterStep(NextStep(step_, -1));
		}
		ImGui::SameLine();
		if (ImGui::Button("次へ >") && step_ < kStepCount) {
			EnterStep(NextStep(step_, +1));
		}
		ImGui::SameLine();
		if (ImGui::Button("最初から")) {
			player_->GetHP()->ResetHP(player_->GetState());
			EnterStep(kStepMove);
		}
		ImGui::DragFloat("Lock On Aim Height", &lockOnAimHeight_, 0.05f, -5.0f, 10.0f);
		ImGui::Text("HP : %.1f / %.1f", player_->GetHP()->GetCurrentHP(), player_->GetHP()->GetMaxHP());
		const Shield* shield = EquipmentManager::GetInstance()->GetShield();
		ImGui::Text("Shield : %.1f / %.1f%s", shield->GetCurrentShield(), shield->GetMaxShield(), shield->IsBroken() ? "  (BROKEN)" : "");
		ImGui::Text("テキスト : %s（TextManager パネルで調整して Save）", kTextLayoutPath);
	}
	ImGui::End();

	camera_->DrawImGui();
	TuboEngine::Editor::Inspect("terrain", terrain_.get());
	player_->DrawImGui();
	if (ImGui::Begin("Player Mech")) {
		playerMech_.DrawImGui();
	}
	player_->DrawImGuiHPGauge();
	ImGui::End();
	boss_->DrawImGui();

	ImGui::Begin("Booster");
	booster_->DrawImGui();
	ImGui::End();

	if (ImGui::Begin("Equipment")) {
		EquipmentManager::GetInstance()->DrawImGui(*player_->GetHP(), player_->GetState());
	}
	ImGui::End();

	reticle_.DrawImGui();
#endif
	TextManager::GetInstance()->DrawImGui();
}

// =============================================================================
//  Finalize
// =============================================================================
void TutorialScene::Finalize() {
	// TextManager / EquipmentManager はシングルトンでシーンを越えて生存するため、退場時に片付ける
	TextManager::GetInstance()->ClearAllTexts();
	TextManager::GetInstance()->ClearAllSprites();
	EquipmentManager::GetInstance()->Finalize();
}
