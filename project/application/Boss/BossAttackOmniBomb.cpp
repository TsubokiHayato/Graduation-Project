#include "BossAttackOmniBomb.h"
#include "Boss.h"
#include "Easing.h"
#include "Fx/BossFxRenderer.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

using namespace TuboEngine;

namespace {
constexpr float kPi = std::numbers::pi_v<float>;

//色の線形補間
Math::Vector4 LerpColor(const Math::Vector4& a, const Math::Vector4& b, float t) {
	return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t};
}

const Math::Vector4 kColorNormal = {1.0f, 1.0f, 1.0f, 1.0f};
const Math::Vector4 kColorGlow = {1.0f, 0.55f, 0.1f, 1.0f};   // 予兆の発光色
const Math::Vector4 kColorBlast = {1.0f, 1.0f, 0.85f, 1.0f};  // 爆発の瞬間
const Math::Vector4 kColorStun = {0.35f, 0.35f, 0.45f, 1.0f}; // 硬直中（出力が落ちた見た目）
const Math::Vector4 kColorWarning = {1.0f, 0.1f, 0.1f, 1.0f}; // 赤い警告表示

} // namespace

//パラメータの初期化
BossAttackOmniBomb::BossAttackOmniBomb() {

	// 共通パラメータの初期値（硬直は「長い」）
	common_.telegraphTime = 2.0f;
	common_.damage = 60.0f;
	common_.recoveryTime = 3.0f;
}

void BossAttackOmniBomb::OnEnter(Boss& boss) {
	lastHitResult_ = false;
	boss.SetHeight(0.0f);
	boss.SetColor(kColorNormal);
}

void BossAttackOmniBomb::OnStepEnter(Boss& boss, Step step) {
	if (step == Step::Attack) {
		// 判定は爆発の瞬間に一度だけ（予兆の警告範囲と同じ半径）
		lastHitResult_ = IsHit(boss);
		if (lastHitResult_) {
			boss.NotifyHitTarget(common_.damage);
		}
	}
}

// -----------------------------------------------------------------------------
//  予兆：光りながら上昇
// -----------------------------------------------------------------------------
void BossAttackOmniBomb::UpdateTelegraph(Boss& boss, float t) {
	boss.SetHeight(params_.riseHeight * Easing::OutCubic(t));

	// 点滅しながら、発射が近づくほど速く・強く光る
	const float freq = 2.0f + 8.0f * t; // 2Hz → 10Hz
	const float blink = 0.5f + 0.5f * std::sin(2.0f * kPi * freq * GetStepTimer());
	const float glow = (0.3f + 0.7f * t) * (0.4f + 0.6f * blink);
	boss.SetColor(LerpColor(kColorNormal, kColorGlow, glow));
}

// -----------------------------------------------------------------------------
//  攻撃：爆発（判定は OnStepEnter で済ませている）
// -----------------------------------------------------------------------------
void BossAttackOmniBomb::UpdateAttack(Boss& boss, float t) {
	boss.SetHeight(params_.riseHeight);
	boss.SetColor(LerpColor(kColorBlast, kColorStun, Easing::InQuad(t)));
}

// -----------------------------------------------------------------------------
//  硬直：暗くなって着地し、止まる
// -----------------------------------------------------------------------------
void BossAttackOmniBomb::UpdateRecovery(Boss& boss, float t) {
	const float landDuration = (std::min)(params_.landTime, common_.recoveryTime);
	const float landT = landDuration > 0.0f ? std::clamp(GetStepTimer() / landDuration, 0.0f, 1.0f) : 1.0f;
	boss.SetHeight(params_.riseHeight * (1.0f - Easing::OutSine(landT)));

	// 硬直の終わり際（残り3割）で元の色へ戻す
	const float recoverT = std::clamp((t - 0.7f) / 0.3f, 0.0f, 1.0f);
	boss.SetColor(LerpColor(kColorStun, kColorNormal, recoverT));
}

void BossAttackOmniBomb::OnExit(Boss& boss) {
	boss.SetHeight(0.0f);
	boss.SetColor(kColorNormal);
}

// -----------------------------------------------------------------------------
//  当たり判定：地面上（XZ平面）でのボス中心からの距離 ≤ 爆撃の半径
//  円の内側全域が範囲なので自機の大きさは足さない（警告表示と一致させる）
// -----------------------------------------------------------------------------
bool BossAttackOmniBomb::IsHit(const Boss& boss) const {
	const Math::Vector3& center = boss.GetCenter();
	const Math::Vector3& target = boss.GetTargetPosition();
	const float dx = target.x - center.x;
	const float dz = target.z - center.z;
	return std::sqrt(dx * dx + dz * dz) <= params_.radius;
}

