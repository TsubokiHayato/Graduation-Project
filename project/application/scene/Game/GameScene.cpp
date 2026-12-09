#include "GameScene.h"
#include "GameTime.h"
#include "Input.h"
#include "LineManager.h"
#include "TextManager.h"
#include "EditorObjects.h"
#include "WinApp.h"
#include "Player/Equipment/EquipmentManager.h"
#include "SceneManager.h"
#include "GameScenes.h"
#include "JsonManager.h"
#include "audio/AudioManager.h"
#include "settings/Settings.h"
#include <algorithm>
#include <cmath>
#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

using namespace TuboEngine;

namespace {
// 地面の高さ
constexpr float kGroundHeight = 0.0f;
// プレイヤー（block.obj は 2x2x2 の箱）の中心から足元までの高さ
constexpr float kPlayerHalfHeight = 1.0f;
// ゲームループの ON/OFF を保存するファイル
const char* const kGameLoopJsonPath = "Resources/GameLoop.json";
// このシーンの文字（登場演出の「MISSION START」＋タイトル画面の title_*）
const char* const kTextLayoutPath = "Resources/Text/Game.json";

// 1〜4 の長押しで押している部位（PlayerEnergyOutput の並び：シールド, 近距離, 遠距離, ブースター）を
// Reticle::Part の並び（近接, 遠距離, シールド, ブースター）に直す
uint32_t ToReticleMask(uint32_t energyMask) {
	uint32_t mask = 0;
	if (energyMask & 1u) { mask |= 1u << static_cast<int>(Reticle::Part::Shield); }
	if (energyMask & 2u) { mask |= 1u << static_cast<int>(Reticle::Part::Melee); }
	if (energyMask & 4u) { mask |= 1u << static_cast<int>(Reticle::Part::Ranged); }
	if (energyMask & 8u) { mask |= 1u << static_cast<int>(Reticle::Part::Booster); }
	return mask;
}

// ステージの縁をラインで描く（Nagai シーンより）
void DrawStageCircle(float radius, const Math::Vector4& color) {
	constexpr int kDivisions = 96;
	constexpr float kTwoPi = 6.28318530718f;
	LineManager* lm = LineManager::GetInstance();
	for (int i = 0; i < kDivisions; ++i) {
		const float a0 = kTwoPi * static_cast<float>(i) / kDivisions;
		const float a1 = kTwoPi * static_cast<float>(i + 1) / kDivisions;
		lm->DrawLine({std::cos(a0) * radius, kGroundHeight, std::sin(a0) * radius},
		             {std::cos(a1) * radius, kGroundHeight, std::sin(a1) * radius}, color);
	}
}
} // namespace

