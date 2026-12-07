#include "Boss.h"
#include "BossAttackBarrage.h"
#include "BossAttackLockOnBeam.h"
#include "BossAttackOmniBomb.h"
#include "BossAttackState.h"
#include "BossAttackSweep.h"
#include "Camera.h"
#include "Mech/MechModel.h"
#include "Fx/BossFxRenderer.h"
#include "JsonManager.h"
#include "LineManager.h"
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
	object_->SetScale({ 1.0f, 1.0f, 1.0f });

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
	color_ = { 1.0f, 1.0f, 1.0f, 1.0f };

	// 攻撃ステートの生成
	omniBomb_ = std::make_unique<BossAttackOmniBomb>();
	lockOnBeam_ = std::make_unique<BossAttackLockOnBeam>();
	barrage_ = std::make_unique<BossAttackBarrage>();
	sweep_ = std::make_unique<BossAttackSweep>();
	attacks_ = { omniBomb_.get(), lockOnBeam_.get(), barrage_.get(), sweep_.get() };

	// 攻撃のパラメータ：コードの値を初期値として覚えてから、保存したもの（Resources/BossAttack.json）を読む
	for (BossAttackState* attack : attacks_) {
		attack->CaptureDefaults();
	}
	bossParamDefaults_ = BossParamsToJson();
	LoadAttackParams();

	currentAttack_ = nullptr;
	requestedAttack_ = nullptr;
	nextAttackIndex_ = 0;
	if (autoAttack_) {
		SelectNextAttack();
	}
	ApplyObjectTransform();


	// HPゲージの生成・初期化
	hpGauge_ = std::make_unique<HPGauge>();

	HPGauge::Config config;

	config.alignment =
		HPGauge::Alignment::Right;

	config.drainDirection =
		HPGauge::DrainDirection::LeftToRight;

	// テクスチャ
	config.glassTexture =
		"BossHP/Bar.png";

	config.brokenGlassTexture =
		"BossHP/BrokenBar.png";

	config.hpTexture =
		"BossHP/HP.png";

	config.damageTrailTexture =
		"BossHP/HPWhite.png";

	// JSON保存先
	config.jsonPath =
		"Resources/BossHPGauge.json";

	hpGauge_->Initialize(config);

	// HP は満タンから
	ResetHp();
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

		}
		else if (autoAttack_) {

			SelectNextAttack();

		}
		else {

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

	// 被弾のリアクション（揺れ・光・火花）。チュートリアルの速度倍率は掛けない
	UpdateHitReaction(dePaused_ ? 0.0f : deltaTime);

	//移動、色の適用
	ApplyObjectTransform();

	//オブジェクトの更新
	object_->Update();


	// HPゲージの更新
	if (hpGauge_) {
		hpGauge_->Update(GetHpRatio(), deltaTime);
	}

	UpdateModel(dt);
}

void Boss::Draw() {

	if (model_) {

		model_->Draw();

	}
	else {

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

	// 被弾の火花・光（攻撃していなくても出す）
	DrawHitFx();

	fx_->Draw();
}

Math::Vector3 Boss::GetForward() const {

	return { std::sin(yaw_), 0.0f, std::cos(yaw_) };
}

Math::Vector3 Boss::GetModelNodePosition(const std::string& node, const Math::Vector3& fallback) const {

	if (model_) {

		return model_->GetNodeWorldPosition(node);
	}

	const Math::Vector3 forward = GetForward();

	const Math::Vector3 right = { forward.z, 0.0f, -forward.x };

	return { center_.x + right.x * fallback.x + forward.x * fallback.z, center_.y + height_ + fallback.y, center_.z + right.z * fallback.x + forward.z * fallback.z };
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

		const char* prefix = currentAttack_ == omniBomb_.get() ? "Bomb"
			: currentAttack_ == lockOnBeam_.get() ? "Beam"
			: currentAttack_ == barrage_.get() ? "Barrage"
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
	float coreGlow = modelGlowScale_;

	if (attacking && currentAttack_->GetStep() == BossAttackState::Step::Recovery) {

		const bool on = std::fmod(currentAttack_->GetStepTimer(), 0.5f) < 0.25f;

		coreGlow = (on ? 1.6f : 0.3f) * modelGlowScale_;
	}

	// コアに当たった直後は強く光って、だんだん元に戻る
	if (coreGlowTimer_ > 0.0f && react_.coreGlowTime > 0.0f) {

		const float k = coreGlowTimer_ / react_.coreGlowTime;

		coreGlow = (std::max)(coreGlow, coreGlow + (react_.coreGlowPeak - coreGlow) * k * k);
	}

	model_->SetMaterialBrightness("Glow_Core", coreGlow);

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

	// 装甲で弾いたときは、目が光ってにらむ（効いていない）
	float eyeGlow = 1.0f;

	if (eyeTimer_ > 0.0f && react_.eyeTime > 0.0f) {

		const float k = eyeTimer_ / react_.eyeTime;

		eyeGlow += react_.eyeGlow * k * k;
	}

	model_->SetMaterialBrightness("Glow_Eye", modelGlowScale_ * attackGlow * eyeGlow);

	model_->SetMaterialBrightness("Glow_Vent", modelGlowScale_ * attackGlow);

	// 位置：攻撃中の上下はアニメーションに任せる（登場演出などで外から動かす高さだけ反映する）
	// 被弾の揺れ・のけぞり（reactOffset_）も足す
	model_->SetPosition({ center_.x + reactOffset_.x, center_.y + (attacking ? 0.0f : height_) + reactOffset_.y, center_.z + reactOffset_.z });

	model_->SetYaw(yaw_);

	// 色：攻撃ステートの色（警告色など）を少しだけ乗せる
	const float k = modelTintStrength_;

	Math::Vector4 tint = { 1.0f + (color_.x - 1.0f) * k, 1.0f + (color_.y - 1.0f) * k, 1.0f + (color_.z - 1.0f) * k, 1.0f };

	// 被弾：コアなら白く光る、装甲で弾いたら青白くきらめく
	model_->SetTint(ApplyHitTint(tint));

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

	}
	else {

		// 攻撃中なら、今の攻撃が終わってから始める
		requestedAttack_ = attack;
	}
}

