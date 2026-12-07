#pragma once
#include "IScene.h"
#include "Camera.h"
#include "UniversalCamera.h"
#include "Object3d.h"
#include "Player/Player.h"
#include "Player/PlayerBooster.h"
#include "Player/PlayerMech.h"
#include "../../Boss/Boss.h"
#include "ui/Reticle.h"
#include "FadeScreen.h"
#include "Vector4.h"
#include <array>
#include <cstdint>
#include <memory>

namespace TuboEngine {
class TextObject;
}

// =============================================================================
//  TutorialScene
//  チュートリアル。次の順に1つずつ進める。
//    1. 移動 → 2. 近距離攻撃 → 3. 遠距離攻撃 → 4. 出力の調整
//    ※ 近距離攻撃を止めている間（MeleeFeature.h の kMeleeEnabled = false）は 2 を飛ばして 5 ステップ。
//       Resources/Text/Tutorial.json の「STEP n / 5」はこの並び。近距離を戻すときは「/ 6」の番号に戻す
//    → 5. ボスの全方位爆撃をシールドで防御 → 6. ボスの硬直中に弱点（背中のコア）を攻撃 → 完了
//
//  ・キャラクター・装備・カメラ・レティクルは GameScene と同じものを使う（操作も GameScene と同じ）。
//  ・ボスは自分では攻撃を選ばず（Boss::SetAutoAttack(false)）、5・6 のステップだけ全方位爆撃をくり返す。
//    チュートリアル中はボスの動きをゆっくりにする（Boss::SetSpeedScale）。
//  ・チュートリアルでは自機は倒れない（HP は 1 より下がらない）。
//  ・ステップの達成の判定は IsStepCompleted に1か所にまとめている。
//      移動 / 出力の調整 / シールドで防御 … 本物の判定
//      近距離攻撃 / 遠距離攻撃 / 弱点を攻撃 … 攻撃の当たり判定・ボスの HP がまだ無いので、Enter キーで仮に判定
//    Enter キーはどのステップでも「次へ」として使える（スライダー未接続のときなどの逃げ道。仮）。
//  ・表示するテキストはすべて Resources/Text/Tutorial.json（TextManager のレイアウト）にある。
//    ステップのテキストの name は「step_<id>_title」「step_<id>_body」（id は kStepIds）。
//    位置・色・文言は TextManager の ImGui パネルで調整して Save できる。
// =============================================================================
class TutorialScene : public IScene {
public:
	void Initialize() override;
	void Update() override;
	void Finalize() override;
	void Object3DDraw() override;
	void SpriteDraw() override;
	void ImGuiDraw() override;
	void ParticleDraw() override;
	TuboEngine::Camera* GetMainCamera() const override { return camera_->GetCamera(); }

private:
	// チュートリアルのステップ（この順に進む）
	enum Step {
		kStepMove = 0,    // 移動
		kStepMelee,       // 近距離攻撃
		kStepRanged,      // 遠距離攻撃
		kStepPowerLever,  // 出力の調整
		kStepShieldGuard, // 全方位爆撃をシールドで防御
		kStepCoreAttack,  // 硬直中に弱点を攻撃
		kStepCount,
		kStepComplete = kStepCount, // すべて終わった（完了の表示）
	};

	// ---- 進行 ----
	// ステップを始める（判定用の値の記録・ボスへの指示）
	void EnterStep(int step);
	// 次（direction = +1）/ 前（-1）のステップ。近距離攻撃を止めている間は STEP「近距離攻撃」を飛ばす（MeleeFeature.h）
	static int NextStep(int step, int direction);
	// ステップを達成したか
	bool IsStepCompleted(int step) const;
	// 本物の判定があるステップか（無いステップでは「Enter で次へ」を表示する）
	static bool HasRealCheck(int step);
	// 判定用の値を毎フレーム集める（移動した距離など）
	void UpdateStepProgress();
	// ステップ中のボスの動き（防御・弱点のステップでは全方位爆撃をくり返す）
	void UpdateBossForStep(float dt);
	// ボスの攻撃を出すステップか
	static bool IsBossAttackStep(int step) { return step == kStepShieldGuard || step == kStepCoreAttack; }

	// ---- キャラクター（GameScene と同じ） ----
	void UpdateCharacters(float dt);
	// プレイヤーをステージの円の内側に収める
	void ClampPlayerToStage();
	// ボスの攻撃が当たったとき（シールドで軽減。チュートリアルでは倒れない）
	void OnBossHit(float damage);

	// ---- テキスト ----
	// TextManager から名前でテキストを取り直す（レイアウトを読み込み直したときも呼ぶ）
	void RefreshTextRefs();
	// 今のステップのテキストだけを表示する（切り替わった直後はフェードイン）
	void UpdateTextVisual();

	// ---- 終了 ----
	// フェードアウトして戦闘へ（GameScene をボスの登場演出から始める）
	void GoToBattle();

private:
	// ---- カメラ / 地形 / キャラクター（GameScene と同じ） ----
	std::unique_ptr<TuboEngine::UniversalCamera> camera_;
	std::unique_ptr<TuboEngine::Object3d> terrain_;
	std::unique_ptr<Player> player_;
	std::unique_ptr<PlayerBooster> booster_;
	PlayerMech playerMech_; // プレイヤー機の見た目（読めたら block の代わりに描く）
	std::unique_ptr<Boss> boss_;
	Reticle reticle_;
	float lockOnAimHeight_ = 0.0f;

	float stageRadius_ = 20.0f;
	float playerRadius_ = 1.0f;

	// ---- 進行 ----
	int step_ = kStepMove;
	float stepTimer_ = 0.0f; // ステップが始まってからの時間（テキストのフェードイン用）

	// 移動：ステップが始まってから動いた距離（XZ）
	float movedDistance_ = 0.0f;
	TuboEngine::Math::Vector3 lastPlayerPos_ = {0.0f, 0.0f, 0.0f};
	// 出力の調整：ステップが始まったときの配分と、そこから変えた量（4 部位の差の合計）
	PlayerEnergyData energyAtStepStart_{};
	float energyChanged_ = 0.0f;
	// シールドで防御：全方位爆撃をシールドだけで受けきった
	bool shieldGuarded_ = false;
	// 遠距離攻撃：ビームがボスに当たった
	bool rangedHit_ = false;
	// 弱点：ボスの硬直中に、背中のコアへビームが当たった
	bool coreHitInRecovery_ = false;
	// ボスが待機に戻ってから次の攻撃までの時間
	float bossIdleTimer_ = 0.0f;

	// ---- テキスト（TextManager 所有。ここは参照用の生ポインタ） ----
	struct TextRef {
		TuboEngine::TextObject* text = nullptr;
		TuboEngine::Math::Vector4 baseColor = {1.0f, 1.0f, 1.0f, 1.0f}; // JSON の色（アルファの基準）
	};
	std::array<TextRef, kStepCount> stepTitles_{};
	std::array<TextRef, kStepCount> stepBodies_{};
	TextRef label_;         // 「TUTORIAL」
	TextRef hint_;          // 「Enter で次へ」
	TextRef completeTitle_; // 完了
	TextRef completeBody_;
	uint32_t textRevision_ = 0;

	// ---- シーン遷移 ----
	std::unique_ptr<FadeScreen> fadeScreen_; // 入場フェードイン＋退場フェードアウト
	int pendingScene_ = -1;                  // フェードアウト完了後に切り替える先(-1=無し)
};
