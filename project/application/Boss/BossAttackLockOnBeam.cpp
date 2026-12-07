#include "BossAttackLockOnBeam.h"
#include "Boss.h"
#include "Easing.h"
#include "Fx/BossFxRenderer.h"
#include "LineManager.h"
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

Math::Vector4 LerpColor(const Math::Vector4& a, const Math::Vector4& b, float t) {
	return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t};
}

// 角度の差を -π〜π に収める
float WrapAngle(float a) {
	while (a > kPi) { a -= 2.0f * kPi; }
	while (a < -kPi) { a += 2.0f * kPi; }
	return a;
}

const Math::Vector4 kColorNormal = {1.0f, 1.0f, 1.0f, 1.0f};
const Math::Vector4 kColorCharge = {1.0f, 0.3f, 0.3f, 1.0f};  // 追尾中（赤みがかる）
const Math::Vector4 kColorLocked = {1.0f, 0.1f, 0.1f, 1.0f};  // ロック確定
const Math::Vector4 kColorFire = {0.8f, 1.0f, 1.0f, 1.0f};    // 照射中
const Math::Vector4 kColorStun = {0.4f, 0.4f, 0.5f, 1.0f};    // 硬直中
const Math::Vector4 kColorAim = {1.0f, 0.6f, 0.1f, 1.0f};     // 追尾中の照準線
const Math::Vector4 kColorWarning = {1.0f, 0.1f, 0.1f, 1.0f}; // 赤い警告表示
const Math::Vector4 kColorBeam = {0.4f, 0.9f, 1.0f, 1.0f};    // ビーム
} // namespace

BossAttackLockOnBeam::BossAttackLockOnBeam() {
	// 共通パラメータの初期値（硬直は「中程度」）。予兆時間は 追尾時間＋回避猶予 で決まる
	common_.damage = 40.0f;
	common_.recoveryTime = 1.5f;
}

bool BossAttackLockOnBeam::IsLocked() const {
	return GetStep() == Step::Telegraph && GetStepTimer() >= params_.trackingTime;
}

float BossAttackLockOnBeam::TargetAngle(const Boss& boss) {
	const Math::Vector3& c = boss.GetCenter();
	const Math::Vector3& p = boss.GetTargetPosition();
	return std::atan2(p.z - c.z, p.x - c.x);
}

void BossAttackLockOnBeam::OnEnter(Boss& boss) {
	hasHit_ = false;
	lastHitResult_ = false;
	// 照準はボスの今の向きから追い始める
	aimAngle_ = boss.GetFacingAngle();
	boss.SetHeight(0.0f);
	boss.SetColor(kColorNormal);
}

void BossAttackLockOnBeam::OnStepEnter(Boss& boss, Step step) {
	(void)boss;
	if (step == Step::Attack) {
		hasHit_ = false;
		lastHitResult_ = false;
	}
}

// -----------------------------------------------------------------------------
//  予兆：前半は追尾、後半はロック確定（照準が止まる）
// -----------------------------------------------------------------------------
void BossAttackLockOnBeam::UpdateTelegraph(Boss& boss, float t) {
	(void)t;

	if (!IsLocked()) {
		// 追尾：照準が自機の角度を追いかける（追う速さに上限あり）
		const float diff = WrapAngle(TargetAngle(boss) - aimAngle_);
		const float maxStep = params_.trackingSpeed * GetDeltaTime();
		aimAngle_ = WrapAngle(aimAngle_ + std::clamp(diff, -maxStep, maxStep));

		const float trackT = params_.trackingTime > 0.0f ? GetStepTimer() / params_.trackingTime : 1.0f;
		boss.SetColor(LerpColor(kColorNormal, kColorCharge, std::clamp(trackT, 0.0f, 1.0f) * 0.6f));
	} else {
		// ロック確定：照準は止まったまま。発射が近づくほど速く点滅
		const float lockT = params_.evadeTime > 0.0f ? (GetStepTimer() - params_.trackingTime) / params_.evadeTime : 1.0f;
		const float blink = 0.5f + 0.5f * std::sin(2.0f * kPi * (4.0f + 8.0f * lockT) * GetStepTimer());
		boss.SetColor(LerpColor(kColorCharge, kColorLocked, blink));
	}
	// ボスは照準の方向を向く
	boss.SetFacingAngle(aimAngle_);
}

// -----------------------------------------------------------------------------
//  攻撃：照射。照射中は判定が続き、当たったら1回だけダメージ
// -----------------------------------------------------------------------------
void BossAttackLockOnBeam::UpdateAttack(Boss& boss, float t) {
	(void)t;
	boss.SetFacingAngle(aimAngle_);
	boss.SetColor(kColorFire);

	if (!hasHit_ && IsHit(boss)) {
		hasHit_ = true;
		lastHitResult_ = true;
		boss.NotifyHitTarget(common_.damage);
	}
}

