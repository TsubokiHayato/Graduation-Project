#pragma once
#include "BossAttackState.h"
#include <vector>

// =============================================================================
//  BossAttackBarrage（二重弾幕）
//  企画書 v2「4-4. 攻撃と対処」「4-6. 二重弾幕」
//  予兆（1.5秒）：その場で砲門を展開する。全方位弾幕が届く半径 15m を赤い円で表示する
//  攻撃（10秒） ：2 種類の弾幕を同時に出す
//      全方位弾幕（近寄らせない）  ：0.12 秒ごとに 6 発を全方位へ。発射方向は 45°/秒で回転
//                                    弾速 12m/秒、大きさ 0.6m、半径 15m で消える。1 発 60。赤
//      螺旋弾幕  （立ち止まらせない）：0.42 秒ごとに 3 本の腕から 1 発ずつ。腕は逆向きに 32°/秒で回転
//                                    弾速 9m/秒、大きさ 0.75m、ステージ端まで飛ぶ。1 発 90。黄
//  硬直（3秒）  ：止まる（残った弾は飛ばしきる）
//  対処：半径 15m の外を動き回り、遠距離で撃つ（攻撃中は自機の遠距離攻撃が 1.5 倍。GetFarAttackBonus）
//
//  当たり判定（4-7）：弾ごとに、自機との距離 ≤ 弾の大きさ＋自機の大きさ。当たった弾は消える
//  チュートリアルの速度倍率（Boss::SetSpeedScale）：予兆・硬直・弾の速さは倍率どおり、
//  弾幕の 10 秒はそのまま（企画書 6-2）
//
//  エフェクト（DrawFx）：
//    予兆 ：半径 15m の危険範囲が満ちていく。螺旋弾幕の 3 本の腕の向きを黄色の矢印で出す。肩の砲門が光る
//    攻撃 ：半径 15m の赤い円を出し続ける。全方位弾は赤、螺旋弾は黄の光の玉（尾と足元の影つき）
//           全方位弾は肩の砲門から、螺旋弾は胸から撃ち出す（見た目だけ。判定は中央から）
// =============================================================================
class BossAttackBarrage : public BossAttackState {
public:
	// 全方位弾幕
	struct OmniParams {
		float radius = 15.0f;       // 届く半径（ここで消える）
		float spawnInterval = 0.12f; // 発射間隔（秒）
		int perSpawn = 6;           // 1 回の弾数
		float spinDeg = 45.0f;      // 発射方向の回転（°/秒）
		float speed = 12.0f;        // 弾速
		float size = 0.6f;          // 弾の大きさ（当たり判定の半径）
		float damage = 60.0f;       // 1 発のダメージ
	};
	// 螺旋弾幕
	struct SpiralParams {
		int arms = 3;               // 腕の数
		float spawnInterval = 0.42f; // 発射間隔（秒）
		float spinDeg = -32.0f;     // 腕の回転（°/秒。全方位弾幕と逆向き）
		float speed = 9.0f;         // 弾速
		float size = 0.75f;         // 弾の大きさ（当たり判定の半径）
		float damage = 90.0f;       // 1 発のダメージ
	};
	// 二重弾幕の固有パラメータ（企画書 v2 の初期値）
	struct Params {
		float duration = 10.0f; // 攻撃時間（秒。チュートリアルの速度倍率でも変えない）
		float farBonus = 1.5f;  // 攻撃中の自機の遠距離攻撃の倍率
		OmniParams omni;
		SpiralParams spiral;
		// --- エフェクト ---
		float launchTime = 0.3f; // 弾が砲門・胸から飛ぶ高さまで降りてくる時間（見た目だけ。判定は中央から）
	};

	// 弾の種類
	enum class BulletType { Omni, Spiral };

public:
	BossAttackBarrage();

	const char* GetName() const override { return "二重弾幕 (Barrage)"; }
	const char* GetJsonKey() const override { return "barrage"; }
	void DrawLines(const Boss& boss) const override;
	void DrawFx(const Boss& boss, BossFxRenderer& fx) const override;

	Params& GetParams() { return params_; }
	int GetHitCount() const { return hitCount_; }
	// 攻撃中なら自機の遠距離攻撃の倍率（farBonus）、それ以外は 1
	float GetFarAttackBonus() const { return GetStep() == Step::Attack ? params_.farBonus : 1.0f; }

protected:
	void OnEnter(Boss& boss) override;
	void OnStepEnter(Boss& boss, Step step) override;
	void UpdateTelegraph(Boss& boss, float t) override;
	void UpdateAttack(Boss& boss, float t) override;
	void UpdateRecovery(Boss& boss, float t) override;
	void OnExit(Boss& boss) override;
	// 弾幕の 10 秒は速度倍率で伸ばさない（Update には倍率を掛けた時間が来るので、その分だけ縮めておく）
	float GetAttackDuration() const override { return params_.duration * durationScale_; }
	void DrawImGuiParams() override;
	void WriteParams(TuboEngine::JsonManager::Json& json) const override;
	void ReadParams(const TuboEngine::JsonManager::Json& json) override;

private:
	struct Bullet {
		TuboEngine::Math::Vector3 position;
		TuboEngine::Math::Vector3 velocity;
		BulletType type = BulletType::Omni;
		float age = 0.0f; // 撃ってからの時間
	};

	// 経過時間に合わせて弾を出す
	void Spawn(const Boss& boss);
	void SpawnBullet(const Boss& boss, BulletType type, float angle);
	void UpdateBullets(Boss& boss);

	Params params_;
	std::vector<Bullet> bullets_;
	float baseAngle_ = 0.0f;     // 攻撃開始時のボスの向き（弾の向きの基準）
	float omniTimer_ = 0.0f;     // 次の全方位弾までの時間
	float spiralTimer_ = 0.0f;   // 次の螺旋弾までの時間
	float durationScale_ = 1.0f; // 攻撃開始時の速度倍率
	float stageRadius_ = 20.0f;  // 攻撃開始時に Boss から受け取る
	int hitCount_ = 0;           // 今回の攻撃で当たった弾の数（デバッグ表示）
};