// =============================================================================
//  攻撃パラメータの保存・読み込み（Resources/BossAttack.json）
//    { "omniBomb": { "common": {...}, "params": {...} }, "lockOnBeam": ..., "barrage": ..., "sweep": ... }
//    無い項目はコードの値のまま（項目を足しても古いファイルが使える）
// =============================================================================
namespace {
const char* const kAttackParamPath = "Resources/BossAttack.json";
} // namespace

bool Boss::LoadAttackParams() {

	JsonManager::Json json;

	if (!JsonManager::Load(kAttackParamPath, json, false)) {

		deAttackParamMessage_ = "保存したものが無いので、コードの値を使っています";
		return false;
	}

	if (auto it = json.find("boss"); it != json.end() && it->is_object()) {

		BossParamsFromJson(*it);
	}

	for (BossAttackState* attack : attacks_) {

		if (auto it = json.find(attack->GetJsonKey()); it != json.end() && it->is_object()) {

			attack->FromJson(*it);
		}
	}

	deAttackParamMessage_ = std::string("読み込みました（") + kAttackParamPath + "）";
	return true;
}

bool Boss::SaveAttackParams() const {

	JsonManager::Json json = JsonManager::Json::object();

	json["boss"] = BossParamsToJson();

	for (const BossAttackState* attack : attacks_) {

		json[attack->GetJsonKey()] = attack->ToJson();
	}

	return JsonManager::Save(kAttackParamPath, json);
}

void Boss::ResetAttackParams() {

	BossParamsFromJson(bossParamDefaults_);

	for (BossAttackState* attack : attacks_) {

		attack->ResetToDefaults();
	}
}

// =============================================================================
//  ボス全体のパラメータ（攻撃ごとでないもの）
//    { "move": {...}, "hp": {...}, "model": {...}, "hurt": {...}, "reaction": {...} }
//    項目の一覧は BOSS_PARAM_FIELDS の 1 か所だけ（保存と読み込みで項目がずれない）
// =============================================================================
#define BOSS_PARAM_FIELDS(X)                                   \
	X("move", "turnSpeed", turnSpeed_)                         \
	X("hp", "maxHp", maxHp_)                                   \
	X("model", "tintStrength", modelTintStrength_)             \
	X("model", "blendTime", modelBlendTime_)                   \
	X("model", "attackGlow", modelAttackGlow_)                 \
	X("hurt", "bodyRadius", hurt_.bodyRadius)                  \
	X("hurt", "bodyBottom", hurt_.bodyBottom)                  \
	X("hurt", "bodyTop", hurt_.bodyTop)                        \
	X("hurt", "coreRadius", hurt_.coreRadius)                  \
	X("reaction", "flashTime", react_.flashTime)               \
	X("reaction", "flashColor", react_.flashColor)             \
	X("reaction", "shakeTime", react_.shakeTime)               \
	X("reaction", "shakeAmount", react_.shakeAmount)           \
	X("reaction", "shakeFreq", react_.shakeFreq)               \
	X("reaction", "knockback", react_.knockback)               \
	X("reaction", "coreScale", react_.coreScale)               \
	X("reaction", "coreGlowPeak", react_.coreGlowPeak)         \
	X("reaction", "coreGlowTime", react_.coreGlowTime)         \
	X("reaction", "sparkCount", react_.sparkCount)             \
	X("reaction", "sparkSpeed", react_.sparkSpeed)             \
	X("reaction", "sparkLife", react_.sparkLife)               \
	X("reaction", "sparkGravity", react_.sparkGravity)         \
	X("reaction", "sparkLength", react_.sparkLength)           \
	X("reaction", "impactRadius", react_.impactRadius)         \
	X("reaction", "impactTime", react_.impactTime)             \
	X("reaction", "contactRadius", react_.contactRadius)       \
	X("reaction", "contactSparkRate", react_.contactSparkRate) \
	X("reaction", "glintTime", react_.glintTime)               \
	X("reaction", "glintColor", react_.glintColor)             \
	X("reaction", "eyeGlow", react_.eyeGlow)                   \
	X("reaction", "eyeTime", react_.eyeTime)                   \
	X("reaction", "deflectSparkCount", react_.deflectSparkCount) \
	X("reaction", "deflectSparkSpeed", react_.deflectSparkSpeed) \
	X("reaction", "deflectSpread", react_.deflectSpread)       \
	X("reaction", "deflectStrands", react_.deflectStrands)     \
	X("reaction", "deflectStrandLength", react_.deflectStrandLength) \
	X("reaction", "deflectStrandWidth", react_.deflectStrandWidth)

JsonManager::Json Boss::BossParamsToJson() const {

	JsonManager::Json json = JsonManager::Json::object();

#define BOSS_PARAM_WRITE(group, key, member) json[group][key] = member;
	BOSS_PARAM_FIELDS(BOSS_PARAM_WRITE)
#undef BOSS_PARAM_WRITE

	return json;
}

void Boss::BossParamsFromJson(const JsonManager::Json& json) {

	// 無い項目は今の値のまま
	auto group = [&json](const char* name) -> const JsonManager::Json& {
		static const JsonManager::Json kEmpty = JsonManager::Json::object();
		auto it = json.find(name);
		return (it != json.end() && it->is_object()) ? *it : kEmpty;
	};

#define BOSS_PARAM_READ(groupName, key, member) JsonManager::Read(group(groupName), key, member);
	BOSS_PARAM_FIELDS(BOSS_PARAM_READ)
#undef BOSS_PARAM_READ

	// 最大 HP を下げたら今の HP も合わせる
	hp_ = (std::min)(hp_, maxHp_);
}

void Boss::StopAttack() {

	currentAttack_ = nullptr;

	requestedAttack_ = nullptr;

	// 攻撃中に変えた高さと色を元に戻す
	height_ = 0.0f;

	color_ = { 1.0f, 1.0f, 1.0f, 1.0f };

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

	yaw_ = std::numbers::pi_v<float> *0.5f - angle;
}

float Boss::GetFacingAngle() const {

	return std::numbers::pi_v<float> *0.5f - yaw_;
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

	object_->SetPosition({ center_.x, center_.y + baseHeight_ + height_, center_.z });

	object_->SetRotation({ 0.0f, yaw_, 0.0f });

	// 被弾の光（モデルが無いときの block）
	object_->SetModelColor(ApplyHitTint(color_));
}