// =============================================================================
//  Initialize
// =============================================================================
void GameScene::Initialize() {
	// ---- ゲームループ ----
	LoadLoopSetting();
	isFinishing_ = false;
	finishTimer_ = 0.0f;
	fadeStarted_ = false;
	fadeScreen_ = std::make_unique<FadeScreen>();
	fadeScreen_->Initialize(); // 入場は黒からフェードイン

	// ---- カメラ（Tsuboki の UniversalCamera） ----
	camera_ = std::make_unique<TuboEngine::UniversalCamera>();
	if (!camera_->LoadPresets("Resources/Camera/presets.json", /*logIfMissing*/ false)) {
		// 保存が無いときの初期値（ボスとプレイヤーが両方入るよう引き気味）
		auto& behind = camera_->GetPreset(TuboEngine::UniversalCamera::ViewMode::Behind);
		behind.distance = 16.0f;
		behind.pitchDeg = 22.0f;
		behind.lookHeight = 1.0f;
		behind.fovDeg = 35.0f;
	}

	// ---- 地形（Miyamoto） ----
	// terrain.obj は 2x2 の平面（-1〜1）なので、ステージ半径ぶん拡大して円がすべて乗るようにする
	terrain_ = std::make_unique<Object3d>();
	terrain_->Initialize("terrain/terrain.obj");
	terrain_->SetCamera(camera_->GetCamera());
	terrain_->SetPosition({0.0f, kGroundHeight, 0.0f});
	terrain_->SetScale({stageRadius_, 1.0f, stageRadius_});
	ApplyLight();

	for (int i = 0; i < virticalPillarCount_; ++i)
	{
		for (int j = 0; j < horizontalPillarCount_; ++j)
		{
			TuboEngine::Math::Vector3 offset = {
				(j - (horizontalPillarCount_ - 1) / 2.0f) * pillarSpacing_,
				0.0f,
				(i - (virticalPillarCount_ - 1) / 2.0f) * pillarSpacing_
			};

			// 中心位置なら配置しない
			if (offset.x == 0.0f && offset.z == 0.0f)
			{
				continue;
			}

			auto pillar = std::make_unique<Object3d>();
			pillar->Initialize("pillar/pillar.obj");
			pillar->SetCamera(camera_->GetCamera());
			pillar->SetPosition(centerPosition_ + offset);
			pillar->SetScale({ 0.5f, 0.5f, 0.5f });

			pillars_.push_back(std::move(pillar));
		}
	}

	// ---- プレイヤー（Onodera） ----
	player_ = std::make_unique<Player>();
	player_->Initialize(camera_->GetCamera());
	{
		// Player.json の初期位置は y=-2 なので、箱の底が地面に付く高さに直す
		Object3d* playerObject = player_->GetPlayerObject();
		Math::Vector3 pos = playerObject->GetPosition();
		pos.y = kGroundHeight + kPlayerHalfHeight;
		playerObject->SetPosition(pos);
		playerStartPos_ = pos; // 登場演出の前にここへ戻す（ResetPlayer）
	}

	// ---- 装備（Onodera のシールド,近距離攻撃,遠距離攻撃） ----
	EquipmentManager::GetInstance()->Initialize(camera_->GetCamera());

	// ---- ブースター（Tsuboki） ----
	booster_ = std::make_unique<PlayerBooster>();
	// プレイヤー機のモデル。読めたら、噴射の位置を背中の噴射口に合わせる（コーンのノズルは描かない）
	if (playerMech_.Initialize(camera_->GetCamera())) {
		booster_->SetMountOffset(0, PlayerMech::kBoosterMountRight);
		booster_->SetMountOffset(1, PlayerMech::kBoosterMountLeft);
		booster_->SetNozzleScale({0.15f, 0.2f, 0.15f});
	} else {
		booster_->SetMountOffset(0, {0.6f, 0.3f, -1.0f});  // 右
		booster_->SetMountOffset(1, {-0.6f, 0.3f, -1.0f}); // 左
	}
	booster_->Initialize(player_->GetPlayerObject(), camera_->GetCamera());
	booster_->SetGroundHeight(kGroundHeight);

	// ---- ボス（Nagai） ----
	boss_ = std::make_unique<Boss>();
	boss_->SetAutoAttack(false); // 攻撃は登場演出が終わってから始める（StartIntro / UpdateBossStart）
	boss_->Initialize(camera_->GetCamera(), {0.0f, kGroundHeight, 0.0f});
	boss_->SetStageRadius(stageRadius_);
	boss_->SetHitCallback([this](float damage) { OnBossHit(damage); });

	// ---- 攻撃予兆（Satou） ----
	warningRenderer_.Initialize(camera_->GetCamera());

	// ---- レティクル（画面中央） ----
	// 先に画面中央を入れておき、Reticle.json に保存した Center があれば Initialize で上書きする
	TuboEngine::WinApp* winApp = TuboEngine::WinApp::GetInstance();
	reticle_.SetCenter({winApp->GetClientWidth() * 0.5f, winApp->GetClientHeight() * 0.5f});
	reticle_.Initialize();
	reticleHome_ = reticle_.GetCenter();
	hudAlpha_ = 1.0f;

	// ---- カメラの追従対象 ----
	// player は足元の位置を渡す（プリセットが足元基準のため）
	camera_->AddTarget("player", [this] {
		Math::Vector3 pos = player_->GetPlayerObject()->GetPosition();
		pos.y -= kPlayerHalfHeight;
		return pos;
	});
	camera_->AddTarget("boss", [this] { return boss_->GetObject3d()->GetPosition(); });
	camera_->SetTarget("player", 0.0f);
	camera_->SetViewMode(TuboEngine::UniversalCamera::ViewMode::Behind, 0.0f);

	// ---- ボスの登場演出・タイトル ----
	intro_.Initialize(camera_.get(), boss_.get());
	// 「MISSION START」とタイトルの文字をまとめて読み込む（BossIntro.json を読み直したあとに上書きする）
	TextManager::GetInstance()->LoadTextLayout(kTextLayoutPath);
	title_.Initialize(camera_.get(), boss_.get());
	tutorial_.Initialize(player_.get(), boss_.get()); // 文字（Game.json の tutorial_label など）は始まるまで隠しておく
	// 倒されたときの演出（文字は Game.json の defeat_*。倒されるまで隠しておく）
	TuboEngine::Time::SetTimeScale(1.0f);
	defeat_.Initialize(camera_->GetCamera());
	waitingBossStart_ = false;
	fadeAction_ = FadeAction::None;
	// BGM はシーンに入った時点（タイトル画面）から流し、チュートリアル・戦闘まで途切れずに鳴らす
	AudioManager::GetInstance()->PlayBgm(kGameBgm);
	if (sStartWithIntro_) {
		// TutorialScene を終えて戻ってきた：タイトルを出さずに登場演出から
		sStartWithIntro_ = false;
		StartIntro();
	} else if (sTitleEnabled_) {
		EnterTitle();
	} else if (sIntroEnabled_) {
		StartIntro();
	} else {
		boss_->SetAutoAttack(true);
		flow_ = Flow::Battle;
	}

	camera_->Update(0.0f);
}

// =============================================================================
//  ライト
// =============================================================================
void GameScene::ApplyLight() {
	// 平行光源は全 Object3d で共有なので、どのオブジェクトから設定しても同じ
	const float length = sunDirection_.Length();
	const Math::Vector3 direction = length > 0.0001f ? sunDirection_ / length : Math::Vector3{0.0f, -1.0f, 0.0f};
	terrain_->SetLightDirection(direction);
	terrain_->SetLightIntensity(sunIntensity_);
	// 地面は照り返し無し（0: 平行光源の拡散反射のみ）。ボス・自機は従来どおり Phong（1）で立体感を出す
	terrain_->SetLightType(terrainSpecular_ ? 1 : 0);
}

// =============================================================================
//  タイトル
// =============================================================================
void GameScene::EnterTitle() {
	EndTutorial();
	ResetDefeat();
	fadeAction_ = FadeAction::None;
	flow_ = Flow::Title;
	boss_->ResetHp();
	boss_->StopAttack();
	boss_->SetAutoAttack(false);
	waitingBossStart_ = false;
	camera_->ClearLockOn(0.0f);
	title_.Enter(player_->GetPlayerObject()->GetPosition());
	// タイトル中はシールドを見せる（配分を試すと厚さが変わる）。決定したら 0 にして隠す
	EquipmentManager::GetInstance()->GetShield()->SetHold(false);
	// 配分リングはタイトルの位置・大きさで、中心の「＋」は出さない
	reticle_.ClearLockOn();
	reticle_.SetCenter(title_.GetRingCenter());
	reticle_.SnapToCenter();
	reticle_.SetDisplayScale(title_.GetRingScale());
	reticle_.SetCrossVisible(false);
	reticle_.SetRangedGaugeVisible(false); // 遠距離攻撃のゲージも出さない
	reticle_.SetAlpha(0.0f);
}

