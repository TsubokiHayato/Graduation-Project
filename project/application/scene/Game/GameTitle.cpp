#include "GameTitle.h"
#include "../../Boss/Boss.h"
#include "../../Player/MeleeFeature.h"
#include "Input.h"
#include "TextManager.h"
#include "TextObject.h"
#include <Windows.h> // PostQuitMessage（終了）
#include <algorithm>
#include <cmath>
#include <numbers>
#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

using namespace TuboEngine;

namespace {
constexpr float kPi = std::numbers::pi_v<float>;
constexpr float kDegToRad = kPi / 180.0f;

// Game.json の名前（TextId の並び）
constexpr const char* kTextNames[] = {
    "title_logo", "title_sub", "title_press", "title_alloc_hint", "title_key1", "title_key2", "title_key3", "title_key4", "title_exit",
};

constexpr float kKeyDimAlpha = 0.55f;   // 押していないキー表示の濃さ
constexpr float kKeyHeldScale = 1.12f;  // 押しているキー表示の大きさ
constexpr float kExitIdleAlpha = 0.6f;  // 「ESC 長押しで終了」の普段の濃さ
constexpr Math::Vector4 kExitColor = {1.0f, 0.3f, 0.25f, 1.0f}; // 長押し中に近づく色

float Clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }
float Lerp(float a, float b, float t) { return a + (b - a) * t; }
float Smooth(float t) {
	t = Clamp01(t);
	return t * t * (3.0f - 2.0f * t);
}
} // namespace

// =============================================================================
//  初期化・開始・終了
// =============================================================================
void GameTitle::Initialize(UniversalCamera* camera, Boss* boss) {
	camera_ = camera;
	boss_ = boss;
	phase_ = Phase::Off;
	RefreshTextRefs();
	HideTexts();
}

void GameTitle::Enter(const Math::Vector3& frontPosition) {
	phase_ = Phase::Idle;
	time_ = 0.0f;
	phaseTime_ = 0.0f;
	exitHold_ = 0.0f;
	ringAlpha_ = 0.0f;

	const Math::Vector3& center = boss_->GetCenter();
	frontAngle_ = std::atan2(frontPosition.z - center.z, frontPosition.x - center.x);
	orbitAngle_ = frontAngle_ + params_.orbitStartDeg * kDegToRad;

	UpdateBoss();
	UpdateCamera(0.0f);
	UpdateText(0);
}

void GameTitle::Finish() {
	phase_ = Phase::Off;
	ringAlpha_ = 0.0f;
	HideTexts();
}

// =============================================================================
//  更新
// =============================================================================
void GameTitle::Update(float deltaTime, uint32_t heldPartMask) {
	if (TextManager::GetInstance()->GetLayoutRevision() != textRevision_) {
		RefreshTextRefs();
	}
	if (phase_ == Phase::Off) {
		HideTexts();
		return;
	}
	time_ += deltaTime;
	phaseTime_ += deltaTime;

	if (phase_ == Phase::Idle) {
		if (time_ >= params_.inputDelay && TriggerDecideInput()) {
			phase_ = Phase::Decided;
			phaseTime_ = 0.0f;
			exitHold_ = 0.0f;
		} else {
			UpdateExit(deltaTime);
		}
	}

	UpdateBoss();
	UpdateCamera(deltaTime);
	UpdateText(heldPartMask);
}

