#include "BossAttackBarrage.h"
#include "Boss.h"
#include "Easing.h"
#include "Fx/BossFxRenderer.h"
#include "LineManager.h"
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

constexpr float kBulletHeight = 1.0f; // 弾の飛ぶ高さ（判定は地面上の距離）

Math::Vector4 LerpColor(const Math::Vector4& a, const Math::Vector4& b, float t) {
	return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t};
}

const Math::Vector4 kColorNormal = {1.0f, 1.0f, 1.0f, 1.0f};
const Math::Vector4 kColorDeploy = {1.0f, 0.85f, 0.3f, 1.0f}; // 砲門展開中
const Math::Vector4 kColorStun = {0.5f, 0.5f, 0.6f, 1.0f};    // 硬直中
const Math::Vector4 kColorWarning = {1.0f, 0.1f, 0.1f, 1.0f}; // 赤い警告表示（ライン）

// 弾の色（企画書 4-6：全方位弾幕は赤、螺旋弾幕は黄）
const Math::Vector4 kColorOmni = {1.0f, 0.22f, 0.18f, 1.0f};
const Math::Vector4 kColorSpiral = {1.0f, 0.85f, 0.2f, 1.0f};

float Smooth(float t) {
	t = std::clamp(t, 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}

} // namespace

BossAttackBarrage::BossAttackBarrage() {
	// 共通パラメータ（企画書 v2：予兆 1.5 秒、硬直 3.0 秒。ダメージは弾ごとに OmniParams / SpiralParams で持つ）
	common_.telegraphTime = 1.5f;
	common_.damage = 0.0f; // 使わない
	common_.recoveryTime = 3.0f;
}

void BossAttackBarrage::OnEnter(Boss& boss) {
	bullets_.clear();
	hitCount_ = 0;
	baseAngle_ = boss.GetFacingAngle();
	stageRadius_ = boss.GetStageRadius();
	// チュートリアルの速度倍率がかかっても、弾幕の 10 秒はそのまま
	durationScale_ = (std::max)(boss.GetSpeedScale(), 0.01f);
	omniTimer_ = 0.0f;
	spiralTimer_ = 0.0f;
	boss.SetHeight(0.0f);
	boss.SetColor(kColorNormal);
}

void BossAttackBarrage::OnStepEnter(Boss& boss, Step step) {
	if (step == Step::Attack) {
		// 攻撃の始まりの瞬間に両方の弾幕を撃つ
		baseAngle_ = boss.GetFacingAngle();
		omniTimer_ = 0.0f;
		spiralTimer_ = 0.0f;
	}
}

// -----------------------------------------------------------------------------
//  予兆：その場で砲門展開
// -----------------------------------------------------------------------------
void BossAttackBarrage::UpdateTelegraph(Boss& boss, float t) {
	boss.SetHeight(-0.2f * Easing::OutCubic(t));
	boss.SetColor(LerpColor(kColorNormal, kColorDeploy, Easing::OutCubic(t)));
}

// -----------------------------------------------------------------------------
//  攻撃：全方位弾幕と螺旋弾幕を同時に出し続ける
// -----------------------------------------------------------------------------
void BossAttackBarrage::UpdateAttack(Boss& boss, float t) {
	(void)t;
	Spawn(boss);
	boss.SetHeight(-0.2f);
	boss.SetColor(kColorDeploy);
	UpdateBullets(boss);
}

// -----------------------------------------------------------------------------
//  硬直：止まる（残った弾は飛ばしきる）
// -----------------------------------------------------------------------------
void BossAttackBarrage::UpdateRecovery(Boss& boss, float t) {
	boss.SetHeight(-0.2f * (1.0f - t));
	const float recoverT = std::clamp((t - 0.7f) / 0.3f, 0.0f, 1.0f);
	boss.SetColor(LerpColor(kColorStun, kColorNormal, recoverT));
	UpdateBullets(boss);
}

void BossAttackBarrage::OnExit(Boss& boss) {
	bullets_.clear();
	boss.SetHeight(0.0f);
	boss.SetColor(kColorNormal);
}