void GameScene::StartIntroFromTitle() {
	const TuboEngine::UniversalCamera::View& view = title_.GetView();
	boss_->StopAttack();
	boss_->SetAutoAttack(false);
	intro_.StartFromTitle(player_->GetPlayerObject()->GetPosition(), view.eye, view.lookAt, view.fovDeg, title_.GetBossColor(),
	                      title_.GetBossGlow());
	title_.Finish();
	EquipmentManager::GetInstance()->GetShield()->SetHold(true);
	waitingBossStart_ = true;
	bossStartTimer_ = 0.0f;
	flow_ = Flow::Intro;
	ResetReticleForBattle();
}

void GameScene::ResetReticleForBattle() {
	reticle_.SetCenter(reticleHome_);
	reticle_.SnapToCenter();
	reticle_.SetDisplayScale(1.0f);
	reticle_.SetCrossVisible(true);
	reticle_.SetRangedGaugeVisible(true);
	reticle_.SetHighlightMask(0);
	hudAlpha_ = 0.0f;
	reticle_.SetAlpha(0.0f);
}

// =============================================================================
//  ボスの登場演出
// =============================================================================
void GameScene::StartIntro() {
	if (flow_ == Flow::Title) {
		title_.Finish();
	}
	EndTutorial();
	boss_->ResetHp();
	boss_->StopAttack();
	boss_->SetAutoAttack(false);
	intro_.Start(player_->GetPlayerObject()->GetPosition());
	// 演出中はシールドを 0 にして消しておく（ボスの正面のカットで手前の自機のシールドがボスに被るため）
	EquipmentManager::GetInstance()->GetShield()->SetHold(true);
	waitingBossStart_ = true;
	bossStartTimer_ = 0.0f;
	flow_ = Flow::Intro;
	ResetReticleForBattle();
}

// =============================================================================
//  チュートリアル（このシーンの中で行う）
// =============================================================================
void GameScene::BeginFadeAction(FadeAction action) {
	if (fadeAction_ != FadeAction::None || action == FadeAction::None) {
		return;
	}
	fadeAction_ = action;
	fadeScreen_->FadeOut();
}

void GameScene::StartTutorial() {
	if (flow_ == Flow::Title) {
		title_.Finish();
	}
	flow_ = Flow::Tutorial;
	// ボスをタイトルの停止中の姿から通常の姿に戻す（暗転中なので一気に）
	boss_->ClearModelOverride(0.0f);
	boss_->SetModelGlow(1.0f);
	boss_->SetColor({1.0f, 1.0f, 1.0f, 1.0f});
	boss_->SetHeight(0.0f);
	// ボスは自分では攻撃を選ばず（ステップに合わせて GameTutorial が出す）、ゆっくり・倒れない
	boss_->ResetHp();
	boss_->StopAttack();
	boss_->SetAutoAttack(false);
	boss_->SetSpeedScale(tutorialBossSpeed_);
	boss_->SetHpFloor(1.0f);
	waitingBossStart_ = false;

	ResetPlayer();
	EquipmentManager::GetInstance()->GetShield()->SetHold(false);

	// カメラはタイトルの周回（手動）をやめて、自機の後ろからボスにロックオン
	camera_->ReleaseManual(0.0f);
	camera_->SetTarget("player", 0.0f);
	camera_->SetViewMode(TuboEngine::UniversalCamera::ViewMode::Behind, 0.0f);
	camera_->LockOn("boss", 0.0f);

	// 配分リング・遠距離ゲージを戦闘の位置で出す（操作できるのでフェードインする）
	ResetReticleForBattle();
	tutorial_.Start();
}

void GameScene::EndTutorial() {
	if (!tutorial_.IsActive()) {
		return;
	}
	tutorial_.Stop();
	boss_->SetSpeedScale(1.0f);
	boss_->SetHpFloor(0.0f);
	boss_->StopAttack();
}

void GameScene::ResetPlayer() {
	ResetDefeat();
	player_->GetPlayerObject()->SetPosition(playerStartPos_);
	player_->GetPlayerObject()->Update();
	player_->GetHP()->ResetHP(player_->GetState());
}

void GameScene::UpdateBossStart(float dt) {
	if (!waitingBossStart_ || intro_.IsControlLocked()) {
		return;
	}
	bossStartTimer_ += dt;
	if (bossStartTimer_ >= bossStartDelaySec_) {
		boss_->SetAutoAttack(true);
		waitingBossStart_ = false;
	}
}