// -----------------------------------------------------------------------------
//  硬直：暗くなって止まる（旋回もしない）
// -----------------------------------------------------------------------------
void BossAttackLockOnBeam::UpdateRecovery(Boss& boss, float t) {
	const float recoverT = std::clamp((t - 0.7f) / 0.3f, 0.0f, 1.0f);
	boss.SetColor(LerpColor(kColorStun, kColorNormal, recoverT));
}

void BossAttackLockOnBeam::OnExit(Boss& boss) {
	boss.SetColor(kColorNormal);
}

// -----------------------------------------------------------------------------
//  当たり判定：ロックした方向に沿った距離（前後）と、横のずれで判定する
// -----------------------------------------------------------------------------
bool BossAttackLockOnBeam::IsHit(const Boss& boss) const {
	const Math::Vector3& c = boss.GetCenter();
	const Math::Vector3& p = boss.GetTargetPosition();
	const float r = boss.GetTargetRadius();

	const float dirX = std::cos(aimAngle_);
	const float dirZ = std::sin(aimAngle_);
	const float relX = p.x - c.x;
	const float relZ = p.z - c.z;

	const float along = relX * dirX + relZ * dirZ;           // 方向に沿った距離
	const float lateral = std::abs(relX * dirZ - relZ * dirX); // 横のずれ

	// ビームは中央からステージ端まで
	if (along < -r || along > boss.GetStageRadius() + r) {
		return false;
	}
	return lateral <= params_.beamWidth * 0.5f + r;
}

// -----------------------------------------------------------------------------
//  ライン描画
// -----------------------------------------------------------------------------
void BossAttackLockOnBeam::DrawBand(const Boss& boss, float width, float y, const Math::Vector4& color) const {
	const Math::Vector3& c = boss.GetCenter();
	const float len = boss.GetStageRadius();
	const float dirX = std::cos(aimAngle_);
	const float dirZ = std::sin(aimAngle_);
	// 横方向（方向に垂直）
	const float sideX = -dirZ * width * 0.5f;
	const float sideZ = dirX * width * 0.5f;

	const Math::Vector3 a = {c.x + sideX, c.y + y, c.z + sideZ};
	const Math::Vector3 b = {c.x - sideX, c.y + y, c.z - sideZ};
	const Math::Vector3 aEnd = {a.x + dirX * len, a.y, a.z + dirZ * len};
	const Math::Vector3 bEnd = {b.x + dirX * len, b.y, b.z + dirZ * len};

	LineManager* lm = LineManager::GetInstance();
	lm->DrawLine(a, aEnd, color);
	lm->DrawLine(b, bEnd, color);
	lm->DrawLine(a, b, color);
	lm->DrawLine(aEnd, bEnd, color);
}