// =============================================================================
//  ImGui
// =============================================================================
void Boss::DrawImGui() {

#ifdef USE_IMGUI

	// HP関連の専用ウィンドウ
	DrawImGuiHP();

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

	static const char* kStepNames[] = { "Telegraph (予兆)", "Attack (攻撃)", "Recovery (硬直)", "Finished" };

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


	// デバッグ：出す攻撃を固定する
	std::vector<const char*> items = { "Loop (順番)" };

	for (BossAttackState* attack : attacks_) {

		items.push_back(attack->GetName());
	}

	int selected = deForcedAttackIndex_ + 1;

	if (ImGui::Combo("Attack select", &selected, items.data(), static_cast<int>(items.size()))) {

		deForcedAttackIndex_ = selected - 1;
	}

	DrawAttackTuningImGui();

	// 仕様：爆撃の半径 ≥ ステージ半径（避けられない）
	if (omniBomb_->GetParams().radius < stageRadius_) {

		ImGui::TextColored({ 1.0f, 0.3f, 0.3f, 1.0f }, "全方位爆撃の半径がステージ半径(%.1f)未満です", stageRadius_);
	}

	// 仕様：扇の半径 ＜ ステージ半径（離れれば避けられる）
	if (sweep_->GetParams().radius >= stageRadius_) {

		ImGui::TextColored({ 1.0f, 0.3f, 0.3f, 1.0f }, "薙ぎ払いの半径がステージ半径(%.1f)以上です", stageRadius_);
	}

	if (ImGui::CollapsingHeader("HP")) {

		ImGui::ProgressBar(GetHpRatio(), { -1.0f, 0.0f });

		ImGui::Text("HP %.0f / %.0f%s", hp_, maxHp_, IsDefeated() ? "（撃破）" : "");

		if (ImGui::DragFloat("最大 HP", &maxHp_, 10.0f, 1.0f, 100000.0f)) {

			hp_ = (std::min)(hp_, maxHp_);
		}

		ImGui::SliderFloat("今の HP", &hp_, 0.0f, maxHp_);

		ImGui::DragFloat("これより下げない", &hpFloor_, 1.0f, 0.0f, maxHp_);

		if (ImGui::Button("満タンに戻す")) {

			ResetHp();
		}

		ImGui::SameLine();

		if (ImGui::Button("テスト：100 ダメージ")) {

			hp_ = (std::max)(hp_ - 100.0f, (std::min)(hpFloor_, hp_));
		}

		if (hpGauge_ && ImGui::TreeNode("HP ゲージ（BossHPGauge）")) {

			hpGauge_->DrawImGui();

			ImGui::TreePop();
		}
	}

	if (ImGui::CollapsingHeader("Hit (被弾・くらい判定)")) {

		ImGui::Text("当たった回数 %d（コア %d / 装甲で弾いた %d）", deHitCount_, deCoreHitCount_, deDeflectCount_);

		ImGui::Text("ダメージ 最後 %.1f / 合計 %.1f（HP はまだ無い）", deLastDamage_, deDamageTotal_);

		if (ImGui::Button("記録を消す")) {

			deHitCount_ = 0;
			deCoreHitCount_ = 0;
			deDeflectCount_ = 0;
			deDamageTotal_ = 0.0f;
			deLastDamage_ = 0.0f;
		}

		ImGui::SameLine();

		if (ImGui::Button("テスト：正面から当てる（弾く）")) {

			const Math::Vector3 forward = GetForward();
			const Math::Vector3 body = GetModelNodePosition("Body", { 0.0f, 2.2f, 0.0f });
			const Math::Vector3 from = { body.x + forward.x * 10.0f, body.y + 1.5f, body.z + forward.z * 10.0f };
			const RayHit hit = RaycastHurt(from, { body.x, body.y + 1.5f, body.z });

			if (hit.IsHit()) {

				ReceiveHit(0.0f, hit, { -forward.x, 0.0f, -forward.z });
			}
		}

		ImGui::SameLine();

		if (ImGui::Button("テスト：コアに当てる")) {

			const Math::Vector3 forward = GetForward();
			const Math::Vector3 core = GetModelNodePosition("Core", { 0.0f, 4.0f, -1.45f });
			const Math::Vector3 from = { core.x - forward.x * 10.0f, core.y, core.z - forward.z * 10.0f };
			const RayHit hit = RaycastHurt(from, core);

			if (hit.IsHit()) {

				ReceiveHit(0.0f, hit, forward);
			}
		}

		ImGui::Checkbox("くらい判定の形を表示", &deDrawHurt_);

		if (ImGui::TreeNode("くらい判定")) {

			ImGui::DragFloat("胴体の太さ", &hurt_.bodyRadius, 0.05f, 0.1f, 5.0f);
			ImGui::DragFloat("胴体の下端（Body から）", &hurt_.bodyBottom, 0.05f, -5.0f, 5.0f);
			ImGui::DragFloat("胴体の上端（Body から）", &hurt_.bodyTop, 0.05f, -5.0f, 8.0f);
			ImGui::DragFloat("コアの大きさ", &hurt_.coreRadius, 0.05f, 0.1f, 3.0f);
			ImGui::TreePop();
		}

		if (ImGui::TreeNode("リアクション")) {

			ImGui::DragFloat("白く光る時間", &react_.flashTime, 0.01f, 0.0f, 1.0f);
			ImGui::ColorEdit3("光る色（1 より大きいと明るく）", &react_.flashColor.x, ImGuiColorEditFlags_HDR | ImGuiColorEditFlags_Float);
			ImGui::DragFloat("揺れる時間", &react_.shakeTime, 0.01f, 0.0f, 2.0f);
			ImGui::DragFloat("揺れの大きさ", &react_.shakeAmount, 0.01f, 0.0f, 1.0f);
			ImGui::DragFloat("揺れの速さ", &react_.shakeFreq, 0.5f, 0.0f, 100.0f);
			ImGui::DragFloat("のけぞる距離", &react_.knockback, 0.01f, 0.0f, 2.0f);
			ImGui::DragFloat("コアのときの倍率", &react_.coreScale, 0.05f, 1.0f, 5.0f);
			ImGui::DragFloat("コアの光（最大）", &react_.coreGlowPeak, 0.1f, 1.0f, 10.0f);
			ImGui::DragFloat("コアの光が戻る時間", &react_.coreGlowTime, 0.01f, 0.0f, 3.0f);
			ImGui::DragInt("火花の数", &react_.sparkCount, 1.0f, 0, 60);
			ImGui::DragFloat("火花の速さ", &react_.sparkSpeed, 0.1f, 0.0f, 40.0f);
			ImGui::DragFloat("火花の寿命", &react_.sparkLife, 0.01f, 0.05f, 2.0f);
			ImGui::DragFloat("火花の重力", &react_.sparkGravity, 0.1f, 0.0f, 50.0f);
			ImGui::DragFloat("火花の筋の長さ", &react_.sparkLength, 0.005f, 0.0f, 0.2f);
			ImGui::DragFloat("当たった瞬間の光", &react_.impactRadius, 0.05f, 0.0f, 5.0f);
			ImGui::DragFloat("当たった瞬間の光の時間", &react_.impactTime, 0.01f, 0.01f, 1.0f);
			ImGui::DragFloat("当たり続けている所の光", &react_.contactRadius, 0.05f, 0.0f, 3.0f);
			ImGui::DragFloat("当たり続けている所の火花（個/秒）", &react_.contactSparkRate, 1.0f, 0.0f, 200.0f);
			ImGui::SeparatorText("装甲で弾いた（胴体・効いていない）");
			ImGui::DragFloat("きらめく時間", &react_.glintTime, 0.01f, 0.0f, 1.0f);
			ImGui::ColorEdit3("きらめく色", &react_.glintColor.x, ImGuiColorEditFlags_HDR | ImGuiColorEditFlags_Float);
			ImGui::DragFloat("目の光（にらむ）", &react_.eyeGlow, 0.05f, 0.0f, 10.0f);
			ImGui::DragFloat("目の光が戻る時間", &react_.eyeTime, 0.01f, 0.0f, 3.0f);
			ImGui::DragInt("弾いた火花の数", &react_.deflectSparkCount, 1.0f, 0, 60);
			ImGui::DragFloat("弾いた火花の速さ（倍率）", &react_.deflectSparkSpeed, 0.05f, 0.0f, 5.0f);
			ImGui::DragFloat("弾いた火花のばらつき", &react_.deflectSpread, 0.01f, 0.0f, 2.0f);
			ImGui::DragInt("弾かれたビームの筋の数", &react_.deflectStrands, 1.0f, 0, 8);
			ImGui::DragFloat("弾かれたビームの筋の長さ", &react_.deflectStrandLength, 0.05f, 0.0f, 10.0f);
			ImGui::DragFloat("弾かれたビームの筋の太さ", &react_.deflectStrandWidth, 0.01f, 0.0f, 1.0f);
			ImGui::TreePop();
		}
	}

	ImGui::End();

#endif
}