// =============================================================================
//  Update
// =============================================================================
void GameScene::Update() {
	const float dt = TuboEngine::Time::DeltaTime();

	// ---- タイトル（カメラとボスの姿を動かすので、それぞれの Update より前）----
	// タイトル中は移動・攻撃はできないが、配分（1〜4 の長押し / スライダー）は試せる
	if (flow_ == Flow::Title) {
		player_->GetEnergyOutput()->Update();
	}
	title_.Update(dt, flow_ == Flow::Title ? player_->GetEnergyOutput()->GetHeldMask() : 0u);
	if (flow_ == Flow::Title && title_.IsFinished() && fadeAction_ == FadeAction::None) {
		if (sTutorialAfterTitle_) {
			// チュートリアルへ：暗転してから、このステージのまま始める（UpdateGameEnd → StartTutorial）
			BeginFadeAction(FadeAction::ToTutorial);
		} else {
			StartIntroFromTitle();
		}
	}

	// ---- ボスの登場演出（カメラとボスの姿を動かすので、それぞれの Update より前） ----
	intro_.Update(dt);
	const bool inTitle = flow_ == Flow::Title;
	const bool introLocked = intro_.IsControlLocked();
	const bool fading = fadeAction_ != FadeAction::None; // 暗転して切り替える途中
	const bool controlLocked = inTitle || introLocked || fading;
	if (inTitle) {
		// 決定したらシールドを 0 にして隠す（登場演出の間はそのまま）
		EquipmentManager::GetInstance()->GetShield()->SetHold(title_.IsDecided());
	} else if (!introLocked) {
		// 操作できるようになったら、シールドの回復を始める
		EquipmentManager::GetInstance()->GetShield()->SetHold(false);
		if (flow_ == Flow::Intro) {
			flow_ = Flow::Battle;
		}
	}
	UpdateBossStart(dt);

	// ---- チュートリアル（ステップの進行・ボスへの指示・文字）。ボスの Update より前 ----
	tutorial_.Update(dt, flow_ == Flow::Tutorial && !fading);
	if (flow_ == Flow::Tutorial && tutorial_.IsFinished() && !fading) {
		// 完了して決定、または ESC で飛ばした：暗転して、自機を元の位置に戻してから登場演出へ（UpdateGameEnd）
		BeginFadeAction(FadeAction::ToIntro);
	}

	// ---- Q でボスにロックオン切り替え（ゼルダの注目）。タイトル・演出中は受け付けない ----
	if (!controlLocked && Input::GetInstance()->TriggerKey(DIK_Q)) {
		if (camera_->IsLockedOn()) {
			camera_->ClearLockOn();
		} else {
			camera_->LockOn("boss");
		}
	}
	// ロックオン中は、移動をボス基準（W/S = 近づく/離れる、A/D = 周りを回る）にし、ボスの方を向く
	if (camera_->IsLockedOn()) {
		const Math::Vector3 bossPos = boss_->GetObject3d()->GetPosition();
		player_->GetMovement()->SetLockOnTarget(bossPos);
		booster_->SetFaceTarget(bossPos);
	} else {
		player_->GetMovement()->ClearLockOnTarget();
		booster_->ClearFaceTarget();
	}

	// ---- プレイヤー（WASD・矢印キーで移動 / Space ダッシュ）。タイトル・演出中は操作させない ----
	//   倒された後も呼ぶ（Player::Update は倒されている間、入力・移動をせず HP ゲージだけ動かす）
	const bool defeated = defeat_.IsActive();
	if (!controlLocked || defeated) {
		player_->Update();
	}
	ClampPlayerToStage();

	// ブースター：出力はエネルギー配分、ダッシュ開始の瞬間にバースト。倒されたら噴射を止める
	if (defeated) {
		booster_->Update(0.0f, false);
	} else {
		booster_->Update(player_->GetEnergyOutput()->GetBoosterOutputRate(), player_->GetMovement()->IsDashing());
	}
	// プレイヤー本体を移動方向に向ける（ノズルが常に背中側に来るように）
	Object3d* playerObject = player_->GetPlayerObject();
	Math::Vector3 playerRotate = playerObject->GetRotation();
	playerRotate.y = booster_->GetYaw();
	playerRotate.x = defeat_.GetFallPitch(); // 倒されたら前へ崩れ落ちる（機体モデルが無いときの block 用）
	playerObject->SetRotation(playerRotate);
	playerObject->Update();

	// プレイヤー機の見た目（足元の位置と向き、出力配分で発光の強さを変える）。倒されたら止まって崩れ落ちる
	{
		Math::Vector3 foot = playerObject->GetPosition();
		foot.y -= kPlayerHalfHeight + defeat_.GetSink();
		playerMech_.SetDefeated(defeated);
		playerMech_.SetGlowScale(defeat_.GetGlowScale());
		playerMech_.GetModel().SetPitch(defeat_.GetFallPitch());
		playerMech_.GetModel().SetTint(defeat_.GetTint());
		playerMech_.Update(dt, foot, playerRotate.y, player_->GetEnergyOutput()->GetEnergyData(), player_->GetMovement()->IsDashing());
	}

	// エネルギーデータ取得
	const PlayerEnergyData& energyData = player_->GetEnergyOutput()->GetEnergyData();
	// プレイヤーのTransformを作成
	TuboEngine::Transform playerTransform{};
	// 位置・回転・スケールを個別に取得して代入
	playerTransform.translate = player_->GetPlayerObject()->GetPosition();
	playerTransform.rotate = player_->GetPlayerObject()->GetRotation();
	playerTransform.scale = player_->GetPlayerObject()->GetScale();
	// 遠距離ビーム：機体の砲口からボスの背中のコアへ
	if (AttackRanged* ranged = EquipmentManager::GetInstance()->GetAttackRanged()) {
		ranged->SetTarget(boss_->GetModelNodePosition("Core", {0.0f, 4.0f, -1.45f}));
		if (playerMech_.IsLoaded()) {
			ranged->SetMuzzle(playerMech_.GetModel().GetNodeWorldPosition("FarMuzzle"));
		} else {
			ranged->ClearMuzzle();
		}
	}
	// シールドはプレイヤーの位置が決まった後に追従させる。耐久値はシールド配分で決まる
	// 倒されたら装備は止める（撃てない。シールド・ビームも消す）
	if (!defeated) {
		EquipmentManager::GetInstance()->Update(energyData, playerTransform);
	}

	// ---- ボス ----
	Math::Vector3 playerFoot = playerObject->GetPosition();
	playerFoot.y = kGroundHeight;
	boss_->SetStageRadius(stageRadius_);
	boss_->SetTarget(playerFoot, playerRadius_);
	// 自機が倒された後も、ボスは動かし続ける（StartDefeat で新しい攻撃は出さないようにしている）
	boss_->Update(dt); // 攻撃範囲のラインもここで描かれる

	// ---- 自機が倒された瞬間（ボスの攻撃が当たって HP が 0 になった）----
	if (!defeat_.IsActive() && player_->GetState() == PlayerState::Dead && flow_ != Flow::Tutorial) {
		StartDefeat();
	} else if (defeat_.IsActive() && player_->GetState() == PlayerState::Alive) {
		// ImGui の Reset HP などで生き返った（ループ OFF の確認用）
		ResetDefeat();
		boss_->SetAutoAttack(flow_ == Flow::Battle);
	}
	defeat_.Update(TuboEngine::Time::UnscaledDeltaTime(), dt);

	// ---- 遠距離ビームの当たり判定（ボスの胴体・背中のコア）----
	//   正面から撃つと胴体の装甲で弾かれ（効かない）、背後から撃つとコアに当たる（効く・のけぞる）。1 発で 1 回だけ
	if (AttackRanged* ranged = EquipmentManager::GetInstance()->GetAttackRanged(); ranged->IsBeamActive() && !defeat_.IsActive()) {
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
				// チュートリアルの達成判定（遠距離攻撃 / 硬直中に弱点を攻撃）
				tutorial_.NotifyRangedHit(hit.part == Boss::HurtPart::Core, boss_->IsRecovering());
			}
		}
	}

	// カメラはキャラクターを動かした後、カメラに依存する描画物の更新前に更新する
	camera_->Update(dt);

	// ---- 予兆（カメラ更新後） ----
	UpdateWarning(dt);

	// ---- レティクル（カメラ更新後の行列で画面座標に直す） ----
	UpdateReticle(dt, controlLocked || defeat_.IsActive()); // 倒されたら配分リング・HP ゲージは消す

	terrain_->Update();
	for (const auto& pillar : pillars_)
	{
		pillar->Update();
	}

	DrawStageCircle(stageRadius_, {0.6f, 0.6f, 0.6f, 1.0f});

	TextManager::GetInstance()->UpdateAll();

	// ---- ゲームループ（勝敗 → リザルト） ----
	CheckGameEnd();
	UpdateGameEnd(dt);
}