// -----------------------------------------------------------------------------
//  ライン描画：警告範囲と衝撃波
// -----------------------------------------------------------------------------
void BossAttackOmniBomb::DrawLines(const Boss& boss) const {
	const Math::Vector3 c = boss.GetCenter();
	const Math::Vector3 ground = {c.x, c.y + 0.05f, c.z};

	switch (GetStep()) {
	case Step::Telegraph: {
		const float t = StepProgress(common_.telegraphTime);
		// 警告範囲（＝実際の判定範囲）を赤く点滅表示
		const float blink = 0.5f + 0.5f * std::sin(2.0f * kPi * (2.0f + 6.0f * t) * GetStepTimer());
		Math::Vector4 warn = kColorWarning;
		warn.w = 0.5f + 0.5f * blink;
		DrawGroundCircle(ground, params_.radius, warn);
		DrawGroundCircle(ground, params_.radius * 0.995f, warn);
		// 中心から外へ広がる輪で発射までの残り時間を示す
		DrawGroundCircle(ground, params_.radius * t, {1.0f, 0.4f, 0.1f, 1.0f});
		break;
	}
	case Step::Attack: {
		const float t = StepProgress(params_.blastTime);
		// 衝撃波：中心から爆撃の半径まで一気に広がる
		const float r = params_.radius * Easing::OutCubic(t);
		const Math::Vector4 col = {1.0f, 0.9f - 0.6f * t, 0.3f, 1.0f};
		DrawGroundCircle(ground, r, col);
		break;
	}
	default:
		break;
	}
}

