#pragma once
#include "Object3d.h"
#include "Vector3.h"
#include "Vector4.h"
#include "JsonManager.h"
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "HPGauge.h"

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

	// 自機の攻撃が当たる部位（くらい判定）
	//   Body：胴体（縦のカプセル）。正面から撃つとコアの手前でここに当たる
	//   Core：背中のコア（球）。背後から撃つとここに当たる（弱点）
	enum class HurtPart { None, Body, Core };

	// 線分（ビームなど）がボスに当たった結果
	struct RayHit {
		HurtPart part = HurtPart::None;
		TuboEngine::Math::Vector3 point{}; // 最初に当たった位置
		TuboEngine::Math::Vector3 normal{}; // 当たった面の向き（外向き、長さ 1。弾いた火花の向き）
		float distance = 0.0f;              // 線分の始点から当たった位置までの距離
		bool IsHit() const { return part != HurtPart::None; }
	};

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

	// ---- パラメータの保存・読み込み（Resources/BossAttack.json）----
	//   "boss"：ボス全体（旋回速度・HP・見た目・くらい判定・被弾リアクション）、ほかは攻撃ごと
	// Initialize で読む。ファイルが無ければコードの値のまま
	bool LoadAttackParams();
	bool SaveAttackParams() const;
	// すべて（ボス全体と攻撃）をコードの値に戻す
	void ResetAttackParams();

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

	// ---- HP ----

	// HP を最大に戻す（ゲージも満タンへ）
	void ResetHp();

	float GetHp() const { return hp_; }
	float GetMaxHp() const { return maxHp_; }
	// HP の割合（0〜1。ゲージに渡す）
	float GetHpRatio() const { return maxHp_ > 0.0f ? hp_ / maxHp_ : 0.0f; }
	// 倒された（HP が 0）
	bool IsDefeated() const { return hp_ <= 0.0f; }

	// HP をこれより下げない（チュートリアルで倒れないように 1 など。0 で普通に倒れる）
	void SetHpFloor(float floor) { hpFloor_ = floor; }

	// ---- 自機の攻撃を受ける ----

	// 線分 start → end が最初に当たる部位（胴体かコア）。当たらなければ part = None
	RayHit RaycastHurt(const TuboEngine::Math::Vector3& start, const TuboEngine::Math::Vector3& end) const;

	// 攻撃が当たった。direction は攻撃の進む向き。damage だけ HP が減る（胴体で弾いたときは 0 を渡す）
	//   Core：効いた。白く光る・攻撃の向きへのけぞって揺れる・火花・コアが強く光る
	//   Body：装甲で弾いた（効いていない）。のけぞらず、装甲が青白くきらめき、火花が反射の向きへ散り、目が光ってにらむ
	void ReceiveHit(float damage, const RayHit& hit, const TuboEngine::Math::Vector3& direction);

	// ビームが当たり続けている位置（当たっている間、Update の後に毎フレーム呼ぶ）。direction はビームの進む向き
	//   Core：当たっている所が赤く光って火花。Body：弾かれたビームの筋と青白い火花が反射の向きへ散る
	void SetBeamContact(const RayHit& hit, const TuboEngine::Math::Vector3& direction);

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

	// 攻撃の調整（ImGui）：保存ボタンと、ボス全体のパラメータ、攻撃ごとのタブ（出してみる・くり返す・パラメータ）
	void DrawAttackTuningImGui();

	// ボス全体のパラメータ（攻撃ごとでないもの）の JSON
	TuboEngine::JsonManager::Json BossParamsToJson() const;
	void BossParamsFromJson(const TuboEngine::JsonManager::Json& json);

	//座標・回転・色の適用
	void ApplyObjectTransform();

	// 機体モデル：攻撃の段階に合わせてアニメーションを選び、位置・向き・色を反映する
	void UpdateModel(float deltaTime);

	// 被弾のリアクション（揺れ・光・火花）を進める
	void UpdateHitReaction(float deltaTime);

	// 被弾の火花・光を積む（DrawEffects から）
	void DrawHitFx();

	// 火花を出す
	//   direction の向きへ、spread のばらつき（0 でまっすぐ）と upBias の上向きを足して飛ばす
	void SpawnSparks(const TuboEngine::Math::Vector3& point, const TuboEngine::Math::Vector3& direction, int count, float speedScale, bool core,
	                 float spread, float upBias);

	// 被弾の色（コアの白い光・装甲のきらめき）を base に掛ける
	TuboEngine::Math::Vector4 ApplyHitTint(const TuboEngine::Math::Vector4& base) const;

	// 弾いた向き（direction を当たった面で反射。長さ 1）
	static TuboEngine::Math::Vector3 Reflect(const TuboEngine::Math::Vector3& direction, const TuboEngine::Math::Vector3& normal);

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

	std::string deAttackParamMessage_; // 保存・読み込みの結果（ImGui）

	TuboEngine::JsonManager::Json bossParamDefaults_; // ボス全体のパラメータの初期値（コードの値）

	bool deDrawLines_ = false; // 判定の範囲をラインで出す（デバッグ用）

	// ---- くらい判定（自機の攻撃が当たる形）----
	struct HurtParams {
		float bodyRadius = 1.4f;     // 胴体のカプセルの太さ（Body ノードを通る縦の軸から）
		float bodyBottom = -0.4f;    // カプセルの下端（Body ノードからの高さ）
		float bodyTop = 3.0f;        // カプセルの上端（Body ノードからの高さ。頭まで）
		float coreRadius = 0.8f;     // 背中のコアの球の大きさ
	};
	HurtParams hurt_{};

	// ---- 被弾のリアクション ----
	struct HitReactionParams {
		float flashTime = 0.15f;                                        // 白く光る時間（秒）
		TuboEngine::Math::Vector4 flashColor = {2.2f, 2.0f, 1.8f, 1.0f}; // 光ったときの色（白より明るく）
		float shakeTime = 0.35f;                                        // 揺れる時間
		float shakeAmount = 0.12f;                                      // 揺れの大きさ（m）
		float shakeFreq = 38.0f;                                        // 揺れの速さ
		float knockback = 0.35f;                                        // のけぞる距離（攻撃の向きへ。m）
		float coreScale = 1.8f;                                         // コアに当たったときの揺れ・のけぞり・火花の倍率
		float coreGlowPeak = 5.0f;                                      // コアに当たったときのコアの明るさ
		float coreGlowTime = 0.6f;                                      // コアの光が戻るまで
		int sparkCount = 10;                                            // 当たった瞬間の火花の数（コアは coreScale 倍）
		float sparkSpeed = 9.0f;                                        // 火花の速さ（m/秒）
		float sparkLife = 0.4f;                                         // 火花の寿命
		float sparkGravity = 14.0f;
		float sparkLength = 0.35f;                                      // 火花の筋の長さ（速さ 1 m/秒あたり × この秒数）
		float impactRadius = 1.6f;                                      // 当たった瞬間の光の玉の大きさ
		float impactTime = 0.18f;
		float contactRadius = 0.7f;                                     // 当たり続けている所の光
		float contactSparkRate = 30.0f;                                 // 当たり続けている所の火花（個/秒）

		// ---- 装甲で弾いた（胴体に当たった。効いていない）----
		float glintTime = 0.1f;                                         // 装甲がきらめく時間
		TuboEngine::Math::Vector4 glintColor = {1.1f, 1.25f, 1.5f, 1.0f}; // きらめく色（青白く、少しだけ）
		float eyeGlow = 2.5f;                                           // 目が光ってにらむ明るさ（上乗せ）
		float eyeTime = 0.6f;                                           // 目の光が戻るまで
		int deflectSparkCount = 16;                                     // 弾いた瞬間の火花の数
		float deflectSparkSpeed = 1.5f;                                 // 弾いた火花の速さ（sparkSpeed の倍率）
		float deflectSpread = 0.45f;                                    // 弾いた火花のばらつき（反射の向きのまわり）
		int deflectStrands = 3;                                         // 当たり続けている間の、弾かれたビームの筋の数
		float deflectStrandLength = 2.5f;                               // 弾かれたビームの筋の長さ
		float deflectStrandWidth = 0.12f;
	};
	HitReactionParams react_{};

	float flashTimer_ = 0.0f;
	float shakeTimer_ = 0.0f;
	float shakeStrength_ = 1.0f;                                         // 今の揺れの倍率（コアなら coreScale）
	float coreGlowTimer_ = 0.0f;
	float glintTimer_ = 0.0f;                                            // 装甲のきらめき（弾いた）
	float eyeTimer_ = 0.0f;                                              // 目が光ってにらむ（弾いた）
	TuboEngine::Math::Vector3 knockDir_ = {0.0f, 0.0f, 0.0f};
	TuboEngine::Math::Vector3 reactOffset_ = {0.0f, 0.0f, 0.0f};        // 揺れ・のけぞりで機体をずらす量

	struct Spark {
		TuboEngine::Math::Vector3 position;
		TuboEngine::Math::Vector3 velocity;
		float life;
		float maxLife;
		bool core;
	};
	std::vector<Spark> sparks_;
	struct Impact {
		TuboEngine::Math::Vector3 position;
		float time;
		bool core;
	};
	std::vector<Impact> impacts_;
	bool hasContact_ = false;                                            // 今フレーム、ビームが当たり続けている
	TuboEngine::Math::Vector3 contactPoint_ = {0.0f, 0.0f, 0.0f};
	HurtPart contactPart_ = HurtPart::None;
	TuboEngine::Math::Vector3 contactReflect_ = {0.0f, 1.0f, 0.0f};    // 胴体で弾かれたビームの向き
	float contactSparkAccum_ = 0.0f;
	uint32_t randomState_ = 0x9E3779B9u;                                 // 火花の向きの乱数

	// HP
	float maxHp_ = 2000.0f; // 最大 HP（遠距離ビームは出力 100% でコアに 1 発 184）
	float hp_ = 2000.0f;
	float hpFloor_ = 0.0f;   // これより下げない（SetHpFloor）

	// 被弾の記録（ImGui）
	int deHitCount_ = 0;
	int deCoreHitCount_ = 0;
	int deDeflectCount_ = 0;
	float deDamageTotal_ = 0.0f;
	float deLastDamage_ = 0.0f;
	bool deDrawHurt_ = false; // くらい判定の形をラインで出す

	// 攻撃のエフェクト
	std::unique_ptr<BossFxRenderer> fx_;
	bool deDrawFx_ = true;
	float fxTime_ = 0.0f; // エフェクトの点滅・流れ用の時間


	// ---- UI ----
	// ボスHPゲージ
	std::unique_ptr<HPGauge> hpGauge_;

	// HPゲージのデバッグ
	float deTestDamage_ = 100.0f;

	// HP関連のImGui
	void DrawImGuiHP();
};