void BossAttackLockOnBeam::DrawLines(const Boss& boss) const {
	const Math::Vector3& c = boss.GetCenter();
	const float len = boss.GetStageRadius();
	const float dirX = std::cos(aimAngle_);
	const float dirZ = std::sin(aimAngle_);
	LineManager* lm = LineManager::GetInstance();

	switch (GetStep()) {
	case Step::Telegraph:
		if (!IsLocked()) {
			// 追尾中：照準線（細い線）
			lm->DrawLine({c.x, c.y + 0.05f, c.z}, {c.x + dirX * len, c.y + 0.05f, c.z + dirZ * len}, kColorAim);
		} else {
			// ロック確定：ビームの範囲（＝実際の判定範囲）を赤く点滅表示
			const float lockT = params_.evadeTime > 0.0f ? (GetStepTimer() - params_.trackingTime) / params_.evadeTime : 1.0f;
			const float blink = 0.5f + 0.5f * std::sin(2.0f * kPi * (4.0f + 8.0f * lockT) * GetStepTimer());
			Math::Vector4 warn = kColorWarning;
			warn.w = 0.5f + 0.5f * blink;
			DrawBand(boss, params_.beamWidth, 0.05f, warn);
			// 中心線が端へ伸びていき、発射までの残り時間を示す
			const float l = len * std::clamp(lockT, 0.0f, 1.0f);
			lm->DrawLine({c.x, c.y + 0.05f, c.z}, {c.x + dirX * l, c.y + 0.05f, c.z + dirZ * l}, {1.0f, 0.4f, 0.1f, 1.0f});
		}
		break;
	case Step::Attack: {
		// 照射：帯の中を何本もの線で埋めて太いビームに見せる。出始めに少し太く
		const float t = StepProgress(params_.fireTime);
		const float pulse = 1.0f + 0.15f * std::sin(2.0f * kPi * 12.0f * GetStepTimer());
		const float width = params_.beamWidth * pulse * (1.0f + 0.3f * (1.0f - Easing::OutCubic((std::min)(t * 4.0f, 1.0f))));
		constexpr int kLayers = 5;
		for (int i = 0; i < kLayers; ++i) {
			const float w = width * (static_cast<float>(i + 1) / kLayers);
			DrawBand(boss, w, 0.5f, LerpColor(kColorBeam, kColorNormal, static_cast<float>(kLayers - 1 - i) / kLayers));
			DrawBand(boss, w, 1.0f, kColorBeam);
		}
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

void BossAttackLockOnBeam::DrawFx(const Boss& boss, BossFxRenderer& fx) const {
	using Blend = BossFxRenderer::Blend;
	using FX = BossFxRenderer;
	const Math::Vector3& c = boss.GetCenter();
	const Math::Vector3 dir = {std::cos(aimAngle_), 0.0f, std::sin(aimAngle_)};
	const float len = boss.GetStageRadius();
	const float time = GetStepTimer();
	// ビームの根元：頭の発射口（モデルが無いときは頭の前あたり）
	const Math::Vector3 emitter = boss.GetModelNodePosition("BeamEmitter", {0.0f, 5.6f, 1.6f});
	const Math::Vector3 groundStart = {emitter.x, c.y, emitter.z};
	const Math::Vector3 farEnd = {c.x + dir.x * len, c.y + params_.beamHeight, c.z + dir.z * len};

	switch (GetStep()) {
	case Step::Telegraph:
		if (!IsLocked()) {
			const float trackT = params_.trackingTime > 0.0f ? std::clamp(time / params_.trackingTime, 0.0f, 1.0f) : 1.0f;
			// 照準の先（自機までの距離のところ）
			const Math::Vector3& p = boss.GetTargetPosition();
			const float dist = std::clamp(std::sqrt((p.x - c.x) * (p.x - c.x) + (p.z - c.z) * (p.z - c.z)), 2.0f, len);
			const Math::Vector3 aimGround = {c.x + dir.x * dist, c.y, c.z + dir.z * dist};
			// レーザーサイト（ちらつく赤い細線）
			const float flicker = 0.6f + 0.4f * std::sin(time * 40.0f);
			fx.Beam(emitter, aimGround + Math::Vector3{0.0f, 1.0f, 0.0f}, 0.08f, FX::WithAlpha(FX::kRed, 1.0f * flicker));
			// 足元の照準（回りながら縮む 4 つの弧）
			const float rr = 1.6f - 0.6f * trackT;
			for (int k = 0; k < 4; ++k) {
				const float a0 = time * 3.0f + static_cast<float>(k) * kPi * 0.5f;
				fx.GroundSector(Blend::Add, aimGround, rr - 0.12f, rr, a0, a0 + 0.9f, FX::WithAlpha(FX::kRed, 1.0f), FX::WithAlpha(FX::kRed, 1.0f), 6);
			}
			fx.Orb(emitter, 0.3f + 0.25f * trackT, FX::WithAlpha(FX::kRed, 0.9f), FX::kHot);
		} else {
			const float lockT = params_.evadeTime > 0.0f ? std::clamp((time - params_.trackingTime) / params_.evadeTime, 0.0f, 1.0f) : 1.0f;
			const float blink = (static_cast<int>(lockT * 10.0f) % 2 == 0) ? 1.0f : 0.55f;
			const float hw = params_.beamWidth * 0.5f;
			// 照射範囲（＝判定の範囲）：点滅するうっすら塗り＋奥へ満ちる塗り＋赤い縁
			fx.GroundBand(Blend::Alpha, groundStart, dir, len, params_.beamWidth, FX::WithAlpha(FX::kOrange, 0.18f * blink));
			fx.GroundBand(Blend::Add, groundStart, dir, len * Smooth(lockT), params_.beamWidth, FX::WithAlpha(FX::kOrange, 0.3f));
			const Math::Vector3 side = {-dir.z, 0.0f, dir.x};
			for (float s : {1.0f, -1.0f}) {
				fx.GroundBand(Blend::Add, groundStart + side * (s * (hw - 0.08f)), dir, len, 0.16f, FX::WithAlpha(FX::kRed, 1.0f));
			}
			// 中心のレーザーサイトは太く白く
			fx.Beam(emitter, farEnd, 0.15f, FX::WithAlpha(FX::kHot, 1.0f));
			// 発射口に光が集まる
			fx.Orb(emitter, 0.6f + 1.0f * lockT, FX::WithAlpha(FX::kOrange, 1.0f + lockT), FX::kHot);
		}
		break;
	case Step::Attack:
	case Step::Recovery: {
		float a = 1.0f;
		if (GetStep() == Step::Recovery) {
			a = params_.fadeTime > 0.0f ? 1.0f - std::clamp(time / params_.fadeTime, 0.0f, 1.0f) : 0.0f;
			if (a <= 0.0f) {
				break;
			}
		}
		const float wob = 1.0f + 0.08f * std::sin(time * 60.0f);
		const float w = params_.beamWidth;
		// 光の柱：外側オレンジ → 白熱 → 白い芯
		fx.Beam(emitter, farEnd, w * 1.0f * wob, FX::WithAlpha(FX::kOrange, 0.9f * a));
		fx.Beam(emitter, farEnd, w * 0.55f * wob, FX::WithAlpha(FX::kHot, 1.0f * a));
		fx.Beam(emitter, farEnd, w * 0.22f, FX::WithAlpha(FX::kWhite, 1.2f * a));
		// 地面の焼け跡
		fx.GroundBand(Blend::Add, groundStart, dir, len, w, FX::WithAlpha({1.0f, 0.3f, 0.05f, 1.0f}, 0.4f * a));
		// 発射口の光
		fx.Orb(emitter, 1.3f * wob, FX::WithAlpha(FX::kOrange, 1.5f * a), FX::kWhite);
		// 火花（ビームに沿って。0.05 秒ごとに場所が変わる）
		const uint32_t seed = static_cast<uint32_t>(time * 20.0f) * 97u;
		const Math::Vector3 side = {-dir.z, 0.0f, dir.x};
		for (uint32_t i = 0; i < 10; ++i) {
			const float along = 2.0f + (len - 2.0f) * Hash01(seed + i * 3u);
			const Math::Vector3 q = groundStart + dir * along + side * ((Hash01(seed + i * 3u + 1u) * 2.0f - 1.0f) * w * 0.5f) +
			                        Math::Vector3{0.0f, 1.5f * Hash01(seed + i * 3u + 2u), 0.0f};
			fx.Orb(q, 0.12f, FX::WithAlpha(FX::kOrange, 0.9f * a), FX::kHot, 6);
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
#define BOSS_LOCKONBEAM_FIELDS(X)     \
	X("trackingTime", trackingTime)   \
	X("evadeTime", evadeTime)         \
	X("beamWidth", beamWidth)         \
	X("fireTime", fireTime)           \
	X("trackingSpeed", trackingSpeed) \
	X("beamHeight", beamHeight)       \
	X("fadeTime", fadeTime)
TUBO_JSON_DEFINE(BossAttackLockOnBeam::Params, BOSS_LOCKONBEAM_FIELDS)

void BossAttackLockOnBeam::WriteParams(JsonManager::Json& json) const { json = params_; }
void BossAttackLockOnBeam::ReadParams(const JsonManager::Json& json) { json.get_to(params_); }

void BossAttackLockOnBeam::DrawImGuiParams() {
#ifdef USE_IMGUI
	ImGui::TextDisabled("予兆時間 ＝ 追尾時間 ＋ 回避猶予");
	ImGui::DragFloat("追尾時間 (Tracking)", &params_.trackingTime, 0.05f, 0.0f, 10.0f, "%.2f 秒");
	ImGui::DragFloat("回避猶予 (Evade)", &params_.evadeTime, 0.05f, 0.0f, 10.0f, "%.2f 秒");
	ImGui::DragFloat("攻撃時間＝照射時間 (Fire)", &params_.fireTime, 0.05f, 0.05f, 10.0f, "%.2f 秒");
	ImGui::DragFloat("ビームの幅 (Beam width)", &params_.beamWidth, 0.05f, 0.1f, 20.0f, "%.2f m");
	ImGui::DragFloat("照準が追う速さ (Tracking speed)", &params_.trackingSpeed, 0.05f, 0.1f, 20.0f, "%.2f rad/秒");
	if (ImGui::TreeNode("演出")) {
		ImGui::DragFloat("ビームの先の高さ (Beam end height)", &params_.beamHeight, 0.05f, 0.0f, 10.0f, "%.2f m");
		ImGui::DragFloat("ビームが消えるまで (Fade)", &params_.fadeTime, 0.05f, 0.0f, 3.0f, "%.2f 秒");
		ImGui::TreePop();
	}
	ImGui::Text("最後の判定 : %s", lastHitResult_ ? "当たった" : "-");
#endif
}