void Boss::DrawImGuiHP()
{

#ifdef USE_IMGUI

	if (ImGui::Begin("Boss HP")) {

		// =========================
		// HP情報
		// =========================

		ImGui::SeparatorText("Status");

		ImGui::Text(
			"HP : %.1f / %.1f",
			hp_,
			maxHp_
		);

		ImGui::ProgressBar(
			GetHpRatio(),
			{ -1.0f, 0.0f }
		);

		ImGui::Text(
			"HP Ratio : %.1f%%",
			GetHpRatio() * 100.0f
		);

		ImGui::Text(
			"Defeated : %s",
			IsDefeated() ? "True" : "False"
		);

		// =========================
		// HP設定
		// =========================

		ImGui::SeparatorText("Parameters");

		if (ImGui::DragFloat(
			"Max HP",
			&maxHp_,
			10.0f,
			1.0f,
			100000.0f,
			"%.1f",
			ImGuiSliderFlags_AlwaysClamp
		)) {
			hp_ = std::clamp(
				hp_, 0.0f, maxHp_
			);

			hpFloor_ = std::clamp(
				hpFloor_, 0.0f, maxHp_
			);
		}

		ImGui::SliderFloat(
			"Current HP",
			&hp_,
			0.0f,
			maxHp_,
			"%.1f",
			ImGuiSliderFlags_AlwaysClamp
		);

		ImGui::DragFloat(
			"HP Floor",
			&hpFloor_,
			1.0f,
			0.0f,
			maxHp_,
			"%.1f",
			ImGuiSliderFlags_AlwaysClamp
		);

		// =========================
		// ダメージテスト
		// =========================

		ImGui::SeparatorText("Damage Test");

		ImGui::DragFloat(
			"Test Damage",
			&deTestDamage_,
			1.0f,
			0.0f,
			100000.0f,
			"%.1f",
			ImGuiSliderFlags_AlwaysClamp
		);

		// ゲージ確認用のダメージ処理
		const auto applyDamage = [this](float damage) {

			if (damage <= 0.0f) {
				return;
			}

			const float floorHp =
				(std::min)(hpFloor_, hp_);

			hp_ = (std::max)(
				hp_ - damage,
				floorHp
				);

			hp_ = std::clamp(
				hp_, 0.0f, maxHp_
			);
			};

		if (ImGui::Button("Apply Damage")) {
			applyDamage(deTestDamage_);
		}

		ImGui::SameLine();

		if (ImGui::Button("Reset HP")) {
			ResetHp();
		}

		// =========================
		// 割合ダメージ
		// =========================

		ImGui::SeparatorText("Ratio Damage");

		if (ImGui::Button("1%")) {
			applyDamage(maxHp_ * 0.01f);
		}

		ImGui::SameLine();

		if (ImGui::Button("5%")) {
			applyDamage(maxHp_ * 0.05f);
		}

		ImGui::SameLine();

		if (ImGui::Button("10%")) {
			applyDamage(maxHp_ * 0.10f);
		}

		ImGui::SameLine();

		if (ImGui::Button("30%")) {
			applyDamage(maxHp_ * 0.30f);
		}

		ImGui::SameLine();

		if (ImGui::Button("100%")) {
			applyDamage(maxHp_);
		}

		// =========================
		// HPゲージの設定
		// =========================

		ImGui::SeparatorText("HP Gauge");

		if (hpGauge_) {
			hpGauge_->DrawImGui();
		}
	}

	ImGui::End();

#endif

}

