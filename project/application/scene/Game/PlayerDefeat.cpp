#include "PlayerDefeat.h"
#include "Boss/Fx/BossFxRenderer.h"
#include "GameTime.h"
#include "Sprite.h"
#include "TextManager.h"
#include "TextObject.h"
#include "WinApp.h"
#include <algorithm>
#include <cmath>
#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

using namespace TuboEngine;

namespace {
constexpr float kPi = 3.14159265f;
constexpr const char* kTitleName = "defeat_title";
constexpr const char* kSubName = "defeat_sub";
constexpr const char* kScreenTexture = "white.png";

float Clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }
float EaseOutCubic(float t) {
	t = Clamp01(t);
	const float u = 1.0f - t;
	return 1.0f - u * u * u;
}
// 倒れて地面で 2 回小さく跳ねる
float EaseOutBounce(float t) {
	t = Clamp01(t);
	constexpr float n = 7.5625f;
	constexpr float d = 2.75f;
	if (t < 1.0f / d) {
		return n * t * t;
	}
	if (t < 2.0f / d) {
		t -= 1.5f / d;
		return n * t * t + 0.75f;
	}
	if (t < 2.5f / d) {
		t -= 2.25f / d;
		return n * t * t + 0.9375f;
	}
	t -= 2.625f / d;
	return n * t * t + 0.984375f;
}
Math::Vector4 Lerp(const Math::Vector4& a, const Math::Vector4& b, float t) {
	return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t};
}
} // namespace

PlayerDefeat::PlayerDefeat() = default;
PlayerDefeat::~PlayerDefeat() = default;

// =============================================================================
//  初期化・開始・終了
// =============================================================================
void PlayerDefeat::Initialize(Camera* camera) {
	fx_ = std::make_unique<BossFxRenderer>();
	fx_->Initialize(camera);

	WinApp* winApp = WinApp::GetInstance();
	const Math::Vector2 screen = {static_cast<float>(winApp->GetClientWidth()), static_cast<float>(winApp->GetClientHeight())};
	auto makeScreen = [&](const Math::Vector4& color) {
		auto sprite = std::make_unique<Sprite>();
		sprite->Initialize(kScreenTexture);
		sprite->SetGetIsAdjustTextureSize(false);
		sprite->SetAnchorPoint({0.0f, 0.0f});
		sprite->SetPosition({0.0f, 0.0f});
		sprite->SetSize(screen);
		sprite->SetColor(color);
		return sprite;
	};
	redSprite_ = makeScreen({1.0f, 0.1f, 0.05f, 0.0f});
	darkSprite_ = makeScreen({0.0f, 0.0f, 0.0f, 0.0f});

	textRefsLoaded_ = false;
	Reset();
}

void PlayerDefeat::Start(const Math::Vector3& footPosition) {
	active_ = true;
	time_ = 0.0f;
	fxTime_ = 0.0f;
	foot_ = footPosition;
	Time::SetTimeScale(params_.hitStopScale);
}

void PlayerDefeat::Reset() {
	if (active_) {
		Time::SetTimeScale(1.0f);
	}
	active_ = false;
	time_ = 0.0f;
	fxTime_ = 0.0f;
	UpdateTexts();
}

// =============================================================================
//  更新
// =============================================================================
void PlayerDefeat::Update(float unscaledDeltaTime, float deltaTime) {
	if (!textRefsLoaded_ || TextManager::GetInstance()->GetLayoutRevision() != textRevision_) {
		RefreshTextRefs();
	}
	if (active_) {
		time_ += unscaledDeltaTime;
		fxTime_ += deltaTime;

		// ---- 時間の速さ：一瞬止まる → スローからだんだん元へ ----
		float scale = 1.0f;
		if (time_ < params_.hitStopTime) {
			scale = params_.hitStopScale;
		} else if (params_.slowTime > 0.0f) {
			const float t = Clamp01((time_ - params_.hitStopTime) / params_.slowTime);
			scale = params_.slowScale + (1.0f - params_.slowScale) * t * t;
		}
		Time::SetTimeScale(scale);

		// ---- 画面の赤い光・暗くなる ----
		const float red = params_.redFlashTime > 0.0f ? params_.redFlashAlpha * (1.0f - Clamp01(time_ / params_.redFlashTime)) : 0.0f;
		const float dark = params_.darkenTime > 0.0f ? params_.darkenAlpha * EaseOutCubic((time_ - params_.darkenDelay) / params_.darkenTime) : 0.0f;
		redSprite_->SetColor({1.0f, 0.1f, 0.05f, red});
		darkSprite_->SetColor({0.0f, 0.0f, 0.0f, (std::max)(dark, 0.0f)});
	}
	redSprite_->Update();
	darkSprite_->Update();
	UpdateTexts();
}

