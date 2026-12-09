#pragma once
#include "Mech/MechModel.h"
#include "PlayerData.h"
#include "Vector3.h"
#include <string>

namespace TuboEngine {
class Camera;
}

// =============================================================================
//  PlayerMech
//  プレイヤー機の見た目（Resources/Models/mech_player、MechModel）。
//  動きや当たり判定は今までどおり Player（block）が持ち、ここは見た目だけを担当する。
//
//  ・移動の向き（機体の向きから見た前後左右）で Move_Forward / Back / Left / Right、止まっていれば Idle
//  ・PlayAttackNear / PlayAttackFar で攻撃のアニメーションを 1 回再生（終わったら移動の動きに戻る）
//  ・発光部品の明るさを出力配分に合わせる（三面図のメモ「発光は配分値に合わせてエンジン側で強さを変える」）
//      Glow_Shield = シールド / Glow_Near = 近距離 / Glow_Far = 遠距離 / Glow_Booster = ブースター
// =============================================================================
class PlayerMech {
public:
	// 背中の噴射口 2 基の位置（Player の中心＝箱の中心から見たオフセット。PlayerBooster::SetMountOffset 用）
	static constexpr TuboEngine::Math::Vector3 kBoosterMountRight = {0.28f, 0.06f, -0.62f};
	static constexpr TuboEngine::Math::Vector3 kBoosterMountLeft = {-0.28f, 0.06f, -0.62f};

	// 読めなければ false（そのときは Player の block を描くこと）
	bool Initialize(TuboEngine::Camera* camera);

	// footPosition は機体の真下の地面の位置、yaw は機体の向き（Object3d の Y 回転）
	void Update(float deltaTime, const TuboEngine::Math::Vector3& footPosition, float yaw, const PlayerEnergyData& energy, bool isDashing);
	void Draw();
	void DrawImGui();

	// 攻撃のアニメーション（攻撃の入力・当たり判定ができたら、そこから呼ぶ）
	void PlayAttackNear();
	void PlayAttackFar();

	// 倒された：アニメーションをその場の姿勢で止める（傾き・色は GetModel() の SetPitch / SetTint で GameScene が入れる）
	void SetDefeated(bool defeated) { defeated_ = defeated; }
	// 発光の明るさに掛ける倍率（倒されたときにちらついて消える。通常は 1）
	void SetGlowScale(float scale) { glowScale_ = scale; }

	bool IsLoaded() const { return loaded_; }
	MechModel& GetModel() { return model_; }

private:
	// 移動の向きから、再生するアニメーションを選ぶ
	const char* SelectMoveClip(float yaw) const;

	MechModel model_;
	bool loaded_ = false;

	TuboEngine::Math::Vector3 lastPosition_{0.0f, 0.0f, 0.0f};
	TuboEngine::Math::Vector3 velocity_{0.0f, 0.0f, 0.0f}; // なめらかにした移動の速さ（m/秒）
	bool hasLastPosition_ = false;
	bool attacking_ = false; // 攻撃のアニメーションを再生中
	bool defeated_ = false;  // 倒された（アニメーションを止める）
	float glowScale_ = 1.0f; // 発光の倍率

	// 調整値
	float moveThreshold_ = 1.0f;   // これより遅ければ止まっている（m/秒）
	float velocitySmooth_ = 0.2f;  // 速さのなめらかさ（0〜1、小さいほどゆっくり追う）
	float dashAnimSpeed_ = 1.6f;   // ダッシュ中の移動アニメーションの速さ
	float glowMin_ = 0.2f;         // 出力 0% のときの発光の明るさ
	float glowMax_ = 1.2f;         // 出力 100% のときの発光の明るさ
};
