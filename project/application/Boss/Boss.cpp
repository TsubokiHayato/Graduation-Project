#include "Boss.h"
#include "BossAttackBarrage.h"
#include "BossAttackLockOnBeam.h"
#include "BossAttackOmniBomb.h"
#include "BossAttackState.h"
#include "BossAttackSweep.h"
#include "Camera.h"
#include "Mech/MechModel.h"
#include "Fx/BossFxRenderer.h"
#include <string>
#include <algorithm>
#include <cmath>
#include <numbers>
#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

using namespace TuboEngine;

Boss::Boss() = default;
Boss::~Boss() = default;

// =============================================================================
//  Initialize
// =============================================================================
void Boss::Initialize(TuboEngine::Camera* camera, const Math::Vector3& center) {
	// 見た目（仮モデル）
	object_ = std::make_unique<Object3d>();
	object_->Initialize("block/block.obj");
	object_->SetCamera(camera);
	object_->SetScale({1.0f, 1.0f, 1.0f});

	// 機体モデル（三面図どおりの大きさ。原点は機体中心の真下の地面）
	model_ = std::make_unique<MechModel>();
	if (!model_->Initialize("mech_boss", camera)) {
		model_.reset();
	}

	// 攻撃のエフェクト
	fx_ = std::make_unique<BossFxRenderer>();
	fx_->Initialize(camera);
	fxTime_ = 0.0f;

	center_ = center;
	height_ = 0.0f;
	yaw_ = 0.0f;
	color_ = {1.0f, 1.0f, 1.0f, 1.0f};

	// 攻撃ステートの生成
	omniBomb_ = std::make_unique<BossAttackOmniBomb>();
	lockOnBeam_ = std::make_unique<BossAttackLockOnBeam>();
	barrage_ = std::make_unique<BossAttackBarrage>();
	sweep_ = std::make_unique<BossAttackSweep>();
	attacks_ = {omniBomb_.get(), lockOnBeam_.get(), barrage_.get(), sweep_.get()};

	currentAttack_ = nullptr;
	requestedAttack_ = nullptr;
	nextAttackIndex_ = 0;
	if (autoAttack_) {
		SelectNextAttack();
	}
	ApplyObjectTransform();


	// HPゲージの生成・初期化
	hpGauge_ = std::make_unique<BossHPGauge>();
	hpGauge_->Initialize();
}

// =============================================================================
//  Update
// =============================================================================
void Boss::Update(float deltaTime) {
	const float dt = dePaused_ ? 0.0f : deltaTime * speedScale_;

	// 行動サイクル：攻撃が終わったら次の攻撃を選ぶ
	if (!currentAttack_ || currentAttack_->IsFinished()) {

		if (requestedAttack_) {

			// 外から予約された攻撃を優先する
			ChangeAttack(requestedAttack_);

			requestedAttack_ = nullptr;

		} else if (autoAttack_) {

			SelectNextAttack();

		} else {

			// 自動で攻撃しないときは待機
			currentAttack_ = nullptr;
		}
	}

	//攻撃ステートの更新処理
	if (currentAttack_) {

		currentAttack_->Update(*this, dt);
	}

	if (deDrawLines_ && currentAttack_) {

		//攻撃範囲のライン描画
		currentAttack_->DrawLines(*this);
	}

	fxTime_ += dt;

	//移動、色の適用
	ApplyObjectTransform();

	//オブジェクトの更新
	object_->Update();


	// HPゲージの更新
	if (hpGauge_) {
		//hpGauge_->Update(GetHpRatio(), deltaTime);
	}

	UpdateModel(dt);
}

void Boss::Draw() {

	if (model_) {

		model_->Draw();

	} else {

		object_->Draw();
	}
}

void Boss::DrawUI()
{
	if (hpGauge_) {
		hpGauge_->Draw();
	}
}

void Boss::DrawEffects() {

	if (!fx_) {

		return;
	}

	// 形はカメラの更新が済んだ描画の直前に積む（光の玉や帯をカメラへ向けるため）
	fx_->Begin();

	if (deDrawFx_ && currentAttack_ && !currentAttack_->IsFinished()) {

		currentAttack_->DrawFx(*this, *fx_);
	}

	fx_->Draw();
}

Math::Vector3 Boss::GetForward() const {

	return {std::sin(yaw_), 0.0f, std::cos(yaw_)};
}

