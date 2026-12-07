#include "BossIntro.h"
#include "../../Boss/Boss.h"
#include "Input.h"
#include "LineManager.h"
#include "TextManager.h"
#include "TextObject.h"
#include "UniversalCamera.h"
#include <algorithm>
#include <cmath>
#include <numbers>
#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

using namespace TuboEngine;

namespace {
// ---- タイムライン（秒）。絵コンテ v0.1 のカット割り ----
constexpr float kC1End = 0.8f;   // 真上
constexpr float kC2End = 3.0f;   // 回りながら降りる
constexpr float kC3End = 3.6f;   // 正面で間
constexpr float kSinkEnd = 3.9f; // C4（block）：沈む
constexpr float kJumpTop = 4.15f; //     跳ねる
constexpr float kLand = 4.3f;    //     着地（揺れ・衝撃の輪）
constexpr float kC4End = 4.6f;   //     光が収まる
constexpr float kC5End = 5.4f;   // 自機の後ろへ戻る → 操作開始
constexpr float kTextEnd = 6.4f; // テロップが消える

// ---- 機体モデルのリアクション（秒）----
constexpr float kWakeStart = 2.3f;               // C2 の終わり：Recovery（うなだれ）→ Idle（顔を上げる）
constexpr float kWakeBlend = 0.7f;               //   ゆっくり起き上がる
constexpr float kRoarEnd = kC3End + 0.55f;       // C4：Bomb_Telegraph（2.5 秒の動き）をここまでに速回しする
constexpr float kSlamLandOffset = 0.15f;         //     Bomb_Attack の着地の瞬間（アニメーション内の時刻）
constexpr float kSlamEnd = kRoarEnd + 0.6f;      //     Bomb_Attack が終わる → Idle に戻す
static_assert(kRoarEnd + kSlamLandOffset <= kLand + 0.001f && kRoarEnd + kSlamLandOffset >= kLand - 0.001f, "着地の時刻をそろえる");

// 発光（目・コア・排気）の明るさ
constexpr float kGlowOff = 0.05f;  // 停止中
constexpr float kGlowRoar = 2.0f;  // のけぞったとき
constexpr float kGlowLand = 2.6f;  // 着地の瞬間

// テロップのフェード（秒）
constexpr float kTextFadeIn = 0.25f;
constexpr float kTextFadeOut = 0.5f;

// 衝撃の輪（着地から広がる）
constexpr float kRingDuration = 0.5f;
constexpr float kRingRadius = 12.0f;

// ボスの色
constexpr Math::Vector4 kColorDark = {0.12f, 0.13f, 0.16f, 1.0f};  // 起動前
constexpr Math::Vector4 kColorNormal = {1.0f, 1.0f, 1.0f, 1.0f};   // 通常（Boss の初期色）
constexpr Math::Vector4 kColorGlow = {1.0f, 0.85f, 0.3f, 1.0f};    // 発光
constexpr Math::Vector4 kColorRing = {1.0f, 0.8f, 0.25f, 1.0f};    // 衝撃の輪

constexpr char kTextLayoutPath[] = "Resources/Text/BossIntro.json";
constexpr char kMissionTextName[] = "intro_mission_start";

constexpr float kPi = std::numbers::pi_v<float>;

float Clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }
float Lerp(float a, float b, float t) { return a + (b - a) * t; }
Math::Vector4 LerpColor(const Math::Vector4& a, const Math::Vector4& b, float t) {
	return {Lerp(a.x, b.x, t), Lerp(a.y, b.y, t), Lerp(a.z, b.z, t), Lerp(a.w, b.w, t)};
}
// 区間 [t0, t1] の中での進み具合（0〜1）
float Progress(float time, float t0, float t1) { return Clamp01((time - t0) / (t1 - t0)); }
float OutCubic(float t) { return 1.0f - std::pow(1.0f - t, 3.0f); }
float InQuad(float t) { return t * t; }
float InOutCubic(float t) { return t < 0.5f ? 4.0f * t * t * t : 1.0f - std::pow(-2.0f * t + 2.0f, 3.0f) * 0.5f; }