void GameScene::UpdateReticle(float dt, bool controlLocked) {
	// ゲージはプレイヤーのエネルギー配分（スライダー / 1〜4 の長押し / ImGui）をそのまま表示する
	const PlayerEnergyData& energy = player_->GetEnergyOutput()->GetEnergyData();
	reticle_.SetOutputs({energy.fight, energy.beam, energy.shield, energy.booster});
	reticle_.SetHighlightMask(ToReticleMask(player_->GetEnergyOutput()->GetHeldMask()));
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

	if (flow_ == Flow::Title) {
		// タイトル：リングの位置・大きさ・濃さはタイトル側が決める（ImGui で変えたらすぐ反映）
		reticle_.SetCenter(title_.GetRingCenter());
		reticle_.SnapToCenter();
		reticle_.SetDisplayScale(title_.GetRingScale());
		reticle_.SetAlpha(title_.GetRingAlpha());
	} else if (controlLocked) {
		// 登場演出中は出さない（ボスに被るため）
		hudAlpha_ = 0.0f;
		reticle_.SetAlpha(0.0f);
	} else {
		// 操作を始めたらフェードイン
		hudAlpha_ = hudFadeInSec_ > 0.0f ? (std::min)(hudAlpha_ + dt / hudFadeInSec_, 1.0f) : 1.0f;
		reticle_.SetAlpha(hudAlpha_);
	}

	if (flow_ != Flow::Title && camera_->IsLockedOn()) {
		Math::Vector3 aim = boss_->GetObject3d()->GetPosition();
		aim.y += lockOnAimHeight_;
		reticle_.SetLockOn(aim, *camera_->GetCamera());
	} else {
		reticle_.ClearLockOn();
	}
	reticle_.Update(dt);
}

// =============================================================================
//  ゲームループ
// =============================================================================
void GameScene::StartDefeat() {
	// その場で止める：ボスは新しい攻撃を出さない（出している攻撃は最後まで。自機はもう当たらない）
	boss_->SetAutoAttack(false);
	waitingBossStart_ = false;
	// シールド・ビームは消す（装備の Update・描画も止める）
	EquipmentManager::GetInstance()->GetShield()->SetHold(true);
	Math::Vector3 foot = player_->GetPlayerObject()->GetPosition();
	foot.y = kGroundHeight;
	defeat_.Start(foot);
	camera_->Shake(defeat_.GetParams().shake);
}

void GameScene::ResetDefeat() {
	defeat_.Reset();
	playerMech_.SetDefeated(false);
	playerMech_.SetGlowScale(1.0f);
	playerMech_.GetModel().SetPitch(0.0f);
	playerMech_.GetModel().SetTint({1.0f, 1.0f, 1.0f, 1.0f});
	Math::Vector3 rotate = player_->GetPlayerObject()->GetRotation();
	rotate.x = 0.0f;
	player_->GetPlayerObject()->SetRotation(rotate);
}

void GameScene::CheckGameEnd() {
	// チュートリアル中は勝敗を付けない（自機もボスも倒れないようにしてある）
	if (isFinishing_ || !sLoopEnabled_ || flow_ == Flow::Tutorial) {
		return;
	}
	// 敗北: 自機の HP が 0
	if (player_->GetState() == PlayerState::Dead) {
		FinishGame(ResultScene::Outcome::Lose);
		return;
	}
	// 勝利: ボス撃破（HP が 0）。ボスはその場で攻撃をやめる
	if (boss_->IsDefeated()) {
		boss_->StopAttack();
		boss_->SetAutoAttack(false);
		FinishGame(ResultScene::Outcome::Win);
	}
}

void GameScene::FinishGame(ResultScene::Outcome outcome) {
	if (isFinishing_) {
		return;
	}
	isFinishing_ = true;
	outcome_ = outcome;
	finishTimer_ = 0.0f;
	fadeStarted_ = false;
}