// =============================================================================
//  機体に入れる値
// =============================================================================
float PlayerDefeat::GetFallPitch() const {
	if (!active_ || params_.fallTime <= 0.0f) {
		return 0.0f;
	}
	const float t = (time_ - params_.fallDelay) / params_.fallTime;
	// 倒れる前は、少しよろける（後ろへ反る）
	if (t < 0.0f) {
		const float stagger = Clamp01(time_ / (std::max)(params_.fallDelay, 0.001f));
		return -0.12f * std::sin(stagger * kPi);
	}
	return params_.fallPitchDeg * (kPi / 180.0f) * EaseOutBounce(t);
}

float PlayerDefeat::GetSink() const {
	if (!active_ || params_.fallTime <= 0.0f) {
		return 0.0f;
	}
	return params_.sinkDepth * EaseOutCubic((time_ - params_.fallDelay) / params_.fallTime);
}

float PlayerDefeat::GetGlowScale() const {
	if (!active_) {
		return 1.0f;
	}
	if (time_ >= params_.glowOffTime) {
		return 0.0f;
	}
	// ちらつきながら消えていく（電源が落ちる感じ）
	const float fade = 1.0f - Clamp01(time_ / (std::max)(params_.glowOffTime, 0.001f));
	const float flicker = std::sin(time_ * 47.0f) * std::sin(time_ * 23.0f) > -0.1f ? 1.0f : 0.15f;
	return fade * flicker * 1.6f; // 最初は一瞬強く光る
}

Math::Vector4 PlayerDefeat::GetTint() const {
	if (!active_ || params_.fallTime <= 0.0f) {
		return {1.0f, 1.0f, 1.0f, 1.0f};
	}
	const float t = EaseOutCubic((time_ - params_.fallDelay * 0.5f) / params_.fallTime);
	return Lerp({1.0f, 1.0f, 1.0f, 1.0f}, params_.deadTint, (std::max)(t, 0.0f));
}

// =============================================================================
//  描画
// =============================================================================
float PlayerDefeat::Hash01(int index, int salt) {
	uint32_t x = static_cast<uint32_t>(index) * 747796405u + static_cast<uint32_t>(salt) * 2891336453u + 1u;
	x ^= x >> 16;
	x *= 0x7feb352du;
	x ^= x >> 15;
	x *= 0x846ca68bu;
	x ^= x >> 16;
	return static_cast<float>(x & 0xFFFFFFu) / static_cast<float>(0xFFFFFF);
}