// ---- カメラ：ボスの周りをゆっくり回る。決定したら回るのがゆっくり止まる ----
void GameTitle::UpdateCamera(float deltaTime) {
	float speed = params_.orbitSpeedDeg * kDegToRad;
	if (phase_ == Phase::Decided) {
		speed *= 1.0f - Clamp01(phaseTime_ / (std::max)(params_.decideTime, 0.001f));
	}
	orbitAngle_ += speed * deltaTime;

	const Math::Vector3& center = boss_->GetCenter();
	view_.eye = {center.x + std::cos(orbitAngle_) * params_.orbitRadius,
	             center.y + params_.orbitHeight + params_.bobHeight * std::sin(time_ * params_.bobSpeed),
	             center.z + std::sin(orbitAngle_) * params_.orbitRadius};
	// 注視点を画面の左へずらす（ボスが右に寄る）。画面の右 ＝ 上 × 前（左手座標）
	const Math::Vector3 target = {center.x, center.y + params_.lookHeight, center.z};
	float fx = target.x - view_.eye.x;
	float fz = target.z - view_.eye.z;
	const float len = std::sqrt(fx * fx + fz * fz);
	if (len > 0.0001f) {
		fx /= len;
		fz /= len;
	}
	const float rightX = fz;
	const float rightZ = -fx;
	view_.lookAt = {target.x - rightX * params_.lookShift, target.y, target.z - rightZ * params_.lookShift};
	view_.fovDeg = params_.fovDeg;
	camera_->SetManualView(view_);
}

// ---- ボス：うなだれて停止（イントロの C1 と同じ姿勢）。目・コアだけが寝息のように明滅 ----
void GameTitle::UpdateBoss() {
	boss_->SetFacingAngle(frontAngle_);
	const float breath = 0.5f + 0.5f * std::sin(time_ * params_.breathSpeed);
	bossGlow_ = Lerp(params_.glowMin, params_.glowMax, breath);
	if (boss_->HasModel()) {
		boss_->SetHeight(0.0f);
		boss_->SetModelOverride("Recovery", 0.0f, true, 0.0f);
		boss_->SetModelGlow(bossGlow_);
	} else {
		boss_->SetHeight(0.05f * std::sin(time_ * 1.3f));
	}
	boss_->SetColor(params_.bossColor);
}

// ---- 文字と配分リングの濃さ ----
void GameTitle::UpdateText(uint32_t heldPartMask) {
	float logo = Smooth((time_ - params_.logoDelay) / params_.logoTime);
	float press = Smooth((time_ - params_.pressDelay) / 0.5f);
	float ring = Smooth((time_ - params_.ringDelay) / params_.ringFadeIn);
	float pressBlink = 0.55f + 0.45f * std::sin(time_ * params_.pressBlinkSpeed);
	bool pressWhite = false;

	if (phase_ == Phase::Decided) {
		// 「PRESS」が白く速く点滅 → ロゴ・案内・リングが消える
		const float out = 1.0f - Smooth((phaseTime_ - params_.flashTime * 0.5f) / params_.uiFadeOut);
		logo *= out;
		press *= out;
		ring *= 1.0f - Smooth(phaseTime_ / params_.ringFadeOut);
		if (phaseTime_ < params_.flashTime) {
			pressBlink = (static_cast<int>(phaseTime_ * 20.0f) % 2 == 0) ? 1.0f : 0.3f;
			pressWhite = true;
		} else {
			pressBlink = 1.0f;
		}
	}
	ringAlpha_ = ring;

	auto apply = [&](TextId id, float alpha, Math::Vector2 offset = {0.0f, 0.0f}, float scale = 1.0f, const Math::Vector4* colorOverride = nullptr) {
		TextRef& ref = texts_[id];
		if (!ref.object) {
			return;
		}
		Math::Vector4 c = colorOverride ? *colorOverride : ref.color;
		c.w = ref.color.w * Clamp01(alpha);
		ref.object->SetColor(c);
		ref.object->SetPosition({ref.position.x + offset.x, ref.position.y + offset.y});
		ref.object->SetScale(ref.scale * scale);
	};

	// ロゴは少し上から寄ってくる
	const float slide = -(1.0f - logo) * params_.logoSlide;
	apply(kLogo, logo, {0.0f, slide});
	apply(kSub, logo, {0.0f, slide * 0.6f});

	const Math::Vector4 white = {1.0f, 1.0f, 1.0f, 1.0f};
	apply(kPress, press * pressBlink, {0.0f, 0.0f}, 1.0f, pressWhite ? &white : nullptr);

	// 配分の案内（リングと一緒に出す）。押しているキーを明るく・少し大きく
	apply(kAllocHint, ring * press);
	for (int i = 0; i < 4; ++i) {
		const bool held = (heldPartMask & (1u << i)) != 0;
		// 近距離攻撃を止めている間は「2 近距離」を出さない（MeleeFeature.h）
		const float shown = (i == 1 && !kMeleeEnabled) ? 0.0f : 1.0f;
		apply(static_cast<TextId>(kKey1 + i), shown * ring * press * (held ? 1.0f : kKeyDimAlpha), {0.0f, 0.0f}, held ? kKeyHeldScale : 1.0f);
	}

	// 終了の案内：長押し中は濃く、赤に近づく
	const float hold = Clamp01(exitHold_ / (std::max)(params_.exitHoldTime, 0.001f));
	if (texts_[kExit].object) {
		const Math::Vector4& base = texts_[kExit].color;
		Math::Vector4 c = {Lerp(base.x, kExitColor.x, hold), Lerp(base.y, kExitColor.y, hold), Lerp(base.z, kExitColor.z, hold), base.w};
		apply(kExit, press * Lerp(kExitIdleAlpha, 1.0f, hold), {0.0f, 0.0f}, 1.0f, &c);
	}
}

