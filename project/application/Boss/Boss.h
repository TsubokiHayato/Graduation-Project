#pragma once
#include "Object3d.h"
#include "Vector3.h"
#include "Vector4.h"
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "BossHPGauge.h"

namespace TuboEngine {
class Camera;
}
class BossAttackState;
class BossAttackOmniBomb;
class BossAttackLockOnBeam;
class BossAttackBarrage;
class BossAttackSweep;
class MechModel;
class BossFxRenderer;

// =============================================================================
//  Boss
//  見た目は機体モデル（Resources/Models/mech_boss、MechModel）。攻撃の段階に合わせてアニメーションを切り替える。
//  当たり判定やカメラの注視に使う位置は、今までどおり非表示の object_（block）が持つ。
//  仕様書「4. ボス」のボス本体。
//  見た目のオブジェクト（block）を持ち、攻撃の選択と攻撃ステートの切り替えを行う。
//  各攻撃の動き（予兆 → 攻撃 → 硬直）は BossAttackState の派生クラスに分けている。
//
//  実装済みの攻撃： 全方位爆撃（BossAttackOmniBomb）、ロックオンビーム（BossAttackLockOnBeam）、
//                   二重弾幕（BossAttackBarrage）、近接薙ぎ払い（BossAttackSweep）
// =============================================================================
class Boss {

public:

	// 攻撃が自機に当たったときに呼ばれる（引数はダメージ）。シールド軽減は受け取る側で行う
	using HitCallback = std::function<void(float damage)>;

	// 攻撃の種類（RequestAttack で指定する）
	enum class AttackType { OmniBomb, LockOnBeam, Barrage, Sweep };

public:

	Boss();

	~Boss();

	//オブジェクト・ステートの生成、ステート関連変数の初期化を行う
	void Initialize(TuboEngine::Camera* camera, const TuboEngine::Math::Vector3& center);

	//オブジェクト・ステートの更新
	void Update(float deltaTime);

	//オブジェクトの描画
	void Draw();

	// UIの描画
	void DrawUI();

	// 攻撃のエフェクト（危険範囲・ビーム・弾など）の描画。3D オブジェクトの後に呼ぶ（シーンの ParticleDraw で）
	void DrawEffects();

	//行動サイクルの表示、各ステートのパラメータ調節
	void DrawImGui();

	// ---- シーンから渡す情報 ----

	// 自機の位置と大きさ（当たり判定用）。毎フレーム Update の前に渡す
	void SetTarget(const TuboEngine::Math::Vector3& position, float radius) {
		targetPosition_ = position;
		targetRadius_ = radius;
	}

	//接触時の処理を設定
	void SetHitCallback(HitCallback callback) { onHit_ = std::move(callback); }

	//ステージの広さを設定
	void SetStageRadius(float radius) { stageRadius_ = radius; }

	// チュートリアル時の速度倍率（1 未満でゆっくり）
	void SetSpeedScale(float scale) { speedScale_ = scale; }
	float GetSpeedScale() const { return speedScale_; }

	// ---- 外からの行動の指示（チュートリアルなど） ----

	// false にすると、攻撃が終わったあと次の攻撃を自分で選ばず待機する（RequestAttack を待つ）
	void SetAutoAttack(bool enabled) { autoAttack_ = enabled; }
	bool IsAutoAttack() const { return autoAttack_; }

	// 指定した攻撃を出す。待機中ならすぐ、攻撃中なら今の攻撃が終わってから始める
	void RequestAttack(AttackType type);

	// 今の攻撃を打ち切って待機に戻す（予約していた攻撃も取り消す）
	void StopAttack();

	// 待機中か（攻撃していない）
	bool IsIdle() const { return currentAttack_ == nullptr; }

	// 硬直中か（攻撃のあとの隙）
	bool IsRecovering() const;

	// 自機の遠距離攻撃の倍率（二重弾幕の攻撃中は 1.5 倍。企画書 3-4）
	float GetFarAttackBonus() const;

	// ---- 機体モデルを外から動かす（登場演出など。攻撃していない間だけ効く） ----

	// 機体モデルが読めたか（false のときは block で表示している）
	bool HasModel() const { return model_ != nullptr; }

	// 待機中に Idle の代わりに再生するアニメーション（speed 0 でその姿勢のまま止める）
	void SetModelOverride(const std::string& clip, float blendTime, bool loop, float speed);

	// SetModelOverride をやめて Idle に戻す
	void ClearModelOverride(float blendTime);

	// 発光部品（目・コア・排気）の明るさの倍率（1 で通常）
	void SetModelGlow(float scale) { modelGlowScale_ = scale; }

	// ---- 攻撃ステートから使う操作 ----

	// 予備動作によるY軸の移動などで使用
	void SetHeight(float height) { height_ = height; } 
	float GetHeight() const { return height_; }

	//攻撃時の警告色への設定などで使用
	void SetColor(const TuboEngine::Math::Vector4& color) { color_ = color; }

	// ボスの向きを「ボスの周りの角度」で設定する（X軸 +方向が 0、Z軸 +方向が π/2）
	void SetFacingAngle(float angle);
	float GetFacingAngle() const;