// =============================================================================
//  くらい判定（自機の攻撃が当たる形）
//    胴体：Body ノードを通る縦のカプセル（太さ bodyRadius、Body から bodyBottom 〜 bodyTop）
//    コア：Core ノードの球（coreRadius）
//    線分が先に当たった方を返す。コアは背中にあるので、正面から撃つと胴体、背後から撃つとコアに当たる
// =============================================================================
namespace {

	// 線分（start、向き dir（長さ 1）、長さ length）が球に入る距離。始点が中なら 0。当たらなければ false
	bool SegmentSphere(const Math::Vector3& start, const Math::Vector3& dir, float length, const Math::Vector3& center, float radius, float& outT) {

		const Math::Vector3 m = { start.x - center.x, start.y - center.y, start.z - center.z };

		const float c = m.x * m.x + m.y * m.y + m.z * m.z - radius * radius;

		if (c <= 0.0f) {

			outT = 0.0f;
			return true;
		}

		const float b = m.x * dir.x + m.y * dir.y + m.z * dir.z;

		const float disc = b * b - c;

		if (b > 0.0f || disc < 0.0f) {

			return false;
		}

		const float t = -b - std::sqrt(disc);

		if (t < 0.0f || t > length) {

			return false;
		}

		outT = t;
		return true;
	}

	// 線分が縦のカプセル（軸 x,z、y は bottom〜top、太さ radius）に入る距離
	bool SegmentCapsuleY(const Math::Vector3& start, const Math::Vector3& dir, float length, float axisX, float axisZ, float bottom, float top, float radius, float& outT) {

		if (top < bottom) {

			std::swap(top, bottom);
		}

		bool found = false;

		float best = length;

		// 始点が中
		{
			const float dx = start.x - axisX;
			const float dz = start.z - axisZ;
			const float y = std::clamp(start.y, bottom, top);
			const float dy = start.y - y;

			if (dx * dx + dy * dy + dz * dz <= radius * radius) {

				outT = 0.0f;
				return true;
			}
		}

		// 円柱の側面
		const float a = dir.x * dir.x + dir.z * dir.z;

		if (a > 1e-6f) {

			const float mx = start.x - axisX;
			const float mz = start.z - axisZ;
			const float b = mx * dir.x + mz * dir.z;
			const float c = mx * mx + mz * mz - radius * radius;
			const float disc = b * b - a * c;

			if (disc >= 0.0f) {

				const float t = (-b - std::sqrt(disc)) / a;
				const float y = start.y + dir.y * t;

				if (t >= 0.0f && t <= best && y >= bottom && y <= top) {

					best = t;
					found = true;
				}
			}
		}

		// 上下の半球
		float t = 0.0f;

		if (SegmentSphere(start, dir, length, { axisX, bottom, axisZ }, radius, t) && t <= best) {

			best = t;
			found = true;
		}

		if (SegmentSphere(start, dir, length, { axisX, top, axisZ }, radius, t) && t <= best) {

			best = t;
			found = true;
		}

		if (found) {

			outT = best;
		}

		return found;
	}

} // namespace

Boss::RayHit Boss::RaycastHurt(const Math::Vector3& start, const Math::Vector3& end) const {

	RayHit result{};

	Math::Vector3 dir = { end.x - start.x, end.y - start.y, end.z - start.z };

	const float length = std::sqrt(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);

	if (length < 1e-5f) {

		return result;
	}

	dir = { dir.x / length, dir.y / length, dir.z / length };

	float best = length;

	float t = 0.0f;

	// 胴体
	const Math::Vector3 body = GetModelNodePosition("Body", { 0.0f, 2.2f, 0.0f });

	if (SegmentCapsuleY(start, dir, length, body.x, body.z, body.y + hurt_.bodyBottom, body.y + hurt_.bodyTop, hurt_.bodyRadius, t) && t <= best) {

		best = t;
		result.part = HurtPart::Body;
	}

	// コア（胴体と同じ距離ならコアを優先する）
	const Math::Vector3 core = GetModelNodePosition("Core", { 0.0f, 4.0f, -1.45f });

	if (SegmentSphere(start, dir, length, core, hurt_.coreRadius, t) && t <= best + 0.05f) {

		best = (std::min)(t, best);
		result.part = HurtPart::Core;
	}

	if (result.IsHit()) {

		result.distance = best;
		result.point = { start.x + dir.x * best, start.y + dir.y * best, start.z + dir.z * best };

		// 面の向き：胴体はカプセルの軸から、コアは球の中心から外へ
		Math::Vector3 n{};

		if (result.part == HurtPart::Core) {

			n = { result.point.x - core.x, result.point.y - core.y, result.point.z - core.z };

		}
		else {

			const float axisY = std::clamp(result.point.y, body.y + (std::min)(hurt_.bodyBottom, hurt_.bodyTop), body.y + (std::max)(hurt_.bodyBottom, hurt_.bodyTop));

			n = { result.point.x - body.x, result.point.y - axisY, result.point.z - body.z };
		}

		const float nl = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);

		// 始点が中にあるときは、撃ってきた方を向ける
		result.normal = nl > 1e-4f ? Math::Vector3{ n.x / nl, n.y / nl, n.z / nl } : Math::Vector3{ -dir.x, -dir.y, -dir.z };
	}

	return result;
}

