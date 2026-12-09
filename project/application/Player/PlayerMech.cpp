#include "PlayerMech.h"
#include <algorithm>
#include <cmath>
#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

using namespace TuboEngine;

bool PlayerMech::Initialize(TuboEngine::Camera* camera) {
	loaded_ = model_.Initialize("mech_player", camera);
	hasLastPosition_ = false;
	attacking_ = false;
	defeated_ = false;
	glowScale_ = 1.0f;
	velocity_ = {0.0f, 0.0f, 0.0f};
	return loaded_;
}

void PlayerMech::Update(float deltaTime, const Math::Vector3& footPosition, float yaw, const PlayerEnergyData& energy, bool isDashing) {
	if (!loaded_) {
		return;
	}

	// ---- 移動の速さ（位置の差から。ワープした直後などに跳ねないよう、なめらかにする） ----
	if (hasLastPosition_ && deltaTime > 0.0f) {
		const Math::Vector3 raw = {(footPosition.x - lastPosition_.x) / deltaTime, 0.0f, (footPosition.z - lastPosition_.z) / deltaTime};
		velocity_ = Math::Vector3::Lerp(velocity_, raw, velocitySmooth_);
	}
	lastPosition_ = footPosition;
	hasLastPosition_ = true;

	// ---- アニメーション ----
	if (attacking_ && model_.IsFinished()) {
		attacking_ = false;
	}
	if (defeated_) {
		model_.SetSpeed(0.0f); // 倒された瞬間の姿勢で止める
	} else if (!attacking_) {
		const char* clip = SelectMoveClip(yaw);
		model_.Play(clip, 0.2f, true);
		const bool moving = std::string(clip) != "Idle";
		model_.SetSpeed(moving && isDashing ? dashAnimSpeed_ : 1.0f);
	}

	// ---- 発光の明るさ（出力配分 0〜100% に合わせる） ----
	const float maxEnergy = energy.maxenergy > 0.0f ? energy.maxenergy : 100.0f;
	auto glow = [&](float value) { return (glowMin_ + (glowMax_ - glowMin_) * std::clamp(value / maxEnergy, 0.0f, 1.0f)) * glowScale_; };
	model_.SetMaterialBrightness("Glow_Shield", glow(energy.shield));
	model_.SetMaterialBrightness("Glow_Near", glow(energy.fight));
	model_.SetMaterialBrightness("Glow_Far", glow(energy.beam));
	model_.SetMaterialBrightness("Glow_Booster", glow(energy.booster));
	model_.SetMaterialBrightness("Glow_Visor", glowScale_); // 目（倒されると消える）

	model_.SetPosition(footPosition);
	model_.SetYaw(yaw);
	model_.Update(deltaTime);
}

const char* PlayerMech::SelectMoveClip(float yaw) const {
	const float speed = std::sqrt(velocity_.x * velocity_.x + velocity_.z * velocity_.z);
	if (speed < moveThreshold_) {
		return "Idle";
	}
	// 機体の向きから見た前後・左右（前 = (sin yaw, 0, cos yaw)、右 = (cos yaw, 0, -sin yaw)）
	const float s = std::sin(yaw);
	const float c = std::cos(yaw);
	const float forward = velocity_.x * s + velocity_.z * c;
	const float right = velocity_.x * c - velocity_.z * s;
	if (std::abs(forward) >= std::abs(right)) {
		return forward >= 0.0f ? "Move_Forward" : "Move_Back";
	}
	return right >= 0.0f ? "Move_Right" : "Move_Left";
}

void PlayerMech::PlayAttackNear() {
	if (loaded_ && model_.Play("Attack_Near", 0.08f, false, true)) {
		model_.SetSpeed(1.0f);
		attacking_ = true;
	}
}

void PlayerMech::PlayAttackFar() {
	if (loaded_ && model_.Play("Attack_Far", 0.08f, false, true)) {
		model_.SetSpeed(1.0f);
		attacking_ = true;
	}
}

void PlayerMech::Draw() {
	if (loaded_) {
		model_.Draw();
	}
}

void PlayerMech::DrawImGui() {
#ifdef USE_IMGUI
	if (!loaded_) {
		ImGui::TextColored({1.0f, 0.4f, 0.4f, 1.0f}, "mech_player が読めませんでした（block で表示中）");
		return;
	}
	if (ImGui::Button("近距離攻撃")) {
		PlayAttackNear();
	}
	ImGui::SameLine();
	if (ImGui::Button("遠距離攻撃")) {
		PlayAttackFar();
	}
	ImGui::Text("速さ : %.1f m/s", std::sqrt(velocity_.x * velocity_.x + velocity_.z * velocity_.z));
	ImGui::DragFloat("止まっている判定 (m/s)", &moveThreshold_, 0.05f, 0.0f, 10.0f);
	ImGui::SliderFloat("速さのなめらかさ", &velocitySmooth_, 0.01f, 1.0f);
	ImGui::DragFloat("ダッシュ中のアニメ速度", &dashAnimSpeed_, 0.05f, 0.1f, 5.0f);
	ImGui::DragFloat("発光 0%", &glowMin_, 0.01f, 0.0f, 3.0f);
	ImGui::DragFloat("発光 100%", &glowMax_, 0.01f, 0.0f, 3.0f);
	model_.DrawImGui("Player");
#endif
}