// -----------------------------------------------------------------------------
//  弾を出す
//  発射方向は攻撃開始からの時間で決まる（全方位：基準 + 45°/秒 × 時間、螺旋：基準 − 32°/秒 × 時間）
// -----------------------------------------------------------------------------
void BossAttackBarrage::Spawn(const Boss& boss) {
	const float dt = GetDeltaTime();
	const float elapsed = GetStepTimer();

	// 全方位弾幕
	const OmniParams& omni = params_.omni;
	if (omni.spawnInterval > 0.0f && omni.perSpawn > 0) {
		omniTimer_ -= dt;
		int guard = 0;
		while (omniTimer_ <= 0.0f && guard++ < 16) {
			const float base = baseAngle_ + omni.spinDeg * kDegToRad * elapsed;
			for (int i = 0; i < omni.perSpawn; ++i) {
				SpawnBullet(boss, BulletType::Omni, base + 2.0f * kPi * static_cast<float>(i) / static_cast<float>(omni.perSpawn));
			}
			omniTimer_ += omni.spawnInterval;
		}
	}

	// 螺旋弾幕
	const SpiralParams& spiral = params_.spiral;
	if (spiral.spawnInterval > 0.0f && spiral.arms > 0) {
		spiralTimer_ -= dt;
		int guard = 0;
		while (spiralTimer_ <= 0.0f && guard++ < 16) {
			const float base = baseAngle_ + spiral.spinDeg * kDegToRad * elapsed;
			for (int k = 0; k < spiral.arms; ++k) {
				SpawnBullet(boss, BulletType::Spiral, base + 2.0f * kPi * static_cast<float>(k) / static_cast<float>(spiral.arms));
			}
			spiralTimer_ += spiral.spawnInterval;
		}
	}
}

void BossAttackBarrage::SpawnBullet(const Boss& boss, BulletType type, float angle) {
	const Math::Vector3& c = boss.GetCenter();
	const float speed = type == BulletType::Omni ? params_.omni.speed : params_.spiral.speed;
	Bullet b;
	b.position = {c.x, c.y + kBulletHeight, c.z};
	b.velocity = {std::cos(angle) * speed, 0.0f, std::sin(angle) * speed};
	b.type = type;
	b.age = 0.0f;
	bullets_.push_back(b);
}

// -----------------------------------------------------------------------------
//  弾の更新と当たり判定（地面上の距離）
//  全方位弾は届く半径で、螺旋弾はステージの端で消える
// -----------------------------------------------------------------------------
void BossAttackBarrage::UpdateBullets(Boss& boss) {
	const float dt = GetDeltaTime();
	const Math::Vector3& c = boss.GetCenter();
	const Math::Vector3& target = boss.GetTargetPosition();
	const float targetRadius = boss.GetTargetRadius();

	for (Bullet& b : bullets_) {
		b.position += b.velocity * dt;
		b.age += dt;
	}

	bullets_.erase(std::remove_if(bullets_.begin(), bullets_.end(),
	                              [&](const Bullet& b) {
		                              const bool omni = b.type == BulletType::Omni;
		                              const float size = omni ? params_.omni.size : params_.spiral.size;
		                              const float tx = b.position.x - target.x;
		                              const float tz = b.position.z - target.z;
		                              const float hitDist = size + targetRadius;
		                              if (tx * tx + tz * tz <= hitDist * hitDist) {
			                              ++hitCount_;
			                              boss.NotifyHitTarget(omni ? params_.omni.damage : params_.spiral.damage);
			                              return true;
		                              }
		                              const float cx = b.position.x - c.x;
		                              const float cz = b.position.z - c.z;
		                              const float removeDist = omni ? params_.omni.radius : stageRadius_ + size;
		                              return cx * cx + cz * cz > removeDist * removeDist;
	                              }),
	               bullets_.end());
}

// -----------------------------------------------------------------------------
//  ライン描画（デバッグ用）：全方位弾幕の届く半径と弾（半径は判定と同じ）
// -----------------------------------------------------------------------------
void BossAttackBarrage::DrawLines(const Boss& boss) const {
	LineManager* lm = LineManager::GetInstance();
	const Math::Vector3& c = boss.GetCenter();
	if (GetStep() == Step::Telegraph || GetStep() == Step::Attack) {
		DrawGroundCircle({c.x, c.y + 0.05f, c.z}, params_.omni.radius, kColorWarning);
	}
	for (const Bullet& b : bullets_) {
		const bool omni = b.type == BulletType::Omni;
		lm->DrawSphere(b.position, omni ? params_.omni.size : params_.spiral.size, omni ? kColorOmni : kColorSpiral, 8);
	}
}