void PlayerDefeat::DrawEffects() {
	if (!fx_) {
		return;
	}
	fx_->Begin();
	if (active_) {
		const Math::Vector3 center = {foot_.x, foot_.y + params_.bodyHeight, foot_.z};

		// ---- 最初の大きな光 ----
		if (fxTime_ < params_.flashLife) {
			const float t = fxTime_ / params_.flashLife;
			const float radius = params_.flashRadius * (0.35f + 0.65f * EaseOutCubic(t * 2.0f));
			const float alpha = 1.0f - t;
			fx_->Orb(center, radius, BossFxRenderer::WithAlpha(BossFxRenderer::kOrange, 0.9f * alpha),
			         BossFxRenderer::WithAlpha(BossFxRenderer::kWhite, alpha), 24);
		}

		// ---- 続けて起きる小さな爆発 ----
		for (int i = 0; i < params_.popCount; ++i) {
			const float start = params_.popInterval * static_cast<float>(i + 1);
			const float age = fxTime_ - start;
			if (age < 0.0f || age > params_.popLife) {
				continue;
			}
			const float t = age / params_.popLife;
			const Math::Vector3 pos = {center.x + (Hash01(i, 1) * 2.0f - 1.0f) * params_.popSpread,
			                           center.y + (Hash01(i, 2) * 2.0f - 1.0f) * params_.popSpread * 0.7f,
			                           center.z + (Hash01(i, 3) * 2.0f - 1.0f) * params_.popSpread};
			const float radius = params_.popRadius * (0.6f + 0.6f * Hash01(i, 4)) * EaseOutCubic(t * 1.8f);
			fx_->Orb(pos, radius, BossFxRenderer::WithAlpha(BossFxRenderer::kOrange, 0.85f * (1.0f - t)),
			         BossFxRenderer::WithAlpha(BossFxRenderer::kHot, 1.0f - t));
		}

		// ---- 火花（飛び散って落ちる）----
		for (int i = 0; i < params_.sparkCount; ++i) {
			const float life = params_.sparkLife * (0.6f + 0.4f * Hash01(i, 10));
			if (fxTime_ > life) {
				continue;
			}
			const float angle = Hash01(i, 11) * 2.0f * kPi;
			const float up = 0.2f + Hash01(i, 12) * 0.9f;
			const float speed = params_.sparkSpeed * (0.5f + 0.5f * Hash01(i, 13));
			const Math::Vector3 velocity = {std::cos(angle) * speed, up * speed, std::sin(angle) * speed};
			auto at = [&](float time) {
				return Math::Vector3{center.x + velocity.x * time, center.y + velocity.y * time - 0.5f * params_.sparkGravity * time * time,
				                     center.z + velocity.z * time};
			};
			const float alpha = 1.0f - fxTime_ / life;
			fx_->Beam(at((std::max)(fxTime_ - 0.05f, 0.0f)), at(fxTime_), 0.09f, BossFxRenderer::WithAlpha(BossFxRenderer::kHot, alpha));
		}

		// ---- 倒れた後にくすぶる火（ゆらめく）----
		const float burnIn = Clamp01((time_ - params_.fallDelay - params_.fallTime * 0.5f) / 0.4f);
		if (burnIn > 0.0f) {
			for (int i = 0; i < 3; ++i) {
				const float wobble = 0.75f + 0.25f * std::sin(fxTime_ * (9.0f + i * 3.0f) + i * 2.1f);
				const Math::Vector3 pos = {foot_.x + (Hash01(i, 20) - 0.5f) * 1.2f, foot_.y + 0.4f + 0.3f * i,
				                           foot_.z + (Hash01(i, 21) - 0.5f) * 1.2f};
				fx_->Orb(pos, params_.burnRadius * wobble, BossFxRenderer::WithAlpha(BossFxRenderer::kOrange, 0.55f * burnIn),
				         BossFxRenderer::WithAlpha(BossFxRenderer::kHot, 0.6f * burnIn));
			}
		}
	}
	fx_->Draw();
}

void PlayerDefeat::DrawScreen() {
	if (!active_) {
		return;
	}
	darkSprite_->Draw();
	redSprite_->Draw();
}

// =============================================================================
//  文字
// =============================================================================
void PlayerDefeat::RefreshTextRefs() {
	TextManager* tm = TextManager::GetInstance();
	auto fetch = [tm](const char* name) {
		TextRef ref;
		ref.text = tm->GetTextByName(name);
		if (ref.text) {
			ref.baseColor = ref.text->GetColor();
			ref.baseScale = ref.text->GetScale();
		}
		return ref;
	};
	title_ = fetch(kTitleName);
	sub_ = fetch(kSubName);
	textRevision_ = tm->GetLayoutRevision();
	textRefsLoaded_ = true;
}

void PlayerDefeat::UpdateTexts() {
	auto apply = [](TextRef& ref, float alpha, float scale) {
		if (!ref.text) {
			return;
		}
		Math::Vector4 color = ref.baseColor;
		color.w = ref.baseColor.w * alpha;
		ref.text->SetColor(color);
		ref.text->SetScale(ref.baseScale * scale);
	};
	if (!active_) {
		apply(title_, 0.0f, 1.0f);
		apply(sub_, 0.0f, 1.0f);
		return;
	}
	// 「DEFEATED」：大きく出て、ドンと縮む
	const float titleT = params_.textInTime > 0.0f ? Clamp01((time_ - params_.textDelay) / params_.textInTime) : (time_ >= params_.textDelay ? 1.0f : 0.0f);
	const float titleScale = params_.textStartScale + (1.0f - params_.textStartScale) * EaseOutCubic(titleT);
	apply(title_, titleT, titleT > 0.0f ? titleScale : 1.0f);
	// 下の一言：ふわっと出る
	const float subT = params_.subInTime > 0.0f ? Clamp01((time_ - params_.subDelay) / params_.subInTime) : (time_ >= params_.subDelay ? 1.0f : 0.0f);
	apply(sub_, EaseOutCubic(subT), 1.0f);
}