Math::Vector3 Boss::GetModelNodePosition(const std::string& node, const Math::Vector3& fallback) const {

	if (model_) {

		return model_->GetNodeWorldPosition(node);
	}

	const Math::Vector3 forward = GetForward();

	const Math::Vector3 right = {forward.z, 0.0f, -forward.x};

	return {center_.x + right.x * fallback.x + forward.x * fallback.z, center_.y + height_ + fallback.y, center_.z + right.z * fallback.x + forward.z * fallback.z};
}

// =============================================================================
//  機体モデル
//  攻撃ごとのアニメーション（絵コンテ「ボス攻撃アニメーション」）
//    <攻撃>_Telegraph（予兆）→ <攻撃>_Attack（攻撃）→ Recovery（硬直、ループ）。攻撃していないときは Idle
//    予兆・攻撃は、その段階の長さにぴったり収まるよう再生速度を変える（チュートリアルの速度倍率もそのまま効く）
//    弾幕の攻撃は 1 秒の動きをくり返す
// =============================================================================
void Boss::UpdateModel(float deltaTime) {

	if (!model_) {

		return;
	}

	std::string clip = "Idle";

	bool loop = true;

	float speed = 1.0f;

	// 待機中は、外から指定されたアニメーション（登場演出など）があればそれを再生する。
	// 混ぜる時間は SetModelOverride / ClearModelOverride で渡されたもの
	float blendTime = modelOverrideBlend_;

	if (!modelOverrideClip_.empty()) {

		clip = modelOverrideClip_;

		loop = modelOverrideLoop_;

		speed = modelOverrideSpeed_;
	}

	const bool attacking = currentAttack_ && !currentAttack_->IsFinished();

	if (attacking) {

		const char* prefix = currentAttack_ == omniBomb_.get()     ? "Bomb"
		                     : currentAttack_ == lockOnBeam_.get() ? "Beam"
		                     : currentAttack_ == barrage_.get()    ? "Barrage"
		                                                           : "Sweep";

		const float stepDuration = currentAttack_->GetCurrentStepDuration();

		loop = true;

		speed = 1.0f;

		blendTime = modelBlendTime_;

		switch (currentAttack_->GetStep()) {
		case BossAttackState::Step::Telegraph:
			clip = std::string(prefix) + "_Telegraph";
			loop = false;
			break;
		case BossAttackState::Step::Attack:
			clip = std::string(prefix) + "_Attack";
			loop = (currentAttack_ == barrage_.get()); // 二重弾幕は 1 秒の動きを 10 秒くり返す
			break;
		case BossAttackState::Step::Recovery:
			clip = "Recovery";
			break;
		default:
			break;
		}

		// 1 回だけ再生するものは、段階の長さに合わせて伸び縮みさせる
		if (!loop && stepDuration > 0.0f) {

			speed = model_->GetDuration(clip) / stepDuration;
		}
	}

	model_->Play(clip, blendTime, loop);

	model_->SetSpeed(speed);

	// 硬直中は背中のコアを 0.25 秒ごとに点滅させる（背後から攻撃できる合図）
	if (attacking && currentAttack_->GetStep() == BossAttackState::Step::Recovery) {

		const bool on = std::fmod(currentAttack_->GetStepTimer(), 0.5f) < 0.25f;

		model_->SetMaterialBrightness("Glow_Core", (on ? 1.6f : 0.3f) * modelGlowScale_);

	} else {

		model_->SetMaterialBrightness("Glow_Core", modelGlowScale_);
	}

	// 予兆の間は目・排気口がだんだん明るくなり、攻撃の瞬間に最も明るく、硬直で暗くなる
	float attackGlow = 1.0f;

	if (attacking) {

		const float t = std::clamp(currentAttack_->GetStepTimer() / (std::max)(currentAttack_->GetCurrentStepDuration(), 0.001f), 0.0f, 1.0f);

		switch (currentAttack_->GetStep()) {
		case BossAttackState::Step::Telegraph: attackGlow = 1.0f + modelAttackGlow_ * t; break;
		case BossAttackState::Step::Attack:    attackGlow = 1.0f + modelAttackGlow_; break;
		case BossAttackState::Step::Recovery:  attackGlow = 0.35f + 0.65f * t; break;
		default: break;
		}
	}

	model_->SetMaterialBrightness("Glow_Eye", modelGlowScale_ * attackGlow);

	model_->SetMaterialBrightness("Glow_Vent", modelGlowScale_ * attackGlow);

	// 位置：攻撃中の上下はアニメーションに任せる（登場演出などで外から動かす高さだけ反映する）
	model_->SetPosition({center_.x, center_.y + (attacking ? 0.0f : height_), center_.z});

	model_->SetYaw(yaw_);

	// 色：攻撃ステートの色（警告色など）を少しだけ乗せる
	const float k = modelTintStrength_;

	model_->SetTint({1.0f + (color_.x - 1.0f) * k, 1.0f + (color_.y - 1.0f) * k, 1.0f + (color_.z - 1.0f) * k, 1.0f});

	model_->Update(deltaTime);
}