// -----------------------------------------------------------------------------
//  エフェクト
// -----------------------------------------------------------------------------
void BossAttackBarrage::DrawFx(const Boss& boss, BossFxRenderer& fx) const {
	using Blend = BossFxRenderer::Blend;
	using FX = BossFxRenderer;
	const Math::Vector3& c = boss.GetCenter();
	const float time = GetStepTimer();
	const float y = fx.GetParams().groundY;
	// 撃ち出す所：全方位弾は肩の砲門、螺旋弾は胸
	const Math::Vector3 pods[2] = {
	    boss.GetModelNodePosition("PodBarrelsL", {-1.35f, 5.3f, -0.7f}),
	    boss.GetModelNodePosition("PodBarrelsR", {1.35f, 5.3f, -0.7f}),
	};
	const Math::Vector3 chest = boss.GetModelNodePosition("Armor_Chest", {0.0f, 4.3f, 1.3f}) + boss.GetForward() * 0.6f;

	// 螺旋弾幕の腕の向きを地面の矢印で出す（alpha は濃さ、grow は 0〜1 の伸び）
	auto drawArms = [&](float baseAngle, float alpha, float grow) {
		const int arms = (std::max)(params_.spiral.arms, 1);
		for (int k = 0; k < arms; ++k) {
			const float a = baseAngle + 2.0f * kPi * static_cast<float>(k) / static_cast<float>(arms);
			const Math::Vector3 d = {std::cos(a), 0.0f, std::sin(a)};
			const Math::Vector3 side = {-d.z, 0.0f, d.x};
			const float r0 = 2.5f;
			const float r1 = r0 + (stageRadius_ - r0 - 1.0f) * grow;
			if (r1 <= r0 + 0.1f) {
				continue;
			}
			const Math::Vector3 p0 = {c.x + d.x * r0, y, c.z + d.z * r0};
			const Math::Vector3 p1 = {c.x + d.x * r1, y, c.z + d.z * r1};
			const Math::Vector4 on = FX::WithAlpha(kColorSpiral, alpha);
			fx.Quad(Blend::Add, p0 + side * 0.35f, FX::WithAlpha(kColorSpiral, 0.0f), p1 + side * 0.18f, on, p1 - side * 0.18f, on, p0 - side * 0.35f,
			        FX::WithAlpha(kColorSpiral, 0.0f));
			fx.Triangle(Blend::Add, p1 + side * 0.6f, on, p1 + d * 1.0f, on, p1 - side * 0.6f, on);
		}
	};

	switch (GetStep()) {
	case Step::Telegraph: {
		const float t = CurrentStepProgress();
		// 全方位弾幕の届く半径（近寄ってはいけない範囲）が満ちていく
		fx.WarningArea(c, params_.omni.radius, 0.0f, 2.0f * kPi, Smooth(t), time, 64);
		// 螺旋弾幕の腕の向き（攻撃の始まりはボスの向きが基準）
		drawArms(boss.GetFacingAngle(), 0.4f + 0.5f * t, Smooth(t));
		// 砲門と胸に光が溜まる
		for (const Math::Vector3& pod : pods) {
			fx.Orb(pod, 0.3f + 0.4f * t, FX::WithAlpha(kColorOmni, 0.5f + 0.8f * t), FX::kHot);
		}
		fx.Orb(chest, 0.3f + 0.5f * t, FX::WithAlpha(kColorSpiral, 0.5f + 0.8f * t), FX::kWhite);
		break;
	}
	case Step::Attack: {
		// 半径 15m の赤い円（攻撃が終わるまで）
		const float pulse = 0.85f + 0.15f * std::sin(time * 8.0f);
		fx.GroundSector(Blend::Alpha, c, 0.0f, params_.omni.radius, 0.0f, 2.0f * kPi, FX::WithAlpha(kColorOmni, 0.08f), FX::WithAlpha(kColorOmni, 0.14f), 64);
		fx.GroundSector(Blend::Add, c, params_.omni.radius - 0.35f, params_.omni.radius, 0.0f, 2.0f * kPi, FX::WithAlpha(FX::kRed, 0.4f * pulse),
		                FX::WithAlpha(FX::kRed, 1.0f * pulse), 64);
		// 螺旋弾幕の腕（今の向き。うっすら）
		drawArms(baseAngle_ + params_.spiral.spinDeg * kDegToRad * time, 0.22f, 1.0f);
		// 砲門・胸はずっと光っている
		for (const Math::Vector3& pod : pods) {
			fx.Orb(pod, 0.6f, FX::WithAlpha(kColorOmni, 1.2f), FX::kHot);
		}
		fx.Orb(chest, 0.7f, FX::WithAlpha(kColorSpiral, 1.2f), FX::kWhite);
		break;
	}
	default:
		break;
	}

	// ---- 弾（光の玉＋尾＋足元の影） ----
	for (const Bullet& b : bullets_) {
		const bool omni = b.type == BulletType::Omni;
		const float size = omni ? params_.omni.size : params_.spiral.size;
		const Math::Vector4& color = omni ? kColorOmni : kColorSpiral;
		const float speed = std::sqrt(b.velocity.x * b.velocity.x + b.velocity.z * b.velocity.z);
		const Math::Vector3 d = speed > 1e-4f ? Math::Vector3{b.velocity.x / speed, 0.0f, b.velocity.z / speed} : Math::Vector3{0.0f, 0.0f, 1.0f};
		// 撃ち出した所：全方位弾は弾の向きの側の肩、螺旋弾は胸
		Math::Vector3 origin = chest;
		if (omni) {
			const float dot0 = (pods[0].x - c.x) * d.x + (pods[0].z - c.z) * d.z;
			const float dot1 = (pods[1].x - c.x) * d.x + (pods[1].z - c.z) * d.z;
			origin = dot0 >= dot1 ? pods[0] : pods[1];
		}
		// 判定の位置（中央から飛んでいる）へ、撃ち出した所から寄せていく
		const float k = params_.launchTime > 0.0f ? Smooth(b.age / params_.launchTime) : 1.0f;
		const Math::Vector3 pos = {origin.x + (b.position.x - origin.x) * k, origin.y + (b.position.y - origin.y) * k,
		                           origin.z + (b.position.z - origin.z) * k};
		// 全方位弾は届く半径の手前で薄くなって消える
		float fade = 1.0f;
		if (omni) {
			const float dist = std::sqrt((b.position.x - c.x) * (b.position.x - c.x) + (b.position.z - c.z) * (b.position.z - c.z));
			fade = std::clamp((params_.omni.radius - dist) / 1.5f, 0.0f, 1.0f);
		}
		for (int i = 1; i <= 3; ++i) {
			const float f = static_cast<float>(i);
			fx.Orb(pos - d * (f * size * 0.7f), size * 0.5f * (1.0f - f * 0.2f), FX::WithAlpha(color, 0.5f * (1.0f - f * 0.25f) * fade), color, 6);
		}
		fx.Orb(pos, size * 0.85f, FX::WithAlpha(color, 1.2f * fade), FX::kWhite, 10);
		// 影（地面のどこを通るか）
		fx.GroundSector(Blend::Alpha, pos, 0.0f, size * 0.8f, 0.0f, 2.0f * kPi, FX::WithAlpha({0.0f, 0.0f, 0.0f, 1.0f}, 0.3f * fade),
		                FX::WithAlpha({0.0f, 0.0f, 0.0f, 1.0f}, 0.0f), 10);
	}
}

