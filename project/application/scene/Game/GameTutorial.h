#pragma once
#include "Player/PlayerData.h"
#include "Vector3.h"
#include "Vector4.h"
#include <array>
#include <cstdint>

namespace TuboEngine {
class TextObject;
}
class Player;
class Boss;

// =============================================================================
//  GameTutorial
//  GameScene の中で行うチュートリアル（中身は TutorialScene と同じ）。
//  流れ：タイトル（GameTitle）→ チュートリアル（これ）→ 登場演出（BossIntro）→ 戦闘
//
//  ステップ（この順に1つずつ進める）
//    1. 移動 → 2. 近距離攻撃 → 3. 遠距離攻撃 → 4. 出力の調整 → 5. シールドで防御 → 6. 弱点を攻撃 → 完了
//    ※ 近距離攻撃を止めている間（MeleeFeature.h の kMeleeEnabled = false）は 2 を飛ばす
//
//  ・キャラクター・カメラ・レティクルは GameScene のものをそのまま使う。ここはステップの進行と文字だけ。
//  ・ボスは自分では攻撃を選ばず、5・6 のステップだけ全方位爆撃をくり返す（GameScene が SetAutoAttack(false) にしておく）。
//    ボスの速さ・倒れない設定（SetSpeedScale / SetHpFloor）は GameScene が入れる。
//  ・当たったことは GameScene から教えてもらう（NotifyRangedHit / NotifyPlayerHit）。
//  ・完了の表示中に決定（Enter / A / START）すると IsFinished() が true → GameScene が登場演出へ進める。
//  ・Enter キーはどのステップでも「次へ」として使える（仮）。
//  ・ESC キー（パッドは BACK）でチュートリアルを飛ばせる。IsFinished() が true になり、GameScene が登場演出へ進める
//    （IsSkipped() で飛ばしたかどうかがわかる）。画面の右上に「ESC でスキップ」（tutorial_skip）を出す。
//  ・文字は Resources/Text/Game.json の tutorial_label / step_<id>_title / step_<id>_body / hint / complete_*
//    （TextManager の ImGui で位置・色・文言を調整して Save できる）。
// =============================================================================
class GameTutorial {
public:
	// ステップ（この順に進む）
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

	void Initialize(Player* player, Boss* boss);

	// 最初のステップから始める / やめる（文字を隠す）
	void Start();
	void Stop();

	// 毎フレーム呼ぶ（止めている間も呼んで、文字を隠しておく）。
	// acceptInput = false の間（暗転中など）は進行・決定を受け付けない
	void Update(float deltaTime, bool acceptInput);

	// ビームがボスに当たった（1 発につき 1 回）。core: 背中のコアに当たった / bossRecovering: ボスが硬直中だった
	void NotifyRangedHit(bool core, bool bossRecovering);
	// ボスの攻撃が自機に当たった。shieldAbsorbedAll: シールドだけで受けきった
	void NotifyPlayerHit(bool shieldAbsorbedAll);

	bool IsActive() const { return active_; }
	// 完了の表示中に決定した（GameScene が登場演出へ進める）
	bool IsFinished() const { return active_ && finished_; }
	// ESC で飛ばした
	bool IsSkipped() const { return skipped_; }
	int GetStep() const { return step_; }

	// ImGui（GameScene の「Game」ウィンドウの中で呼ぶ）
	void DrawImGui();

private:
	void EnterStep(int step);
	// 次（direction = +1）/ 前（-1）のステップ。近距離攻撃を止めている間は飛ばす
	static int NextStep(int step, int direction);
	bool IsStepCompleted(int step) const;
	// 本物の判定があるステップか（無いステップでは「Enter で次へ」を表示する）
	static bool HasRealCheck(int step);
	static bool IsBossAttackStep(int step) { return step == kStepShieldGuard || step == kStepCoreAttack; }
	// 判定用の値を集める（移動した距離など）
	void UpdateStepProgress();
	// 防御・弱点のステップでは全方位爆撃をくり返す
	void UpdateBossForStep(float deltaTime);

	// ---- テキスト ----
	void RefreshTextRefs();
	void UpdateTextVisual();

private:
	Player* player_ = nullptr;
	Boss* boss_ = nullptr;

	bool active_ = false;
	bool finished_ = false;
	bool skipped_ = false; // ESC で飛ばした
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
	TextRef skip_;          // 「ESC でスキップ」
	TextRef hint_;          // 「Enter で次へ」
	TextRef completeTitle_; // 完了
	TextRef completeBody_;
	uint32_t textRevision_ = 0;
	bool textRefsLoaded_ = false;
};