void GameScene::UpdateGameEnd(float dt) {
	fadeScreen_->Update();
	// 暗転して切り替える：真っ黒になったら切り替えて、黒からフェードインする
	//   タイトルで決定 → チュートリアル / チュートリアル完了 → 自機を元の位置に戻して登場演出
	if (fadeAction_ != FadeAction::None && fadeScreen_->IsFadeOuting()) {
		const FadeAction action = fadeAction_;
		fadeAction_ = FadeAction::None;
		if (action == FadeAction::ToTutorial) {
			StartTutorial();
		} else {
			EndTutorial();
			ResetPlayer();
			StartIntro();
		}
		fadeScreen_->FadeIn();
		return;
	}
	if (!isFinishing_) {
		return;
	}
	finishTimer_ += dt;
	// 負け：倒された演出（DEFEATED）を見せきってから。演出中はスローになるので実時間で待つ（PlayerDefeat）
	const bool readyToFade = (outcome_ == ResultScene::Outcome::Lose && defeat_.IsActive()) ? defeat_.IsReadyForResult()
	                                                                                        : finishTimer_ >= finishDelaySec_;
	if (!fadeStarted_ && readyToFade) {
		fadeScreen_->FadeOut();
		fadeStarted_ = true;
	}
	// 真っ黒になったら勝敗を渡してリザルトへ
	if (fadeStarted_ && fadeScreen_->IsFadeOuting()) {
		AudioManager::GetInstance()->StopBgm(); // BGM はリザルトへ持ち越さない
		ResultScene::SetOutcome(outcome_);
		SceneManager::GetInstance()->ChangeScene(RESULT);
	}
}

void GameScene::LoadLoopSetting() {
#ifdef USE_IMGUI
	// シーンに入るたびに読み直さない（ImGui で切り替えた値を保つ）
	if (sLoopSettingLoaded_) {
		return;
	}
	sLoopSettingLoaded_ = true;
	JsonManager::Json json;
	if (JsonManager::Load(kGameLoopJsonPath, json, /*logIfMissing*/ false)) {
		JsonManager::Read(json, "enabled", sLoopEnabled_);
	}
#else
	sLoopEnabled_ = true; // 製品版（ImGui 無し）では必ずループする
#endif
}

void GameScene::SaveLoopSetting() {
	JsonManager::Json json;
	json["enabled"] = sLoopEnabled_;
	JsonManager::Save(kGameLoopJsonPath, json);
}