// -----------------------------------------------------------------------------
//  ImGui（固有パラメータ）
// -----------------------------------------------------------------------------
#define BOSS_BARRAGE_OMNI_FIELDS(X)       \
	X("radius", radius)                   \
	X("spawnInterval", spawnInterval)     \
	X("perSpawn", perSpawn)               \
	X("spinDeg", spinDeg)                 \
	X("speed", speed)                     \
	X("size", size)                       \
	X("damage", damage)
TUBO_JSON_DEFINE(BossAttackBarrage::OmniParams, BOSS_BARRAGE_OMNI_FIELDS)
#define BOSS_BARRAGE_SPIRAL_FIELDS(X)     \
	X("arms", arms)                       \
	X("spawnInterval", spawnInterval)     \
	X("spinDeg", spinDeg)                 \
	X("speed", speed)                     \
	X("size", size)                       \
	X("damage", damage)
TUBO_JSON_DEFINE(BossAttackBarrage::SpiralParams, BOSS_BARRAGE_SPIRAL_FIELDS)
#define BOSS_BARRAGE_FIELDS(X)            \
	X("duration", duration)               \
	X("farBonus", farBonus)               \
	X("omni", omni)                       \
	X("spiral", spiral)                   \
	X("launchTime", launchTime)
TUBO_JSON_DEFINE(BossAttackBarrage::Params, BOSS_BARRAGE_FIELDS)

