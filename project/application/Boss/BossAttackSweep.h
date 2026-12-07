#pragma once
#include "BossAttackState.h"

// =============================================================================
//  BossAttackSweep（近接薙ぎ払い）
//  エフェクト（DrawFx）：
//    予兆 ：扇形の危険範囲が満ちていく（全方位爆撃と同じ見せ方）。腕に光が溜まる
//    攻撃 ：腕の通った跡が光の帯で残る（機体モデルの腕と同じく、扇の右端 → 左端へ振る）。地面の扇が光る
//    硬直 ：軌跡が消えていく
//  予兆 ：腕を大きく振りかぶる。ボスは旋回速度の上限つきで自機の方へ向きを変え続ける
//         ボス前方の扇形（＝実際の判定範囲）を赤く警告表示
//  攻撃 ：向きを固定して腕を振り抜く。振っている間に扇形の中にいたら1回だけダメージ
//  硬直 ：中程度
//
//  当たり判定（4-7）：距離 ≤ 扇の半径、かつボスの向きとの角度差 ≤ 扇の角度の半分
//  回避：離れる（扇の半径の外）、背後へ回る（旋回が追いつかない速さで回り込む）、シールドで受ける
// =============================================================================
class BossAttackSweep : public BossAttackState {
public:
	// 近接薙ぎ払いの固有パラメータ（すべて要調整）
	struct Params {
		float radius = 7.0f;     // 扇の半径（最小距離より大きく、ステージ半径より小さく）
		float angleDeg = 120.0f; // 扇の角度（度）
		// --- 演出 ---
		float swingTime = 0.3f;   // 腕を振り抜く時間（秒）。この間が判定の出ている時間
		float windUpDeg = 40.0f;  // 振りかぶりで扇の端からさらに後ろへ引く角度（度）
		// --- エフェクト ---
		float trailHeight = 2.2f;    // 腕の軌跡（光の帯）の高さ
		float trailInner = 2.0f;     // 軌跡の内側の半径
		float trailFadeTime = 0.6f;  // 振り抜いてから軌跡が消えるまで（秒。硬直の頭）
	};

public:
	BossAttackSweep();

	const char* GetName() const override { return "近接薙ぎ払い (Sweep)"; }
	const char* GetJsonKey() const override { return "sweep"; }
	void DrawLines(const Boss& boss) const override;
	void DrawFx(const Boss& boss, BossFxRenderer& fx) const override;

	Params& GetParams() { return params_; }
	bool GetLastHitResult() const { return lastHitResult_; }

protected:
	void OnEnter(Boss& boss) override;
	void OnStepEnter(Boss& boss, Step step) override;
	void UpdateTelegraph(Boss& boss, float t) override;
	void UpdateAttack(Boss& boss, float t) override;
	void UpdateRecovery(Boss& boss, float t) override;
	void OnExit(Boss& boss) override;
	float GetAttackDuration() const override { return params_.swingTime; }
	void DrawImGuiParams() override;
	void WriteParams(TuboEngine::JsonManager::Json& json) const override;
	void ReadParams(const TuboEngine::JsonManager::Json& json) override;

private:
	// 当たり判定（4-7）
	bool IsHit(const Boss& boss) const;
	// 腕の角度（ボスの向きからのずれ、ラジアン）
	float ArmOffset() const;
	// 扇形の輪郭を描く
	void DrawFan(const Boss& boss, float facing, float radius, const TuboEngine::Math::Vector4& color) const;

	Params params_;
	bool hasHit_ = false;
	bool lastHitResult_ = false;
};