// =============================================================================
//  被弾のリアクション
// =============================================================================
void Boss::ReceiveHit(float damage, const RayHit& hit, const Math::Vector3& direction) {

	if (!hit.IsHit()) {

		return;
	}

	const bool core = hit.part == HurtPart::Core;

	++deHitCount_;

	if (core) {

		++deCoreHitCount_;

	}
	else {

		++deDeflectCount_;
	}

	deLastDamage_ = damage;

	deDamageTotal_ += damage;

	// HP を減らす（SetHpFloor より下げない）
	if (damage > 0.0f && hp_ > 0.0f) {

		hp_ = (std::max)(hp_ - damage, (std::min)(hpFloor_, hp_));
	}

	// ---- 装甲で弾いた（胴体。効いていない）----
	//   のけぞらない・白く光らない。装甲が一瞬きらめいて、火花は反射の向きへ鋭く散る。目が光ってにらむ
	if (!core) {

		glintTimer_ = react_.glintTime;

		eyeTimer_ = react_.eyeTime;

		impacts_.push_back({ hit.point, 0.0f, false });

		SpawnSparks(hit.point, Reflect(direction, hit.normal), react_.deflectSparkCount, react_.deflectSparkSpeed, false, react_.deflectSpread, 0.1f);

		return;
	}

	// ---- コア（効いた）----

	// のけぞる向き（水平）
	Math::Vector3 dir = { direction.x, 0.0f, direction.z };

	const float len = std::sqrt(dir.x * dir.x + dir.z * dir.z);

	knockDir_ = len > 1e-5f ? Math::Vector3{ dir.x / len, 0.0f, dir.z / len } : Math::Vector3{ 0.0f, 0.0f, 0.0f };

	flashTimer_ = react_.flashTime;

	shakeTimer_ = react_.shakeTime;

	shakeStrength_ = core ? react_.coreScale : 1.0f;

	if (core) {

		coreGlowTimer_ = react_.coreGlowTime;
	}

	impacts_.push_back({ hit.point, 0.0f, core });

	// 火花は撃ってきた方へはね返る
	const int count = static_cast<int>(static_cast<float>(react_.sparkCount) * (core ? react_.coreScale : 1.0f));

	SpawnSparks(hit.point, { -direction.x, -direction.y, -direction.z }, count, 1.3f, true, 0.9f, 0.5f);
}

void Boss::ResetHp() {

	hp_ = maxHp_;
}

void Boss::SetBeamContact(const RayHit& hit, const Math::Vector3& direction) {

	hasContact_ = hit.IsHit();

	contactPoint_ = hit.point;

	contactPart_ = hit.part;

	contactReflect_ = Reflect(direction, hit.normal);
}

Math::Vector3 Boss::Reflect(const Math::Vector3& direction, const Math::Vector3& normal) {

	const float len = std::sqrt(direction.x * direction.x + direction.y * direction.y + direction.z * direction.z);

	if (len < 1e-5f) {

		return normal;
	}

	const Math::Vector3 d = { direction.x / len, direction.y / len, direction.z / len };

	const float dn = d.x * normal.x + d.y * normal.y + d.z * normal.z;

	Math::Vector3 r = { d.x - 2.0f * dn * normal.x, d.y - 2.0f * dn * normal.y, d.z - 2.0f * dn * normal.z };

	// 面をかすめたときは、面から少し離れる向きへ
	const float rn = r.x * normal.x + r.y * normal.y + r.z * normal.z;

	if (rn < 0.2f) {

		r = { r.x + normal.x * (0.2f - rn), r.y + normal.y * (0.2f - rn), r.z + normal.z * (0.2f - rn) };
	}

	const float rl = std::sqrt(r.x * r.x + r.y * r.y + r.z * r.z);

	return rl > 1e-5f ? Math::Vector3{ r.x / rl, r.y / rl, r.z / rl } : normal;
}

Math::Vector4 Boss::ApplyHitTint(const Math::Vector4& base) const {

	Math::Vector4 tint = base;

	// 装甲で弾いた：青白く一瞬きらめく
	if (glintTimer_ > 0.0f && react_.glintTime > 0.0f) {

		const float g = glintTimer_ / react_.glintTime;

		tint.x += (react_.glintColor.x - tint.x) * g;
		tint.y += (react_.glintColor.y - tint.y) * g;
		tint.z += (react_.glintColor.z - tint.z) * g;
	}

	// コアに当たった：白く光る
	if (flashTimer_ > 0.0f && react_.flashTime > 0.0f) {

		const float f = flashTimer_ / react_.flashTime;

		tint.x += (react_.flashColor.x - tint.x) * f;
		tint.y += (react_.flashColor.y - tint.y) * f;
		tint.z += (react_.flashColor.z - tint.z) * f;
	}

	return tint;
}

void Boss::SpawnSparks(const Math::Vector3& point, const Math::Vector3& direction, int count, float speedScale, bool core, float spread, float upBias) {

	auto random01 = [this] {
		randomState_ ^= randomState_ << 13;
		randomState_ ^= randomState_ >> 17;
		randomState_ ^= randomState_ << 5;
		return static_cast<float>(randomState_ & 0xFFFFFF) / static_cast<float>(0xFFFFFF);
		};

	Math::Vector3 back = direction;

	const float backLen = std::sqrt(back.x * back.x + back.y * back.y + back.z * back.z);

	back = backLen > 1e-5f ? Math::Vector3{ back.x / backLen, back.y / backLen, back.z / backLen } : Math::Vector3{ 0.0f, 1.0f, 0.0f };

	for (int i = 0; i < count; ++i) {

		// 飛ばす向き ＋ ばらつき ＋ 上向き
		Math::Vector3 v = { back.x * 0.8f + (random01() * 2.0f - 1.0f) * spread, back.y * 0.8f + (random01() * 2.0f - 1.0f) * spread + upBias,
						   back.z * 0.8f + (random01() * 2.0f - 1.0f) * spread };

		const float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);

		const float speed = react_.sparkSpeed * speedScale * (0.45f + 0.55f * random01()) / (std::max)(l, 1e-5f);

		const float life = react_.sparkLife * (0.6f + 0.4f * random01());

		sparks_.push_back({ point,{ v.x * speed, v.y * speed, v.z * speed }, life, life, core });
	}
}