void GameScene::ClampPlayerToStage() {
	Object3d* playerObject = player_->GetPlayerObject();
	Math::Vector3 pos = playerObject->GetPosition();
	const Math::Vector3 center = boss_ ? boss_->GetCenter() : Math::Vector3{0.0f, 0.0f, 0.0f};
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

void GameScene::OnBossHit(float damage) {
	if (player_->GetHP()->IsInvincible() || player_->GetState() == PlayerState::Dead) {
		return;
	}
	// シールド（Onodera の装備）が先に受け止め、吸収しきれなかった分だけ HP が減る
	const float hpBefore = player_->GetHP()->GetCurrentHP();
	if (flow_ == Flow::Tutorial) {
		// チュートリアル：シールドが先に受け止め、残りで HP を減らすが、倒れないよう 1 より下げない
		const float remaining = EquipmentManager::GetInstance()->GetShield()->TakeDamage(damage);
		if (remaining > 0.0f) {
			const float hpDamage = (std::min)(remaining, hpBefore - 1.0f);
			if (hpDamage > 0.0f) {
				player_->TakeDamage(hpDamage);
			}
		}
		tutorial_.NotifyPlayerHit(remaining <= 0.0f); // シールドだけで受けきったか（防御のステップ）
	} else {
		EquipmentManager::GetInstance()->TakeDamage(damage, *player_->GetHP(), player_->GetState());
	}
	lastDamage_ = hpBefore - player_->GetHP()->GetCurrentHP();
}

void GameScene::UpdateWarning(float dt) {
	warning_.Update(dt);
	if (warning_.JustHit()) {
		Math::Vector3 playerFoot = player_->GetPlayerObject()->GetPosition();
		playerFoot.y = kGroundHeight;
		warnLastHit_ = BossHit::Hit(warning_.GetShape(), playerFoot, playerRadius_);
		if (warnLastHit_) {
			OnBossHit(warnDamage_);
		}
	}
	warningRenderer_.Update(warning_);
}

// =============================================================================
//  描画フェーズ
// =============================================================================
void GameScene::Object3DDraw() {
	terrain_->Draw();
	for (const auto& pillar : pillars_)
	{
		pillar->Draw();
	}
	warningRenderer_.Draw(); // 地面に貼る警告範囲
	boss_->Draw();
	if (playerMech_.IsLoaded()) {
		playerMech_.Draw();
	} else {
		player_->Draw();
		booster_->Draw(); // コーンのノズル（モデルには噴射口が付いているので、読めたときは描かない）
	}
	if (!defeat_.IsActive()) {
		EquipmentManager::GetInstance()->Draw(); // シールド（プレイヤーを包むので後に描く）。倒されたら消す
	}
}

void GameScene::SpriteDraw() {
	// 配分リング（濃さはタイトル・登場演出に合わせて UpdateReticle で入れている）
	reticle_.Draw();
	// ボスとプレイヤーの HP ゲージ（チュートリアル・戦闘で HUD が出てから。タイトル・登場演出中は出さない）
	if ((flow_ == Flow::Battle || flow_ == Flow::Tutorial) && hudAlpha_ > 0.0f) {
		boss_->DrawUI();
		player_->DrawUI();
	}
	defeat_.DrawScreen(); // 倒されたときの赤い光・暗くなる画面（DEFEATED の文字より奥）
	TextManager::GetInstance()->DrawAll();
	fadeScreen_->Draw(); // 一番手前
}

void GameScene::ParticleDraw() {
	boss_->DrawEffects(); // ボスの攻撃のエフェクト（危険範囲・ビーム・弾など）
	booster_->DrawParticles();
	if (!defeat_.IsActive()) {
		EquipmentManager::GetInstance()->DrawEffects(); // 遠距離ビーム（光の帯）
	}
	defeat_.DrawEffects(); // 倒されたときの爆発・火花
}

// =============================================================================
//  ImGui（Debug ビルドのみ）
// =============================================================================
void GameScene::ImGuiDraw() {
#ifdef USE_IMGUI
	camera_->DrawImGui();
	TuboEngine::Editor::Inspect("terrain", terrain_.get());

	player_->DrawImGui();
	if (ImGui::Begin("Player Mech")) {
		playerMech_.DrawImGui();
	}
	ImGui::End();
	boss_->DrawImGui();
	player_->DrawImGuiHPGauge();

	ImGui::Begin("Booster");
	booster_->DrawImGui();
	ImGui::End();

	if (ImGui::Begin("Equipment")) {
		EquipmentManager::GetInstance()->DrawImGui(*player_->GetHP(), player_->GetState());
	}
	ImGui::End();

	reticle_.DrawImGui();
	ImGui::Begin("Reticle");
	ImGui::DragFloat("Lock On Aim Height", &lockOnAimHeight_, 0.05f, -5.0f, 10.0f);
	ImGui::End();

	if (ImGui::Begin("Game")) {
		ImGui::Text("WASD / 矢印キー: 移動  Space: ダッシュ  Q: ボスにロックオン");
		ImGui::Text("ロックオン中: W/S = 近づく/離れる  A/D = ボスの周りを回る");
		ImGui::Text("Lock-on: %s", camera_->IsLockedOn() ? "ON" : "OFF");
		ImGui::DragFloat("Stage radius", &stageRadius_, 0.1f, 5.0f, 100.0f);
		if (ImGui::IsItemEdited()) {
			terrain_->SetScale({stageRadius_, 1.0f, stageRadius_});
		}
		ImGui::DragFloat("Player hit radius", &playerRadius_, 0.01f, 0.1f, 3.0f);
		const Shield* shield = EquipmentManager::GetInstance()->GetShield();
		ImGui::Text("Shield : %.1f / %.1f%s", shield->GetCurrentShield(), shield->GetMaxShield(), shield->IsBroken() ? "  (BROKEN)" : "");
		ImGui::Text("HP : %.1f / %.1f", player_->GetHP()->GetCurrentHP(), player_->GetHP()->GetMaxHP());
		ImGui::Text("Last damage : %.1f", lastDamage_);
		if (player_->GetState() == PlayerState::Dead) {
			ImGui::TextColored(ImVec4(1.0f, 0.2f, 0.2f, 1.0f), "DEAD（Player ウィンドウの Reset HP で復帰）");
		}

		if (ImGui::CollapsingHeader("Light (太陽)")) {
			bool changed = ImGui::DragFloat3("向き", &sunDirection_.x, 0.02f, -1.0f, 1.0f);
			changed |= ImGui::DragFloat("強さ", &sunIntensity_, 0.01f, 0.0f, 5.0f);
			changed |= ImGui::Checkbox("地面の照り返し", &terrainSpecular_);
			if (changed) {
				ApplyLight();
			}
			ImGui::TextDisabled("y を -1 に近づけるほど真上から。真上だと上から見たときに照り返しがボスに重なる");
		}

		if (ImGui::CollapsingHeader("BGM")) {
			ImGui::Text("BGM: %s", kGameBgm);
			// 音量は Settings の bgmVolume（オプション画面と共通）。保存はオプション画面で
			if (ImGui::SliderFloat("BGM 音量", &Settings::GetInstance()->bgmVolume, 0.0f, 1.0f)) {
				AudioManager::GetInstance()->ApplyBgmVolume();
			}
			if (ImGui::Button("再生")) {
				AudioManager::GetInstance()->PlayBgm(kGameBgm);
			}
			ImGui::SameLine();
			if (ImGui::Button("停止")) {
				AudioManager::GetInstance()->StopBgm();
			}
		}

		if (ImGui::CollapsingHeader("Title (タイトル)", ImGuiTreeNodeFlags_DefaultOpen)) {
			ImGui::Checkbox("シーン開始時にタイトルから", &sTitleEnabled_);
			ImGui::Checkbox("タイトルのあとチュートリアルへ（外すと登場演出へ直行）", &sTutorialAfterTitle_);
			ImGui::BeginDisabled(intro_.IsPlaying());
			if (ImGui::Button("タイトルからやり直す")) {
				EnterTitle();
			}
			ImGui::EndDisabled();
			ImGui::DragFloat("配分リングのフェードイン (s)", &hudFadeInSec_, 0.01f, 0.0f, 5.0f);
			title_.DrawImGui();
		}

		if (ImGui::CollapsingHeader("Tutorial (チュートリアル)", ImGuiTreeNodeFlags_DefaultOpen)) {
			ImGui::DragFloat("ボスの速さ（倍率）", &tutorialBossSpeed_, 0.01f, 0.1f, 2.0f);
			if (ImGui::IsItemEdited() && flow_ == Flow::Tutorial) {
				boss_->SetSpeedScale(tutorialBossSpeed_);
			}
			ImGui::BeginDisabled(fadeAction_ != FadeAction::None || intro_.IsPlaying());
			if (ImGui::Button("チュートリアルから始める")) {
				BeginFadeAction(FadeAction::ToTutorial);
			}
			if (flow_ == Flow::Tutorial) {
				ImGui::SameLine();
				if (ImGui::Button("飛ばして登場演出へ")) {
					BeginFadeAction(FadeAction::ToIntro);
				}
			}
			ImGui::EndDisabled();
			tutorial_.DrawImGui();
		}

		if (ImGui::CollapsingHeader("Defeat (倒されたとき)")) {
			ImGui::BeginDisabled(defeat_.IsActive() || flow_ != Flow::Battle);
			if (ImGui::Button("自機を倒して試す")) {
				player_->TakeDamage(player_->GetHP()->GetCurrentHP());
			}
			ImGui::EndDisabled();
			ImGui::SameLine();
			ImGui::TextDisabled("（戦闘中のみ。ループ OFF なら Player の Reset HP で戻せる）");
			defeat_.DrawImGui();
		}

		if (ImGui::CollapsingHeader("Boss Intro (登場演出)", ImGuiTreeNodeFlags_DefaultOpen)) {
			ImGui::Checkbox("シーン開始時に再生（タイトルを出さないとき）", &sIntroEnabled_);
			if (ImGui::Button("最初から再生")) {
				StartIntro();
			}
			ImGui::SameLine();
			if (ImGui::Button("スキップ")) {
				intro_.Skip();
			}
			ImGui::DragFloat("ボスが攻撃を始めるまで (s)", &bossStartDelaySec_, 0.05f, 0.0f, 10.0f);
			if (waitingBossStart_) {
				ImGui::Text("ボスの攻撃開始待ち");
			}
			intro_.DrawImGui();
		}

		if (ImGui::CollapsingHeader("Game Loop", ImGuiTreeNodeFlags_DefaultOpen)) {
			// OFF にすると、HP 0 / ボス撃破でもリザルトへ進まずステージに残る（確認用。設定は保存される）
			if (ImGui::Checkbox("Loop (勝敗が付いたらリザルトへ)", &sLoopEnabled_)) {
				SaveLoopSetting();
			}
			if (!sLoopEnabled_) {
				ImGui::SameLine();
				ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.2f, 1.0f), "OFF: ステージに残る");
			}
			ImGui::DragFloat("Finish delay (s)", &finishDelaySec_, 0.05f, 0.0f, 10.0f);
			// ループの ON/OFF に関係なく、今すぐ勝敗を付けてリザルトへ進む
			if (ImGui::Button("Force Win")) { FinishGame(ResultScene::Outcome::Win); }
			ImGui::SameLine();
			if (ImGui::Button("Force Lose")) { FinishGame(ResultScene::Outcome::Lose); }
			if (isFinishing_) {
				ImGui::Text("%s → Result (%.1f s)", outcome_ == ResultScene::Outcome::Win ? "WIN" : "LOSE", finishTimer_);
			}
		}

		if (ImGui::CollapsingHeader("Warning Test (Satou)", ImGuiTreeNodeFlags_DefaultOpen)) {
			ImGui::Combo("shape", &warnType_, "Circle\0Beam\0Fan\0");
			static const char* kFanLabels[] = {"30", "45", "60", "90", "120", "180", "270"};
			static_assert(IM_ARRAYSIZE(kFanLabels) == BossHit::WarningRenderer::kFanPresetCount, "プリセット数とラベル数を揃える");
			ImGui::Combo("fan angle(deg)", &warnFanIdx_, kFanLabels, IM_ARRAYSIZE(kFanLabels));
			ImGui::SliderFloat("telegraph(s)", &warnTelegraph_, 0.2f, 5.0f);
			ImGui::SliderFloat("hit window(s)", &warnHitSec_, 0.02f, 0.5f);
			ImGui::DragFloat("damage", &warnDamage_, 1.0f, 0.0f, 200.0f);
			if (ImGui::Button("Start")) {
				// ボス中心から自機の方向へ向けた形状を作る
				const Math::Vector3 c = boss_->GetCenter();
				Math::Vector3 p = player_->GetPlayerObject()->GetPosition();
				Math::Vector3 dir = {p.x - c.x, 0.0f, p.z - c.z};
				const float len = std::sqrt(dir.x * dir.x + dir.z * dir.z);
				dir = len > 0.0001f ? Math::Vector3{dir.x / len, 0.0f, dir.z / len} : Math::Vector3{0.0f, 0.0f, 1.0f};
				const Math::Vector3 origin = {c.x, kGroundHeight, c.z};
				BossHit::Shape s = (warnType_ == 0) ? BossHit::Shape{BossHit::Circle{origin, stageRadius_ * 0.4f}}
				                 : (warnType_ == 1) ? BossHit::Shape{BossHit::Beam{origin, dir, stageRadius_, 3.0f}}
				                                    : BossHit::Shape{BossHit::Fan{origin, dir, stageRadius_ * 0.6f, BossHit::WarningRenderer::FanPresetRad(warnFanIdx_)}};
				warning_.Start(s, warnTelegraph_, warnHitSec_);
			}
			ImGui::SameLine();
			if (ImGui::Button("Cancel")) {
				warning_.Cancel();
			}
			ImGui::Text("progress: %.2f", warning_.GetProgress());
			ImGui::TextColored(warnLastHit_ ? ImVec4(1, 0.2f, 0.2f, 1) : ImVec4(0.7f, 0.7f, 0.7f, 1), "last hit: %s", warnLastHit_ ? "HIT" : "MISS");
		}
	}
	ImGui::End();
#endif
}

// =============================================================================
//  Finalize
// =============================================================================
void GameScene::Finalize() {
	// 倒された演出のスローを残さない（時間の速さは全シーンで共有）
	defeat_.Reset();
	TuboEngine::Time::SetTimeScale(1.0f);
	// 平行光源は全シーンで共有なので、エンジンの初期値（真下・強さ 1）へ戻しておく
	terrain_->SetLightDirection({0.0f, -1.0f, 0.0f});
	terrain_->SetLightIntensity(1.0f);
	TextManager::GetInstance()->ClearAllTexts();
	TextManager::GetInstance()->ClearAllSprites();
	// EquipmentManager はシングルトンでシーンを越えて生存するため、退場時に片付ける
	EquipmentManager::GetInstance()->Finalize();
	// BGM を止める（リザルト・リスタートなどでシーンを抜けるとき）
	AudioManager::GetInstance()->StopBgm();
}