// ---- 終了：ESC / BACK の長押し ----
void GameTitle::UpdateExit(float deltaTime) {
	if (!PushExitInput()) {
		exitHold_ = 0.0f;
		return;
	}
	exitHold_ += deltaTime;
	if (exitHold_ >= params_.exitHoldTime) {
		exitHold_ = 0.0f;
		PostQuitMessage(0); // アプリ終了（WM_QUIT）
	}
}

// =============================================================================
//  テキスト
// =============================================================================
void GameTitle::RefreshTextRefs() {
	TextManager* tm = TextManager::GetInstance();
	for (int i = 0; i < kTextCount; ++i) {
		TextRef& ref = texts_[i];
		ref.object = tm->GetTextByName(kTextNames[i]);
		if (ref.object) {
			ref.color = ref.object->GetColor();
			ref.position = ref.object->GetPosition();
			ref.scale = ref.object->GetScale();
		}
	}
	textRevision_ = tm->GetLayoutRevision();
}

void GameTitle::HideTexts() {
	for (TextRef& ref : texts_) {
		if (ref.object) {
			Math::Vector4 c = ref.color;
			c.w = 0.0f;
			ref.object->SetColor(c);
		}
	}
}

// =============================================================================
//  入力
// =============================================================================
bool GameTitle::TriggerDecideInput() {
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

bool GameTitle::PushExitInput() {
	Input* in = Input::GetInstance();
	if (in->PushKey(DIK_ESCAPE)) {
		return true;
	}
	XINPUT_STATE cur{};
	return in->GetJoystickState(0, cur) && (cur.Gamepad.wButtons & XINPUT_GAMEPAD_BACK);
}

// =============================================================================
//  ImGui
// =============================================================================
void GameTitle::DrawImGui() {
#ifdef USE_IMGUI
	const char* phaseName = phase_ == Phase::Off ? "なし" : (phase_ == Phase::Idle ? "待機" : "決定");
	ImGui::Text("状態 : %s  %.2f s", phaseName, time_);
	if (ImGui::TreeNode("カメラ（周回）")) {
		ImGui::DragFloat("半径", &params_.orbitRadius, 0.1f, 1.0f, 100.0f);
		ImGui::DragFloat("高さ", &params_.orbitHeight, 0.05f, 0.0f, 50.0f);
		ImGui::DragFloat("回る速さ (°/秒)", &params_.orbitSpeedDeg, 0.1f, -90.0f, 90.0f);
		ImGui::DragFloat("最初の角度 (正面から °)", &params_.orbitStartDeg, 1.0f, -180.0f, 180.0f);
		ImGui::DragFloat("高さのゆれ", &params_.bobHeight, 0.01f, 0.0f, 5.0f);
		ImGui::DragFloat("注視点の高さ", &params_.lookHeight, 0.05f, 0.0f, 20.0f);
		ImGui::DragFloat("注視点を左へ (ボスを右へ)", &params_.lookShift, 0.05f, -20.0f, 20.0f);
		ImGui::DragFloat("画角", &params_.fovDeg, 0.5f, 10.0f, 120.0f);
		ImGui::TreePop();
	}
	if (ImGui::TreeNode("ボス（停止中）")) {
		ImGui::ColorEdit4("色", &params_.bossColor.x);
		ImGui::DragFloat("光 (暗い)", &params_.glowMin, 0.01f, 0.0f, 3.0f);
		ImGui::DragFloat("光 (明るい)", &params_.glowMax, 0.01f, 0.0f, 3.0f);
		ImGui::DragFloat("寝息の速さ", &params_.breathSpeed, 0.05f, 0.0f, 20.0f);
		ImGui::TreePop();
	}
	if (ImGui::TreeNode("文字・リング")) {
		ImGui::DragFloat("ロゴが出始める (s)", &params_.logoDelay, 0.01f, 0.0f, 10.0f);
		ImGui::DragFloat("ロゴが出きるまで (s)", &params_.logoTime, 0.01f, 0.01f, 10.0f);
		ImGui::DragFloat("ロゴが寄る距離 (px)", &params_.logoSlide, 0.5f, 0.0f, 200.0f);
		ImGui::DragFloat("リングが出始める (s)", &params_.ringDelay, 0.01f, 0.0f, 10.0f);
		ImGui::DragFloat("リングのフェードイン (s)", &params_.ringFadeIn, 0.01f, 0.01f, 10.0f);
		ImGui::DragFloat("PRESS が出始める (s)", &params_.pressDelay, 0.01f, 0.0f, 10.0f);
		ImGui::DragFloat("PRESS の明滅の速さ", &params_.pressBlinkSpeed, 0.05f, 0.0f, 20.0f);
		ImGui::DragFloat2("リングの中心 (px)", &params_.ringCenter.x, 1.0f, 0.0f, 1920.0f);
		ImGui::DragFloat("リングの大きさ", &params_.ringScale, 0.01f, 0.1f, 2.0f);
		ImGui::TextDisabled("文字の位置・色・大きさは TextManager（Resources/Text/Game.json の title_*）");
		ImGui::TreePop();
	}
	if (ImGui::TreeNode("決定・終了")) {
		ImGui::DragFloat("開始を受け付けるまで (s)", &params_.inputDelay, 0.01f, 0.0f, 10.0f);
		ImGui::DragFloat("決定 → 真上へ (s)", &params_.decideTime, 0.01f, 0.0f, 5.0f);
		ImGui::DragFloat("PRESS の点滅 (s)", &params_.flashTime, 0.01f, 0.0f, 2.0f);
		ImGui::DragFloat("文字が消える (s)", &params_.uiFadeOut, 0.01f, 0.01f, 5.0f);
		ImGui::DragFloat("リングが消える (s)", &params_.ringFadeOut, 0.01f, 0.01f, 5.0f);
		ImGui::DragFloat("終了の長押し (s)", &params_.exitHoldTime, 0.01f, 0.1f, 5.0f);
		ImGui::TreePop();
	}
	int found = 0;
	for (const TextRef& ref : texts_) {
		found += ref.object ? 1 : 0;
	}
	if (found < kTextCount) {
		ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.3f, 1.0f), "Game.json に title_* の文字が %d / %d しかありません", found, kTextCount);
	}
#endif
}