void Boss::UpdateHitReaction(float deltaTime) {

	flashTimer_ = (std::max)(0.0f, flashTimer_ - deltaTime);

	glintTimer_ = (std::max)(0.0f, glintTimer_ - deltaTime);

	eyeTimer_ = (std::max)(0.0f, eyeTimer_ - deltaTime);

	coreGlowTimer_ = (std::max)(0.0f, coreGlowTimer_ - deltaTime);

	shakeTimer_ = (std::max)(0.0f, shakeTimer_ - deltaTime);

	// 揺れ・のけぞり：当たった瞬間に攻撃の向きへ押されて、揺れながら戻る
	reactOffset_ = { 0.0f, 0.0f, 0.0f };

	if (shakeTimer_ > 0.0f && react_.shakeTime > 0.0f) {

		const float s = shakeTimer_ / react_.shakeTime; // 1 → 0

		const float strength = shakeStrength_;

		const float push = react_.knockback * strength * s * s;

		const float phase = (react_.shakeTime - shakeTimer_) * react_.shakeFreq;

		const float jitter = react_.shakeAmount * strength * s;

		// 揺れは攻撃の向きと直角に（横揺れ）と、少し上下
		const Math::Vector3 side = { knockDir_.z, 0.0f, -knockDir_.x };

		reactOffset_.x = knockDir_.x * push + side.x * std::sin(phase) * jitter;
		reactOffset_.y = std::sin(phase * 1.3f + 1.0f) * jitter * 0.5f;
		reactOffset_.z = knockDir_.z * push + side.z * std::sin(phase) * jitter;
	}

	// 当たり続けている所から小さな火花（前のフレームの SetBeamContact）
	if (hasContact_) {

		contactSparkAccum_ += react_.contactSparkRate * deltaTime;

		const int count = static_cast<int>(contactSparkAccum_);

		contactSparkAccum_ -= static_cast<float>(count);

		if (count > 0) {

			if (contactPart_ == HurtPart::Core) {

				SpawnSparks(contactPoint_, { 0.0f, 1.0f, 0.0f }, count, 0.5f, true, 0.9f, 0.5f);

			}
			else {

				// 胴体：弾かれて反射の向きへ散る
				SpawnSparks(contactPoint_, contactReflect_, count, react_.deflectSparkSpeed * 0.7f, false, react_.deflectSpread, 0.1f);
			}
		}

	}
	else {

		contactSparkAccum_ = 0.0f;
	}

	hasContact_ = false;

	// 火花
	for (Spark& spark : sparks_) {

		spark.velocity.y -= react_.sparkGravity * deltaTime;
		spark.position.x += spark.velocity.x * deltaTime;
		spark.position.y += spark.velocity.y * deltaTime;
		spark.position.z += spark.velocity.z * deltaTime;
		spark.life -= deltaTime;
	}

	std::erase_if(sparks_, [](const Spark& spark) { return spark.life <= 0.0f; });

	for (Impact& impact : impacts_) {

		impact.time += deltaTime;
	}

	std::erase_if(impacts_, [this](const Impact& impact) { return impact.time >= react_.impactTime; });

	// くらい判定の形（デバッグ）
	if (deDrawHurt_) {

		LineManager* lines = LineManager::GetInstance();

		const Math::Vector3 body = GetModelNodePosition("Body", { 0.0f, 2.2f, 0.0f });

		const Math::Vector4 bodyColor = { 1.0f, 0.8f, 0.2f, 1.0f };

		lines->DrawSphere({ body.x, body.y + hurt_.bodyBottom, body.z }, hurt_.bodyRadius, bodyColor, 16);

		lines->DrawSphere({ body.x, body.y + hurt_.bodyTop, body.z }, hurt_.bodyRadius, bodyColor, 16);

		lines->DrawSphere(GetModelNodePosition("Core", { 0.0f, 4.0f, -1.45f }), hurt_.coreRadius, { 1.0f, 0.2f, 0.2f, 1.0f }, 16);
	}
}

void Boss::DrawHitFx() {

	// 火花：進む向きに伸びた光の筋
	for (const Spark& spark : sparks_) {

		const float k = std::clamp(spark.life / (std::max)(spark.maxLife, 1e-5f), 0.0f, 1.0f);

		const Math::Vector3 tail = { spark.position.x - spark.velocity.x * react_.sparkLength, spark.position.y - spark.velocity.y * react_.sparkLength,
									spark.position.z - spark.velocity.z * react_.sparkLength };

		// コア：赤みのある火花。弾いた：青白い火花
		const Math::Vector4 color = spark.core ? Math::Vector4{ 1.0f, 0.45f, 0.3f, k } : Math::Vector4{ 0.75f, 0.9f, 1.0f, k };

		fx_->Beam(tail, spark.position, 0.07f * (0.5f + 0.5f * k), color);
	}

	// 当たった瞬間の光：ぱっと広がって消える
	for (const Impact& impact : impacts_) {

		const float k = std::clamp(impact.time / (std::max)(react_.impactTime, 1e-5f), 0.0f, 1.0f);

		// 弾いたときは小さく、青白く
		const float radius = react_.impactRadius * (impact.core ? react_.coreScale : 0.7f) * (0.4f + 0.6f * std::sqrt(k));

		const Math::Vector4 color = impact.core ? Math::Vector4{ 1.0f, 0.4f, 0.3f, 1.0f - k } : Math::Vector4{ 0.7f, 0.9f, 1.0f, 1.0f - k };

		fx_->Orb(impact.position, radius, color);
	}

	// ビームが当たり続けている所の光（ちらつく）
	if (hasContact_) {

		const float flicker = 0.8f + 0.2f * std::sin(fxTime_ * 47.0f) * std::sin(fxTime_ * 23.0f);

		const Math::Vector4 color = contactPart_ == HurtPart::Core ? Math::Vector4{ 1.0f, 0.5f, 0.4f, 0.85f } : Math::Vector4{ 0.6f, 0.85f, 1.0f, 0.8f };

		fx_->Orb(contactPoint_, react_.contactRadius * flicker, color);

		// 胴体：弾かれたビームが、反射の向きへ何本かに分かれて散る（ちらつきながら向きが少しずつ揺れる）
		if (contactPart_ != HurtPart::Core) {

			const Math::Vector3 r = contactReflect_;

			// r に直角な 2 本の向き
			Math::Vector3 a = std::abs(r.y) < 0.9f ? Math::Vector3{ -r.z, 0.0f, r.x } : Math::Vector3{ 1.0f, 0.0f, 0.0f };

			const float al = std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z);

			a = { a.x / al, a.y / al, a.z / al };

			const Math::Vector3 b = { r.y * a.z - r.z * a.y, r.z * a.x - r.x * a.z, r.x * a.y - r.y * a.x };

			for (int i = 0; i < react_.deflectStrands; ++i) {

				const float fi = static_cast<float>(i);

				const float angle = fi * 2.39996f + fxTime_ * (3.0f + fi);

				const float wobble = 0.35f + 0.15f * std::sin(fxTime_ * 17.0f + fi * 1.7f);

				Math::Vector3 d = { r.x + (a.x * std::cos(angle) + b.x * std::sin(angle)) * wobble, r.y + (a.y * std::cos(angle) + b.y * std::sin(angle)) * wobble,
								   r.z + (a.z * std::cos(angle) + b.z * std::sin(angle)) * wobble };

				const float dl = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);

				const float length = react_.deflectStrandLength * (0.6f + 0.4f * std::sin(fxTime_ * 29.0f + fi * 2.3f) * std::sin(fxTime_ * 13.0f + fi));

				const Math::Vector3 tip = { contactPoint_.x + d.x / dl * length, contactPoint_.y + d.y / dl * length, contactPoint_.z + d.z / dl * length };

				fx_->Beam(contactPoint_, tip, react_.deflectStrandWidth, { 0.4f, 0.85f, 1.0f, 0.7f * flicker });
			}
		}
	}
}

