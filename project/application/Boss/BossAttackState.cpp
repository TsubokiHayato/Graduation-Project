#include "BossAttackState.h"
#include "Boss.h"
#include "LineManager.h"
#include <algorithm>
#include <cmath>
#include <numbers>
#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

using namespace TuboEngine;

// =============================================================================
//  進行
// =============================================================================
void BossAttackState::Enter(Boss& boss) {
	OnEnter(boss);
	ChangeStep(boss, Step::Telegraph);
}

void BossAttackState::Update(Boss& boss, float deltaTime) {
	if (step_ == Step::Finished) {
		return;
	}
	deltaTime_ = deltaTime;
	stepTimer_ += deltaTime;

	const float duration = GetStepDuration(step_);
	const float t = StepProgress(duration);

	switch (step_) {
	case Step::Telegraph: UpdateTelegraph(boss, t); break;
	case Step::Attack:    UpdateAttack(boss, t);    break;
	case Step::Recovery:  UpdateRecovery(boss, t);  break;
	default: break;
	}

	// 段階の時間が過ぎたら次へ
	if (stepTimer_ >= duration) {
		switch (step_) {
		case Step::Telegraph: ChangeStep(boss, Step::Attack);   break;
		case Step::Attack:    ChangeStep(boss, Step::Recovery); break;
		case Step::Recovery:
			ChangeStep(boss, Step::Finished);
			OnExit(boss);
			break;
		default: break;
		}
	}
}

void BossAttackState::ChangeStep(Boss& boss, Step next) {
	step_ = next;
	stepTimer_ = 0.0f;
	if (next != Step::Finished) {
		OnStepEnter(boss, next);
	}
}

float BossAttackState::GetStepDuration(Step step) const {
	switch (step) {
	case Step::Telegraph: return GetTelegraphDuration();
	case Step::Attack:    return GetAttackDuration();
	case Step::Recovery:  return common_.recoveryTime;
	default:              return 0.0f;
	}
}

float BossAttackState::StepProgress(float duration) const {
	if (duration <= 0.0f) {
		return 1.0f;
	}
	return std::clamp(stepTimer_ / duration, 0.0f, 1.0f);
}

// =============================================================================
//  補助
// =============================================================================
void BossAttackState::DrawGroundCircle(const Math::Vector3& center, float radius, const Math::Vector4& color, int divisions) {
	if (radius <= 0.0f || divisions <= 0) {
		return;
	}
	constexpr float kTwoPi = 2.0f * std::numbers::pi_v<float>;
	LineManager* lm = LineManager::GetInstance();
	for (int i = 0; i < divisions; ++i) {
		const float a0 = kTwoPi * static_cast<float>(i) / divisions;
		const float a1 = kTwoPi * static_cast<float>(i + 1) / divisions;
		lm->DrawLine(
			{center.x + std::cos(a0) * radius, center.y, center.z + std::sin(a0) * radius},
			{center.x + std::cos(a1) * radius, center.y, center.z + std::sin(a1) * radius},
			color);
	}
}

// =============================================================================
//  パラメータの保存・読み込み
// =============================================================================
#define BOSS_ATTACK_COMMON_FIELDS(X)      \
	X("telegraphTime", telegraphTime) \
	X("damage", damage)               \
	X("recoveryTime", recoveryTime)
TUBO_JSON_DEFINE(BossAttackState::CommonParams, BOSS_ATTACK_COMMON_FIELDS)

JsonManager::Json BossAttackState::ToJson() const {
	JsonManager::Json json;
	json["common"] = common_;
	JsonManager::Json params = JsonManager::Json::object();
	WriteParams(params);
	json["params"] = params;
	return json;
}

void BossAttackState::FromJson(const JsonManager::Json& json) {
	// 無い項目は今の値のまま（JsonManager::Read）
	JsonManager::Read(json, "common", common_);
	if (auto it = json.find("params"); it != json.end() && it->is_object()) {
		ReadParams(*it);
	}
}

// =============================================================================
//  ImGui
// =============================================================================
void BossAttackState::DrawImGui() {
#ifdef USE_IMGUI
	ImGui::PushID(this);

	// ---- 流れ：予兆 → 攻撃 → 硬直 の長さ（帯の長さが時間）と、今の進み ----
	const float durations[3] = {GetStepDuration(Step::Telegraph), GetStepDuration(Step::Attack), GetStepDuration(Step::Recovery)};
	const float total = (std::max)(durations[0] + durations[1] + durations[2], 0.001f);
	ImGui::Text("予兆 %.2f 秒 → 攻撃 %.2f 秒 → 硬直 %.2f 秒（合計 %.2f 秒）", durations[0], durations[1], durations[2], total);
	{
		static const ImU32 kStepColors[3] = {IM_COL32(230, 170, 40, 255), IM_COL32(230, 60, 50, 255), IM_COL32(80, 140, 230, 255)};
		ImDrawList* draw = ImGui::GetWindowDrawList();
		const ImVec2 origin = ImGui::GetCursorScreenPos();
		const float width = ImGui::GetContentRegionAvail().x;
		const float height = 14.0f;
		float x = origin.x;
		for (int i = 0; i < 3; ++i) {
			const float w = width * durations[i] / total;
			draw->AddRectFilled({x, origin.y}, {x + w, origin.y + height}, kStepColors[i]);
			x += w;
		}
		// 攻撃中なら、今の位置に白い線
		if (step_ != Step::Finished) {
			float elapsed = stepTimer_;
			for (int i = 0; i < static_cast<int>(step_); ++i) {
				elapsed += durations[i];
			}
			const float px = origin.x + width * (std::min)(elapsed / total, 1.0f);
			draw->AddLine({px, origin.y - 2.0f}, {px, origin.y + height + 2.0f}, IM_COL32(255, 255, 255, 255), 2.0f);
		}
		ImGui::Dummy({width, height});
	}

	ImGui::SeparatorText("共通");
	if (UsesCommonTelegraphTime()) {
		ImGui::DragFloat("予兆時間 (Telegraph)", &common_.telegraphTime, 0.05f, 0.1f, 10.0f, "%.2f 秒");
	} else {
		ImGui::TextDisabled("予兆時間は下の固有パラメータで決まる");
	}
	ImGui::DragFloat("ダメージ (Damage)", &common_.damage, 1.0f, 0.0f, 1000.0f, "%.0f");
	ImGui::DragFloat("硬直時間 (Recovery)", &common_.recoveryTime, 0.05f, 0.1f, 10.0f, "%.2f 秒");

	ImGui::SeparatorText("固有");
	DrawImGuiParams();

	ImGui::Spacing();
	if (ImGui::Button("この攻撃を初期値（コードの値）に戻す")) {
		ResetToDefaults();
	}
	ImGui::PopID();
#endif
}