void BossAttackBarrage::WriteParams(JsonManager::Json& json) const { json = params_; }
void BossAttackBarrage::ReadParams(const JsonManager::Json& json) { json.get_to(params_); }

void BossAttackBarrage::DrawImGuiParams() {
#ifdef USE_IMGUI
	ImGui::TextDisabled("共通のダメージは使わない（弾ごとのダメージを使う）");
	ImGui::DragFloat("攻撃時間 (Duration)", &params_.duration, 0.1f, 0.1f, 60.0f, "%.1f 秒");
	ImGui::DragFloat("攻撃中の自機の遠距離の倍率 (Far bonus)", &params_.farBonus, 0.05f, 1.0f, 5.0f, "%.2f 倍");
	if (ImGui::TreeNodeEx("全方位弾幕 (赤)", ImGuiTreeNodeFlags_DefaultOpen)) {
		OmniParams& o = params_.omni;
		ImGui::DragFloat("届く半径 (Radius)", &o.radius, 0.1f, 1.0f, 100.0f, "%.1f m");
		ImGui::DragFloat("発射間隔 (Interval)", &o.spawnInterval, 0.01f, 0.02f, 5.0f, "%.2f 秒");
		ImGui::DragInt("1 回の弾数 (Per spawn)", &o.perSpawn, 1.0f, 1, 64);
		ImGui::DragFloat("回転 (Spin)", &o.spinDeg, 1.0f, -720.0f, 720.0f, "%.0f 度/秒");
		ImGui::DragFloat("弾速 (Speed)", &o.speed, 0.1f, 0.1f, 100.0f, "%.1f m/秒");
		ImGui::DragFloat("弾の大きさ (Size)", &o.size, 0.01f, 0.05f, 5.0f, "%.2f m");
		ImGui::DragFloat("1 発のダメージ (Damage)", &o.damage, 1.0f, 0.0f, 2000.0f, "%.0f");
		ImGui::TreePop();
	}
	if (ImGui::TreeNodeEx("螺旋弾幕 (黄)", ImGuiTreeNodeFlags_DefaultOpen)) {
		SpiralParams& s = params_.spiral;
		ImGui::DragInt("腕の数 (Arms)", &s.arms, 1.0f, 1, 16);
		ImGui::DragFloat("発射間隔 (Interval)", &s.spawnInterval, 0.01f, 0.02f, 5.0f, "%.2f 秒");
		ImGui::DragFloat("回転 (Spin)", &s.spinDeg, 1.0f, -720.0f, 720.0f, "%.0f 度/秒");
		ImGui::DragFloat("弾速 (Speed)", &s.speed, 0.1f, 0.1f, 100.0f, "%.1f m/秒");
		ImGui::DragFloat("弾の大きさ (Size)", &s.size, 0.01f, 0.05f, 5.0f, "%.2f m");
		ImGui::DragFloat("1 発のダメージ (Damage)", &s.damage, 1.0f, 0.0f, 2000.0f, "%.0f");
		ImGui::TreePop();
	}
	if (ImGui::TreeNode("演出")) {
		ImGui::DragFloat("撃ち出す見た目の時間 (Launch)", &params_.launchTime, 0.01f, 0.0f, 2.0f, "%.2f 秒");
		ImGui::TreePop();
	}
	ImGui::Text("弾 %d 個 / 当たった %d 回", static_cast<int>(bullets_.size()), hitCount_);
#endif
}