// 地面に水平な円をラインで描く
void DrawRing(const Math::Vector3& center, float radius, const Math::Vector4& color) {
	constexpr int kDivisions = 64;
	LineManager* lm = LineManager::GetInstance();
	for (int i = 0; i < kDivisions; ++i) {
		const float a0 = 2.0f * kPi * static_cast<float>(i) / kDivisions;
		const float a1 = 2.0f * kPi * static_cast<float>(i + 1) / kDivisions;
		lm->DrawLine({center.x + std::cos(a0) * radius, center.y, center.z + std::sin(a0) * radius},
		             {center.x + std::cos(a1) * radius, center.y, center.z + std::sin(a1) * radius}, color);
	}
}
} // namespace

// =============================================================================
//  初期化・開始
// =============================================================================
void BossIntro::Initialize(UniversalCamera* camera, Boss* boss) {
	camera_ = camera;
	boss_ = boss;
	playing_ = false;
	time_ = 0.0f;
	TextManager::GetInstance()->LoadTextLayout(kTextLayoutPath);
	RefreshTextRef();
	UpdateText(); // 再生前はテロップを隠しておく
}

void BossIntro::Start(const Math::Vector3& frontPosition) {
	playing_ = true;
	time_ = 0.0f;
	returned_ = false;
	landed_ = false;
	modelReleased_ = !boss_->HasModel();

	// ボスの正面＝自機のいる方向
	const Math::Vector3& center = boss_->GetCenter();
	frontAngle_ = std::atan2(frontPosition.z - center.z, frontPosition.x - center.x);
	startAngle_ = frontAngle_ - params_.turns * 2.0f * kPi;
	fromTitle_ = false;
	darkColor_ = kColorDark;
	glowOff_ = kGlowOff;

	// 戻った先がボスにロックオンした視点になるように、先にロックオンしておく（手動の間は効かない）
	camera_->LockOn("boss", 0.0f);

	UpdateCamera();
	UpdateBoss();
	UpdateText();
}

void BossIntro::StartFromTitle(const Math::Vector3& frontPosition, const Math::Vector3& eye, const Math::Vector3& lookAt, float fovDeg,
                               const Math::Vector4& fromColor, float fromGlow) {
	Start(frontPosition);
	fromTitle_ = true;
	fromEye_ = eye;
	fromLookAt_ = lookAt;
	fromFovDeg_ = fovDeg;
	darkColor_ = fromColor;
	glowOff_ = fromGlow;

	// 今のカメラの角度から正面まで、同じ向き（角度が増える向き）に 1〜2 回転して降りる
	const Math::Vector3& center = boss_->GetCenter();
	const float nowAngle = std::atan2(eye.z - center.z, eye.x - center.x);
	float rest = std::fmod(frontAngle_ - nowAngle, 2.0f * kPi);
	if (rest < 0.0f) {
		rest += 2.0f * kPi;
	}
	startAngle_ = frontAngle_ - (2.0f * kPi + rest);

	UpdateCamera();
	UpdateBoss();
}

// =============================================================================
//  更新
// =============================================================================
void BossIntro::Update(float deltaTime) {
	if (TextManager::GetInstance()->GetLayoutRevision() != textRevision_) {
		RefreshTextRef();
		UpdateText(); // 読み込み直したテキストは JSON の色で出るので、再生前なら隠し直す
	}
	if (!playing_) {
		return;
	}
	time_ += deltaTime;

	// 決定入力でスキップ（C5 に入ったあとは受け付けない）
	if (!returned_ && time_ >= params_.skipInputDelay && TriggerSkipInput()) {
		Skip();
	}

	// 機体モデルは叩きつけが終わるまで動かし、終わったら Idle に戻す（C5 でカメラが戻り始めても続ける）
	if (!modelReleased_) {
		if (time_ >= kSlamEnd) {
			ReleaseBossModel(0.3f);
		} else if (returned_) {
			UpdateBossModel();
		}
	}

	if (!returned_) {
		if (time_ >= kC4End) {
			EnterReturn();
		} else {
			UpdateCamera();
			UpdateBoss();
			// 着地の瞬間にカメラを揺らす
			if (!landed_ && time_ >= kLand) {
				camera_->Shake(params_.shake);
				landed_ = true;
			}
		}
	}

	UpdateShockRing();
	UpdateText();

	if (time_ >= kTextEnd) {
		playing_ = false;
		UpdateText();
	}
}

void BossIntro::Skip() {
	if (!playing_ || returned_) {
		return;
	}
	time_ = (std::max)(time_, kC4End);
	landed_ = true;
	ReleaseBossModel(0.2f);
	EnterReturn();
}