	// 自機の方へ向きを変える。旋回速度の上限より速くは回らない
	void TurnTowardTarget(float deltaTime);

	void NotifyHitTarget(float damage) {
		if (onHit_) {
			onHit_(damage);
		}
	}

	// ---- 取得 ----

	const TuboEngine::Math::Vector3& GetCenter() const { return center_; }

	const TuboEngine::Math::Vector3& GetTargetPosition() const { return targetPosition_; }

	float GetTargetRadius() const { return targetRadius_; }

	float GetStageRadius() const { return stageRadius_; }

	float GetYaw() const { return yaw_; }

	// 機体モデルの部位（ノード）のワールド位置。モデルが無いときは、ボスの向きを基準にした fallback（右, 上, 前）の位置
	TuboEngine::Math::Vector3 GetModelNodePosition(const std::string& node, const TuboEngine::Math::Vector3& fallback) const;

	// ボスの前方向（XZ、長さ 1）
	TuboEngine::Math::Vector3 GetForward() const;

	TuboEngine::Object3d* GetObject3d() const { return object_.get(); }

private:

	// 次の攻撃ステートの選出。現状は初期化時の登録順を繰り返す。
	void SelectNextAttack();

	// 攻撃ステートの切り替え。
	void ChangeAttack(BossAttackState* next);

	// 攻撃の種類から攻撃ステートを取得
	BossAttackState* GetAttack(AttackType type) const;

	//座標・回転・色の適用
	void ApplyObjectTransform();

	// 機体モデル：攻撃の段階に合わせてアニメーションを選び、位置・向き・色を反映する
	void UpdateModel(float deltaTime);

private:

	// ボスのオブジェクト（位置の基準。モデルが読めたときは描画しない）
	std::unique_ptr<TuboEngine::Object3d> object_;

	// 機体モデル（読めなかったときは nullptr で、object_ を描く）
	std::unique_ptr<MechModel> model_;
	float modelTintStrength_ = 0.6f; // 攻撃ステートの色（警告色など）をモデルにどれだけ乗せるか
	float modelBlendTime_ = 0.15f;   // アニメーションを切り替えるときに混ぜる時間（秒）
	float modelAttackGlow_ = 1.5f;   // 予兆で目・排気口をどれだけ明るくするか（予兆の終わりで 1 + この値倍）

	// SetModelOverride（空なら Idle）
	std::string modelOverrideClip_;
	float modelOverrideBlend_ = 0.15f;
	bool modelOverrideLoop_ = true;
	float modelOverrideSpeed_ = 1.0f;
	float modelGlowScale_ = 1.0f;

	TuboEngine::Math::Vector3 center_ = {0.0f, 0.0f, 0.0f};      // ステージ中央（ボスの基準位置）

	float baseHeight_ = 4.0f;                                    // object_ の高さ（カメラの注視点。モデルの背中のコアの高さ 4m）

	float height_ = 0.0f;                                        // 基準からの上昇量

	float yaw_ = 0.0f;                                           // 向き（Object3d の Y 回転）

	TuboEngine::Math::Vector4 color_ = {1.0f, 1.0f, 1.0f, 1.0f}; // 色

	// 攻撃の一覧（この順にくり返す）
	std::vector<BossAttackState*> attacks_;

	//現在の攻撃ステート
	BossAttackState* currentAttack_ = nullptr;

	// 攻撃ステート（各攻撃は使い回し、Enter で初期化する）
	std::unique_ptr<BossAttackOmniBomb> omniBomb_;

	std::unique_ptr<BossAttackLockOnBeam> lockOnBeam_;

	std::unique_ptr<BossAttackBarrage> barrage_;

	std::unique_ptr<BossAttackSweep> sweep_;

	//攻撃ステートの予約番号
	size_t nextAttackIndex_ = 0;

	// 自機の情報
	TuboEngine::Math::Vector3 targetPosition_ = {0.0f, 0.0f, 0.0f};

	float targetRadius_ = 0.5f;

	HitCallback onHit_;

	float stageRadius_ = 20.0f;

	float speedScale_ = 1.0f;

	float turnSpeed_ = 1.2f; // 旋回速度（自機の方へ向きを変える速さの上限、ラジアン/秒）

	// false なら攻撃が終わったら待機する（SetAutoAttack）
	bool autoAttack_ = true;

	// RequestAttack で予約された攻撃（nullptr なら予約なし）
	BossAttackState* requestedAttack_ = nullptr;

	// デバッグ
	int deForcedAttackIndex_ = -1; //-1 以外ならその攻撃だけを出す

	bool dePaused_ = false;

	bool deDrawLines_ = false; // 判定の範囲をラインで出す（デバッグ用）

	// 攻撃のエフェクト
	std::unique_ptr<BossFxRenderer> fx_;
	bool deDrawFx_ = true;
	float fxTime_ = 0.0f; // エフェクトの点滅・流れ用の時間


	// ---- UI ----
	// ボスHPゲージ
	std::unique_ptr<BossHPGauge> hpGauge_;
};