// -----------------------------------------------------------------------------
//  エフェクト
// -----------------------------------------------------------------------------
namespace {
// 0〜1 の決まった乱数（粒ごとに同じ値を返す）
float Hash01(uint32_t n) {
	n = (n << 13u) ^ n;
	n = n * (n * n * 15731u + 789221u) + 1376312589u;
	return static_cast<float>(n & 0x7fffffffu) / static_cast<float>(0x7fffffff);
}
float Smooth(float t) {
	t = std::clamp(t, 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}
} // namespace

void BossAttackOmniBomb::DrawFx(const Boss& boss, BossFxRenderer& fx) const {
	using Blend = BossFxRenderer::Blend;
	const Math::Vector3 c = boss.GetCenter();
	const float time = GetStepTimer();
	// 光が集まる所：胸の前
	const Math::Vector3 forward = boss.GetForward();
	const Math::Vector3 chest = boss.GetModelNodePosition("Armor_Chest", {0.0f, 4.3f, 1.3f}) + forward * 0.6f + Math::Vector3{0.0f, -0.3f, 0.0f};

	switch (GetStep()) {
	case Step::Telegraph: {
		const float t = CurrentStepProgress();
		// 危険範囲（＝判定の範囲）が中心から満ちていく
		fx.WarningArea(c, params_.radius, 0.0f, 2.0f * kPi, Smooth(t), time, 72);
		// 胸へ吸い込まれる光の粒
		const float appear = std::clamp(t * 3.0f, 0.0f, 1.0f);
		for (uint32_t i = 0; i < 26; ++i) {
			const float phase = std::fmod(Hash01(i * 3u + 1u) + time * (0.8f + Hash01(i * 3u + 2u)), 1.0f);
			const float ang = Hash01(i * 7u + 3u) * 2.0f * kPi;
			const float el = -0.3f + 1.3f * Hash01(i * 11u + 5u);
			const float dist = 6.0f * (1.0f - phase) + 0.4f;
			const Math::Vector3 dir = {std::cos(ang) * std::cos(el), std::sin(el), std::sin(ang) * std::cos(el)};
			fx.Orb(chest + dir * dist, 0.14f, BossFxRenderer::WithAlpha(BossFxRenderer::kOrange, 0.8f * phase * appear), BossFxRenderer::kHot, 8);
		}
		// 胸に溜まる光
		fx.Orb(chest, 0.6f + 1.1f * t, BossFxRenderer::WithAlpha(BossFxRenderer::kOrange, 0.5f + 0.8f * t), BossFxRenderer::kHot);
		break;
	}
	case Step::Attack: {
		const float k = CurrentStepProgress();
		const float r = params_.radius * (1.0f - (1.0f - k) * (1.0f - k));
		// 地面の焼け（爆心から広がる）
		fx.GroundSector(Blend::Add, c, 0.0f, (std::max)(r, 0.1f), 0.0f, 2.0f * kPi, BossFxRenderer::WithAlpha(BossFxRenderer::kOrange, 0.25f),
		                BossFxRenderer::WithAlpha(BossFxRenderer::kOrange, 0.1f), 72);
		// 衝撃波：立ち上がった光の壁（下ほど白く熱い）
		const float h = params_.waveHeight * (1.0f - 0.5f * k);
		const Math::Vector3 base = {c.x, c.y, c.z};
		fx.Wall(base, r, h, BossFxRenderer::WithAlpha(BossFxRenderer::kOrange, 0.6f), BossFxRenderer::WithAlpha(BossFxRenderer::kOrange, 0.0f), 96);
		fx.Wall(base, r, h * 0.35f, BossFxRenderer::WithAlpha(BossFxRenderer::kHot, 0.9f), BossFxRenderer::WithAlpha(BossFxRenderer::kHot, 0.0f), 96);
		// 内側の 2 枚目の輪
		const float r2 = r * 0.7f;
		fx.GroundSector(Blend::Add, c, (std::max)(0.0f, r2 - 0.5f), r2, 0.0f, 2.0f * kPi, BossFxRenderer::WithAlpha(BossFxRenderer::kHot, 0.0f),
		                BossFxRenderer::WithAlpha(BossFxRenderer::kHot, 0.5f), 72);
		// 胸の閃光（最初の 0.25 秒）
		const float flash = std::clamp(1.0f - time / 0.25f, 0.0f, 1.0f);
		if (flash > 0.0f) {
			fx.Orb(chest, 0.5f + 3.0f * flash, BossFxRenderer::WithAlpha(BossFxRenderer::kOrange, 1.5f * flash), BossFxRenderer::kWhite);
		}
		break;
	}
	case Step::Recovery: {
		// 地面の光が消えていく
		const float fade = params_.afterglowTime > 0.0f ? 1.0f - std::clamp(time / params_.afterglowTime, 0.0f, 1.0f) : 0.0f;
		if (fade > 0.0f) {
			fx.GroundSector(Blend::Add, c, 0.0f, params_.radius, 0.0f, 2.0f * kPi, BossFxRenderer::WithAlpha(BossFxRenderer::kOrange, 0.25f * fade),
			                BossFxRenderer::WithAlpha(BossFxRenderer::kOrange, 0.1f * fade), 72);
		}
		// 壁は 0.3 秒で消える
		const float wall = 1.0f - std::clamp(time / 0.3f, 0.0f, 1.0f);
		if (wall > 0.0f) {
			fx.Wall(c, params_.radius, params_.waveHeight * 0.5f, BossFxRenderer::WithAlpha(BossFxRenderer::kOrange, 0.6f * wall),
			        BossFxRenderer::WithAlpha(BossFxRenderer::kOrange, 0.0f), 96);
		}
		break;
	}
	default:
		break;
	}
}

// -----------------------------------------------------------------------------
//  ImGui（固有パラメータ）
// -----------------------------------------------------------------------------
#define BOSS_OMNIBOMB_FIELDS(X)       \
	X("radius", radius)               \
	X("riseHeight", riseHeight)       \
	X("blastTime", blastTime)         \
	X("landTime", landTime)           \
	X("waveHeight", waveHeight)       \
	X("afterglowTime", afterglowTime)
TUBO_JSON_DEFINE(BossAttackOmniBomb::Params, BOSS_OMNIBOMB_FIELDS)

void BossAttackOmniBomb::WriteParams(JsonManager::Json& json) const { json = params_; }
void BossAttackOmniBomb::ReadParams(const JsonManager::Json& json) { json.get_to(params_); }

void BossAttackOmniBomb::DrawImGuiParams() {
#ifdef USE_IMGUI
	ImGui::DragFloat("爆撃の半径 (Radius)", &params_.radius, 0.1f, 0.0f, 100.0f, "%.1f m");
	ImGui::DragFloat("攻撃時間＝爆発が広がる時間 (Blast)", &params_.blastTime, 0.01f, 0.05f, 3.0f, "%.2f 秒");
	if (ImGui::TreeNode("演出")) {
		ImGui::DragFloat("予兆で上がる高さ (Rise)", &params_.riseHeight, 0.05f, 0.0f, 20.0f, "%.2f m");
		ImGui::DragFloat("硬直で降りる時間 (Land)", &params_.landTime, 0.01f, 0.05f, 3.0f, "%.2f 秒");
		ImGui::DragFloat("衝撃波の高さ (Wave height)", &params_.waveHeight, 0.05f, 0.0f, 10.0f, "%.2f m");
		ImGui::DragFloat("地面の光が消えるまで (Afterglow)", &params_.afterglowTime, 0.05f, 0.0f, 5.0f, "%.2f 秒");
		ImGui::TreePop();
	}
	ImGui::Text("最後の判定 : %s", lastHitResult_ ? "当たった" : "-");
#endif
}