void BossIntro::ReleaseBossModel(float blendTime) {
	if (modelReleased_) {
		return;
	}
	modelReleased_ = true;
	boss_->ClearModelOverride(blendTime);
	boss_->SetModelGlow(1.0f);
	boss_->SetColor(kColorNormal);
}

void BossIntro::EnterReturn() {
	returned_ = true;
	// ボスを通常の姿に戻す（機体モデルの叩きつけは ReleaseBossModel まで続ける）
	boss_->SetHeight(0.0f);
	boss_->SetFacingAngle(frontAngle_);
	if (modelReleased_) {
		boss_->SetColor(kColorNormal);
	}
	// 今のカメラ位置から、追従（Behind・ボスにロックオン）へなめらかに戻す
	camera_->ReleaseManual(params_.returnTime, Easing::Type::InOutCubic);
}

// ---- カメラ（C1〜C4）----
void BossIntro::UpdateCamera() {
	const float endAngle = frontAngle_;
	const float startAngle = startAngle_;

	float angle = endAngle;
	float radius = params_.endRadius;
	float height = params_.endHeight;
	if (time_ < kC1End) {
		// C1：真上で止まる
		angle = startAngle;
		radius = params_.startRadius;
		height = params_.topHeight;
	} else if (time_ < kC2End) {
		// C2：回りながら降りる（動き出しと止まり際をゆっくり）
		const float s = InOutCubic(Progress(time_, kC1End, kC2End));
		angle = Lerp(startAngle, endAngle, s);
		radius = Lerp(params_.startRadius, params_.endRadius, s);
		height = Lerp(params_.topHeight, params_.endHeight, s);
	}

	const Math::Vector3& center = boss_->GetCenter();
	UniversalCamera::View view;
	view.eye = {center.x + std::cos(angle) * radius, center.y + height, center.z + std::sin(angle) * radius};
	view.lookAt = {center.x, center.y + params_.lookHeight, center.z};
	view.fovDeg = params_.fovDeg;
	if (fromTitle_ && time_ < kC1End) {
		// タイトルから：今のカメラから真上へ上がる（C1 の代わり）
		const float s = InOutCubic(Progress(time_, 0.0f, kC1End));
		view.eye = {Lerp(fromEye_.x, view.eye.x, s), Lerp(fromEye_.y, view.eye.y, s), Lerp(fromEye_.z, view.eye.z, s)};
		view.lookAt = {Lerp(fromLookAt_.x, view.lookAt.x, s), Lerp(fromLookAt_.y, view.lookAt.y, s), Lerp(fromLookAt_.z, view.lookAt.z, s)};
		view.fovDeg = Lerp(fromFovDeg_, view.fovDeg, s);
	}
	camera_->SetManualView(view);
}

// ---- ボス（C1〜C4）----
void BossIntro::UpdateBoss() {
	boss_->SetFacingAngle(frontAngle_);
	if (boss_->HasModel()) {
		UpdateBossModel();
	} else {
		UpdateBossBlock();
	}
}