// =============================================================================
//  攻撃の切り替え
// =============================================================================
void Boss::SelectNextAttack() {

	// TODO: 行動順の制御（4-6）。全方位爆撃は決まったタイミング、残り3種はランダム
	//       現状は登録順（全方位爆撃 → ロックオンビーム → 弾幕射撃 → 近接薙ぎ払い → …）にくり返す

	//攻撃番号が指定されていたら特定の攻撃の実を繰り返す
	if (deForcedAttackIndex_ >= 0 && deForcedAttackIndex_ < static_cast<int>(attacks_.size())) {

		ChangeAttack(attacks_[deForcedAttackIndex_]);

		return;
	}

	//次の番号の攻撃に変更
	ChangeAttack(attacks_[nextAttackIndex_]);

	nextAttackIndex_ = (nextAttackIndex_ + 1) % attacks_.size();
}

void Boss::ChangeAttack(BossAttackState* next) {
	currentAttack_ = next;
	currentAttack_->Enter(*this);
}

// =============================================================================
//  外からの行動の指示
// =============================================================================
BossAttackState* Boss::GetAttack(AttackType type) const {

	switch (type) {
	case AttackType::OmniBomb:   return omniBomb_.get();
	case AttackType::LockOnBeam: return lockOnBeam_.get();
	case AttackType::Barrage:    return barrage_.get();
	case AttackType::Sweep:      return sweep_.get();
	}

	return nullptr;
}

void Boss::RequestAttack(AttackType type) {

	BossAttackState* attack = GetAttack(type);

	if (!attack) {

		return;
	}

	if (!currentAttack_ || currentAttack_->IsFinished()) {

		// 待機中ならすぐに始める
		ChangeAttack(attack);

		requestedAttack_ = nullptr;

	} else {

		// 攻撃中なら、今の攻撃が終わってから始める
		requestedAttack_ = attack;
	}
}

void Boss::StopAttack() {

	currentAttack_ = nullptr;

	requestedAttack_ = nullptr;

	// 攻撃中に変えた高さと色を元に戻す
	height_ = 0.0f;

	color_ = {1.0f, 1.0f, 1.0f, 1.0f};

	ApplyObjectTransform();
}

void Boss::SetModelOverride(const std::string& clip, float blendTime, bool loop, float speed) {

	modelOverrideClip_ = clip;

	modelOverrideBlend_ = blendTime;

	modelOverrideLoop_ = loop;

	modelOverrideSpeed_ = speed;
}

void Boss::ClearModelOverride(float blendTime) {

	modelOverrideClip_.clear();

	modelOverrideBlend_ = blendTime;

	modelOverrideLoop_ = true;

	modelOverrideSpeed_ = 1.0f;
}

float Boss::GetFarAttackBonus() const {

	return currentAttack_ == barrage_.get() ? barrage_->GetFarAttackBonus() : 1.0f;
}

bool Boss::IsRecovering() const {

	return currentAttack_ && currentAttack_->GetStep() == BossAttackState::Step::Recovery;
}

// =============================================================================
//  向き
//  角度 θ の方向は (cosθ, 0, sinθ)。Object3d の Y 回転 yaw で前方(+Z)は (sin yaw, 0, cos yaw) を向くので
//  yaw = π/2 − θ で対応させる
// =============================================================================
void Boss::SetFacingAngle(float angle) {

	yaw_ = std::numbers::pi_v<float> * 0.5f - angle;
}

float Boss::GetFacingAngle() const {

	return std::numbers::pi_v<float> * 0.5f - yaw_;
}