// =============================================================================
//  攻撃の調整（ImGui）
//    ・保存 / 読み込み / 初期値に戻す（Resources/BossAttack.json）
//    ・攻撃ごとのタブ：「今すぐ出す」「この攻撃だけくり返す」、予兆 → 攻撃 → 硬直 の長さと今の進み、パラメータ
// =============================================================================
void Boss::DrawAttackTuningImGui() {

#ifdef USE_IMGUI

	if (!ImGui::CollapsingHeader("攻撃の調整 (Attack tuning)", ImGuiTreeNodeFlags_DefaultOpen)) {

		return;
	}

	if (ImGui::Button("保存 (Save)")) {

		deAttackParamMessage_ = SaveAttackParams() ? std::string("保存しました（") + kAttackParamPath + "）" : "保存に失敗しました";
	}

	ImGui::SameLine();

	if (ImGui::Button("読み込み直す (Reload)")) {

		LoadAttackParams();
	}

	ImGui::SameLine();

	if (ImGui::Button("全部コードの値に戻す")) {

		ResetAttackParams();

		deAttackParamMessage_ = "コードの値に戻しました（保存するまでファイルはそのまま）";
	}

	if (!deAttackParamMessage_.empty()) {

		ImGui::TextDisabled("%s", deAttackParamMessage_.c_str());
	}

	ImGui::TextDisabled("保存するもの：ボス全体（下）、くらい判定・被弾リアクション（「Hit」）、攻撃ごとのパラメータ（タブ）");

	// ---- ボス全体（攻撃ごとでないもの）----
	if (ImGui::TreeNodeEx("ボス全体 (動き・HP・見た目)", ImGuiTreeNodeFlags_DefaultOpen)) {

		constexpr float kRadToDeg = 180.0f / std::numbers::pi_v<float>;

		// 旋回速度は「度/秒」で見せる（中はラジアン/秒）
		float turnDeg = turnSpeed_ * kRadToDeg;

		if (ImGui::DragFloat("旋回速度 (Turn speed)", &turnDeg, 1.0f, 0.0f, 720.0f, "%.0f 度/秒")) {

			turnSpeed_ = turnDeg / kRadToDeg;
		}

		if (ImGui::IsItemHovered()) {

			ImGui::SetTooltip("自機の方へ向きを変える速さの上限（薙ぎ払いの予兆などで使う）。半周（180 度）に %.2f 秒", turnDeg > 0.0f ? 180.0f / turnDeg : 0.0f);
		}

		if (ImGui::DragFloat("最大 HP (Max HP)", &maxHp_, 10.0f, 1.0f, 100000.0f, "%.0f")) {

			hp_ = (std::min)(hp_, maxHp_);
		}

		ImGui::SameLine();

		if (ImGui::SmallButton("満タンに")) {

			ResetHp();
		}

		if (ImGui::TreeNode("見た目（モデル）")) {

			ImGui::SliderFloat("攻撃の色（警告色）の乗り具合", &modelTintStrength_, 0.0f, 1.0f);

			ImGui::DragFloat("アニメーションを混ぜる時間", &modelBlendTime_, 0.01f, 0.0f, 1.0f, "%.2f 秒");

			ImGui::DragFloat("予兆で目・排気口を明るく", &modelAttackGlow_, 0.05f, 0.0f, 5.0f, "%.2f");

			ImGui::TreePop();
		}

		if (ImGui::Button("ボス全体をコードの値に戻す")) {

			BossParamsFromJson(bossParamDefaults_);
		}

		ImGui::TreePop();
	}

	if (!ImGui::BeginTabBar("BossAttacks")) {

		return;
	}

	for (int i = 0; i < static_cast<int>(attacks_.size()); ++i) {

		BossAttackState* attack = attacks_[i];

		const bool running = currentAttack_ == attack && !attack->IsFinished();

		// 出している攻撃のタブ名に「●」（### 以降は ID なので、名前が変わってもタブは同じ）
		const std::string label = std::string(running ? "● " : "") + attack->GetName() + "###attack" + std::to_string(i);

		if (!ImGui::BeginTabItem(label.c_str())) {

			continue;
		}

		ImGui::PushID(i);

		// ---- 試す ----
		if (ImGui::Button("今すぐ出す")) {

			// 今の攻撃を打ち切って、この攻撃を最初から
			StopAttack();

			ChangeAttack(attack);
		}

		ImGui::SameLine();

		bool loopThis = deForcedAttackIndex_ == i;

		if (ImGui::Checkbox("この攻撃だけくり返す", &loopThis)) {

			deForcedAttackIndex_ = loopThis ? i : -1;
		}

		ImGui::SameLine();

		ImGui::Checkbox("一時停止", &dePaused_);

		if (loopThis && !autoAttack_) {

			ImGui::TextDisabled("自動で攻撃しない場面なので、くり返すには「今すぐ出す」を押す");
		}

		ImGui::SetNextItemWidth(160.0f);

		ImGui::SliderFloat("速さ（スロー確認）", &speedScale_, 0.1f, 2.0f, "%.2f 倍");

		ImGui::SameLine();

		ImGui::Checkbox("判定の範囲を線で出す", &deDrawLines_);

		ImGui::Separator();

		attack->DrawImGui();

		ImGui::PopID();

		ImGui::EndTabItem();
	}

	ImGui::EndTabBar();

#endif
}