// 機体モデル：アニメーションで動かす（高さは動かさない）
void BossIntro::UpdateBossModel() {
	boss_->SetHeight(0.0f);
	boss_->SetFacingAngle(frontAngle_);

	Math::Vector4 color = kColorNormal;
	float glow = 1.0f;

	if (time_ < kC2End) {
		// C1〜C2：うなだれた姿勢（Recovery の最初の姿勢）で止まっている。C2 の終わりに顔を上げて Idle へ
		if (time_ < kWakeStart) {
			boss_->SetModelOverride("Recovery", 0.0f, true, 0.0f);
		} else {
			boss_->SetModelOverride("Idle", kWakeBlend, true, 1.0f);
		}
		// 色が点いていき、目・コア・排気がちらつきながら灯る
		const float s = Progress(time_, kC1End, kC2End);
		const float flicker = (s > 0.2f && s < 0.7f) ? 0.75f + 0.25f * std::sin(time_ * 47.0f) : 1.0f;
		color = LerpColor(darkColor_, kColorNormal, Clamp01(s * s * (3.0f - 2.0f * s) * flicker));
		glow = Lerp(glowOff_, 1.0f, Clamp01((s - 0.2f) / 0.6f) * flicker);
	} else if (time_ < kC3End) {
		// C3：起動しきって、こちらを見ている
		boss_->SetModelOverride("Idle", kWakeBlend, true, 1.0f);
	} else if (time_ < kRoarEnd) {
		// C4：浮き上がってのけぞる（Bomb_Telegraph の 2.5 秒の動きを速回し）。光が強まる
		const float roarDuration = kRoarEnd - kC3End;
		boss_->SetModelOverride("Bomb_Telegraph", 0.15f, false, 2.5f / roarDuration);
		const float u = Progress(time_, kC3End, kRoarEnd);
		glow = Lerp(1.0f, kGlowRoar, u);
		color = LerpColor(kColorNormal, kColorGlow, 0.5f * u);
	} else {
		// C4：叩きつけ（Bomb_Attack。0.15 秒で着地）。着地で光が最大、そのあと収まる
		boss_->SetModelOverride("Bomb_Attack", 0.05f, false, 1.0f);
		if (time_ < kLand) {
			const float u = Progress(time_, kRoarEnd, kLand);
			glow = Lerp(kGlowRoar, kGlowLand, u);
			color = LerpColor(kColorNormal, kColorGlow, 0.5f + 0.5f * u);
		} else {
			const float u = Progress(time_, kLand, kSlamEnd);
			glow = Lerp(kGlowLand, 1.0f, OutCubic(u));
			color = LerpColor(kColorGlow, kColorNormal, OutCubic(u));
		}
	}

	boss_->SetModelGlow(glow);
	boss_->SetColor(color);
}

// block：高さで 沈む → 跳ねる → 着地 を作る
void BossIntro::UpdateBossBlock() {
	float height = 0.0f;
	Math::Vector4 color = kColorNormal;

	if (time_ < kC1End) {
		// C1：起動前。わずかに上下するだけ
		height = 0.05f * std::sin(time_ * 2.0f);
		color = darkColor_;
	} else if (time_ < kC2End) {
		// C2：色が点いていく。途中はちらつかせる（起動している感じ）
		const float s = Progress(time_, kC1End, kC2End);
		const float flicker = (s > 0.2f && s < 0.7f) ? 0.75f + 0.25f * std::sin(time_ * 47.0f) : 1.0f;
		color = LerpColor(darkColor_, kColorNormal, Clamp01(s * s * (3.0f - 2.0f * s) * flicker));
		height = 0.05f * std::sin(time_ * 2.0f) * (1.0f - s);
	} else if (time_ < kC3End) {
		// C3：完全に起動。動かない
	} else if (time_ < kSinkEnd) {
		// C4：沈んで溜める（光が強まっていく）
		const float u = Progress(time_, kC3End, kSinkEnd);
		height = -params_.sinkDepth * OutCubic(u);
		color = LerpColor(kColorNormal, kColorGlow, 0.4f * u);
	} else if (time_ < kJumpTop) {
		// C4：跳ねる
		const float u = Progress(time_, kSinkEnd, kJumpTop);
		height = Lerp(-params_.sinkDepth, params_.jumpHeight, OutCubic(u));
		color = LerpColor(kColorNormal, kColorGlow, 0.4f + 0.3f * u);
	} else if (time_ < kLand) {
		// C4：落ちる（着地で光が最大）
		const float u = Progress(time_, kJumpTop, kLand);
		height = Lerp(params_.jumpHeight, 0.0f, InQuad(u));
		color = LerpColor(kColorNormal, kColorGlow, 0.7f + 0.3f * u);
	} else {
		// C4：着地後、光が収まる
		const float u = Progress(time_, kLand, kC4End);
		color = LerpColor(kColorGlow, kColorNormal, u);
	}

	boss_->SetHeight(height);
	boss_->SetColor(color);
}

// ---- 衝撃の輪（着地から広がって消える）----
void BossIntro::UpdateShockRing() {
	if (time_ < kLand || time_ > kLand + kRingDuration) {
		return;
	}
	const float u = Progress(time_, kLand, kLand + kRingDuration);
	Math::Vector3 center = boss_->GetCenter();
	center.y += 0.05f; // 地面に埋もれないよう少し浮かせる
	Math::Vector4 color = kColorRing;
	color.w = 1.0f - u;
	DrawRing(center, Lerp(0.5f, kRingRadius, OutCubic(u)), color);
	DrawRing(center, Lerp(0.3f, kRingRadius * 0.6f, OutCubic(u)), color);
}