void Boss::TurnTowardTarget(float deltaTime) {

	constexpr float kPi = std::numbers::pi_v<float>;

	const float targetAngle = std::atan2(targetPosition_.z - center_.z, targetPosition_.x - center_.x);

	float diff = targetAngle - GetFacingAngle();

	// -π〜π に収めて近い方へ回る
	diff = std::remainder(diff, 2.0f * kPi);

	const float maxStep = turnSpeed_ * deltaTime;

	SetFacingAngle(GetFacingAngle() + std::clamp(diff, -maxStep, maxStep));

	// 角度が大きくなり続けないように yaw を -π〜π に戻す
	yaw_ = std::remainder(yaw_, 2.0f * kPi);
}

// =============================================================================
//  見た目の反映
// =============================================================================
void Boss::ApplyObjectTransform() {

	object_->SetPosition({center_.x, center_.y + baseHeight_ + height_, center_.z});

	object_->SetRotation({0.0f, yaw_, 0.0f});

	object_->SetModelColor(color_);
}

// =============================================================================
//  ImGui
// =============================================================================
void Boss::DrawImGui() {

#ifdef USE_IMGUI

	object_->DrawImGui("3D Object : Boss");

	if (model_ && ImGui::Begin("Boss")) {

		if (ImGui::CollapsingHeader("Model (機体モデル)")) {

			model_->DrawImGui("Boss");

			ImGui::SliderFloat("警告色の乗り具合", &modelTintStrength_, 0.0f, 1.0f);

			ImGui::DragFloat("切り替えの混ぜ時間", &modelBlendTime_, 0.01f, 0.0f, 1.0f);
		}
	}

	if (model_) {

		ImGui::End();
	}

	if (!ImGui::Begin("Boss")) {

		ImGui::End();

		return;
	}

	static const char* kStepNames[] = {"Telegraph (予兆)", "Attack (攻撃)", "Recovery (硬直)", "Finished"};

	if (!currentAttack_) {

		ImGui::Text("Attack : (待機中)");
	}

	if (currentAttack_) {

		ImGui::Text("Attack : %s", currentAttack_->GetName());

		ImGui::Text("Step   : %s", kStepNames[static_cast<int>(currentAttack_->GetStep())]);

		ImGui::Text("Timer  : %.2f", currentAttack_->GetStepTimer());
	}

	ImGui::Checkbox("Pause", &dePaused_);

	ImGui::SameLine();

	ImGui::Checkbox("Draw lines (判定の範囲)", &deDrawLines_);

	ImGui::SameLine();

	ImGui::Checkbox("Draw effects", &deDrawFx_);

	if (fx_ && ImGui::TreeNode("Effects (攻撃のエフェクト)")) {

		fx_->DrawImGui();

		ImGui::DragFloat("予兆で目・排気口を明るく", &modelAttackGlow_, 0.05f, 0.0f, 5.0f);

		ImGui::TreePop();
	}

	if (ImGui::Button("Restart attack") && currentAttack_) {

		currentAttack_->Enter(*this);
	}

	ImGui::DragFloat("Speed scale", &speedScale_, 0.01f, 0.1f, 3.0f);

	ImGui::DragFloat("Turn speed (rad/s)", &turnSpeed_, 0.01f, 0.0f, 10.0f);

	// デバッグ：出す攻撃を固定する
	std::vector<const char*> items = {"Loop (順番)"};

	for (BossAttackState* attack : attacks_) {

		items.push_back(attack->GetName());
	}

	int selected = deForcedAttackIndex_ + 1;

	if (ImGui::Combo("Attack select", &selected, items.data(), static_cast<int>(items.size()))) {

		deForcedAttackIndex_ = selected - 1;
	}

	ImGui::Separator();

	for (BossAttackState* attack : attacks_) {

		attack->DrawImGui();
	}

	// 仕様：爆撃の半径 ≥ ステージ半径（避けられない）
	if (omniBomb_->GetParams().radius < stageRadius_) {

		ImGui::TextColored({1.0f, 0.3f, 0.3f, 1.0f}, "全方位爆撃の半径がステージ半径(%.1f)未満です", stageRadius_);
	}

	// 仕様：扇の半径 ＜ ステージ半径（離れれば避けられる）
	if (sweep_->GetParams().radius >= stageRadius_) {

		ImGui::TextColored({1.0f, 0.3f, 0.3f, 1.0f}, "薙ぎ払いの半径がステージ半径(%.1f)以上です", stageRadius_);
	}

	ImGui::End();

#endif
}