// =============================================================================
//  ImGui
// =============================================================================
void PlayerDefeat::DrawImGui() {
#ifdef USE_IMGUI
	ImGui::Text("演出 : %s  (%.2f 秒)", active_ ? "再生中" : "停止", time_);
	if (ImGui::TreeNode("時間の流れ")) {
		ImGui::DragFloat("止まる時間 (s)", &params_.hitStopTime, 0.01f, 0.0f, 1.0f);
		ImGui::DragFloat("止まっている間の速さ", &params_.hitStopScale, 0.005f, 0.0f, 1.0f);
		ImGui::DragFloat("スローから戻るまで (s)", &params_.slowTime, 0.01f, 0.0f, 5.0f);
		ImGui::DragFloat("スローの速さ", &params_.slowScale, 0.01f, 0.01f, 1.0f);
		ImGui::DragFloat("リザルトへ進むまで (s)", &params_.resultDelay, 0.05f, 0.5f, 10.0f);
		ImGui::TreePop();
	}
	if (ImGui::TreeNode("機体")) {
		ImGui::DragFloat("崩れ始める (s)", &params_.fallDelay, 0.01f, 0.0f, 3.0f);
		ImGui::DragFloat("倒れきるまで (s)", &params_.fallTime, 0.01f, 0.05f, 3.0f);
		ImGui::DragFloat("倒れる角度 (°)", &params_.fallPitchDeg, 0.5f, -90.0f, 90.0f);
		ImGui::DragFloat("沈む深さ (m)", &params_.sinkDepth, 0.01f, 0.0f, 2.0f);
		ImGui::DragFloat("発光が消えるまで (s)", &params_.glowOffTime, 0.01f, 0.0f, 3.0f);
		ImGui::ColorEdit4("倒れた後の色", &params_.deadTint.x);
		ImGui::TreePop();
	}
	if (ImGui::TreeNode("爆発・火花")) {
		ImGui::DragFloat("中心の高さ (m)", &params_.bodyHeight, 0.05f, 0.0f, 5.0f);
		ImGui::DragFloat("最初の光の大きさ", &params_.flashRadius, 0.05f, 0.0f, 15.0f);
		ImGui::DragFloat("最初の光の長さ (s)", &params_.flashLife, 0.01f, 0.05f, 2.0f);
		ImGui::SliderInt("小さな爆発の数", &params_.popCount, 0, 20);
		ImGui::DragFloat("小さな爆発の間隔 (s)", &params_.popInterval, 0.01f, 0.01f, 1.0f);
		ImGui::DragFloat("小さな爆発の大きさ", &params_.popRadius, 0.05f, 0.0f, 5.0f);
		ImGui::DragFloat("小さな爆発の散らばり", &params_.popSpread, 0.05f, 0.0f, 5.0f);
		ImGui::SliderInt("火花の数", &params_.sparkCount, 0, 80);
		ImGui::DragFloat("火花の速さ", &params_.sparkSpeed, 0.1f, 0.0f, 40.0f);
		ImGui::DragFloat("火花の長さ (s)", &params_.sparkLife, 0.01f, 0.05f, 3.0f);
		ImGui::DragFloat("くすぶる火の大きさ", &params_.burnRadius, 0.05f, 0.0f, 3.0f);
		ImGui::TreePop();
	}
	if (ImGui::TreeNode("画面・文字")) {
		ImGui::DragFloat("カメラの揺れ", &params_.shake, 0.05f, 0.0f, 3.0f);
		ImGui::DragFloat("赤い光の濃さ", &params_.redFlashAlpha, 0.01f, 0.0f, 1.0f);
		ImGui::DragFloat("赤い光の長さ (s)", &params_.redFlashTime, 0.01f, 0.0f, 3.0f);
		ImGui::DragFloat("暗くなり始める (s)", &params_.darkenDelay, 0.05f, 0.0f, 5.0f);
		ImGui::DragFloat("暗くなるまで (s)", &params_.darkenTime, 0.05f, 0.0f, 5.0f);
		ImGui::DragFloat("暗さ", &params_.darkenAlpha, 0.01f, 0.0f, 1.0f);
		ImGui::DragFloat("DEFEATED が出る (s)", &params_.textDelay, 0.05f, 0.0f, 5.0f);
		ImGui::DragFloat("DEFEATED の出方 (s)", &params_.textInTime, 0.01f, 0.0f, 2.0f);
		ImGui::DragFloat("DEFEATED の始めの大きさ", &params_.textStartScale, 0.05f, 0.5f, 5.0f);
		ImGui::DragFloat("一言が出る (s)", &params_.subDelay, 0.05f, 0.0f, 5.0f);
		ImGui::TextDisabled("文字は Game.json の %s / %s（TextManager で調整）", kTitleName, kSubName);
		if (!title_.text || !sub_.text) {
			ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.3f, 1.0f), "Game.json に %s / %s がありません", kTitleName, kSubName);
		}
		ImGui::TreePop();
	}
#endif
}