// ---- テロップ「MISSION START」（C5 で出て、操作開始のあと消える）----
void BossIntro::UpdateText() {
	if (!missionText_) {
		return;
	}
	float alpha = 0.0f;
	float scale = 1.0f;
	if (playing_ && time_ >= kC4End) {
		const float in = Progress(time_, kC4End, kC4End + kTextFadeIn);
		const float out = 1.0f - Progress(time_, kTextEnd - kTextFadeOut, kTextEnd);
		alpha = OutCubic(in) * out;
		scale = 1.0f + (1.0f - OutCubic(in)) * 0.3f; // 少し大きい所から縮んで出る
	}
	Math::Vector4 color = missionColor_;
	color.w = missionColor_.w * alpha;
	missionText_->SetColor(color);
	missionText_->SetScale(scale);
}

void BossIntro::RefreshTextRef() {
	TextManager* tm = TextManager::GetInstance();
	missionText_ = tm->GetTextByName(kMissionTextName);
	if (missionText_) {
		missionColor_ = missionText_->GetColor();
	}
	textRevision_ = tm->GetLayoutRevision();
}

bool BossIntro::TriggerSkipInput() {
	Input* in = Input::GetInstance();
	bool decide = in->TriggerKey(DIK_RETURN) || in->TriggerKey(DIK_NUMPADENTER) || in->TriggerKey(DIK_SPACE);
	XINPUT_STATE cur{}, prev{};
	if (in->GetJoystickState(0, cur) && in->GetJoystickStatePrevious(0, prev)) {
		auto trigger = [&](WORD mask) { return (cur.Gamepad.wButtons & mask) && !(prev.Gamepad.wButtons & mask); };
		if (trigger(XINPUT_GAMEPAD_A) || trigger(XINPUT_GAMEPAD_START)) {
			decide = true;
		}
	}
	return decide;
}

// =============================================================================
//  状態の取得
// =============================================================================
bool BossIntro::IsControlLocked() const { return playing_ && time_ < kC5End; }

bool BossIntro::IsHudVisible() const { return !playing_ || time_ >= kC4End; }

int BossIntro::GetCutNumber() const {
	if (!playing_) return 0;
	if (time_ < kC1End) return 1;
	if (time_ < kC2End) return 2;
	if (time_ < kC3End) return 3;
	if (time_ < kC4End) return 4;
	if (time_ < kC5End) return 5;
	return 6;
}

// =============================================================================
//  ImGui
// =============================================================================
void BossIntro::DrawImGui() {
#ifdef USE_IMGUI
	ImGui::Text("状態 : %s  C%d  %.2f s", playing_ ? "再生中" : "停止", GetCutNumber(), time_);
	ImGui::DragFloat("真上の高さ (C1)", &params_.topHeight, 0.1f, 1.0f, 100.0f);
	ImGui::DragFloat("真上の水平距離 (C1)", &params_.startRadius, 0.01f, 0.05f, 10.0f);
	ImGui::DragFloat("正面の距離 (C3)", &params_.endRadius, 0.05f, 1.0f, 50.0f);
	ImGui::DragFloat("正面の高さ (C3)", &params_.endHeight, 0.05f, 0.0f, 20.0f);
	ImGui::DragFloat("注視点の高さ", &params_.lookHeight, 0.05f, 0.0f, 10.0f);
	ImGui::DragFloat("回転数 (C2)", &params_.turns, 0.05f, 0.0f, 5.0f);
	ImGui::DragFloat("画角", &params_.fovDeg, 0.5f, 10.0f, 120.0f);
	ImGui::DragFloat("沈む深さ (C4)", &params_.sinkDepth, 0.01f, 0.0f, 3.0f);
	ImGui::DragFloat("跳ねる高さ (C4)", &params_.jumpHeight, 0.05f, 0.0f, 10.0f);
	ImGui::SliderFloat("着地の揺れ (C4)", &params_.shake, 0.0f, 1.0f);
	ImGui::DragFloat("戻る時間 (C5)", &params_.returnTime, 0.01f, 0.0f, 3.0f);
	ImGui::DragFloat("スキップ受付まで", &params_.skipInputDelay, 0.01f, 0.0f, 3.0f);
#endif
}
