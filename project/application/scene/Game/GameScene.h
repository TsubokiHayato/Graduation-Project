#pragma once
#include "IScene.h"
#include "Camera.h"
#include "UniversalCamera.h"
#include "Object3d.h"
#include "Player/Player.h"
#include "Player/PlayerBooster.h"
#include "../../Boss/Boss.h"
#include "BossWarning.h"
#include "BossWarningRenderer.h"
#include "ui/Reticle.h"
#include "Player/Equipment/EquipmentDataJson.h"
#include "../Result/ResultScene.h"
#include "FadeScreen.h"
#include <memory>

// =============================================================================
//  GameScene（統合シーン）
//  メンバー個人シーンの成果を 1 つにまとめたもの。
//   - Tsuboki  : UniversalCamera（追従・ロックオン） / PlayerBooster（背中のノズルと噴射）
//   - Onodera  : Player（エネルギー配分・移動・ダッシュ・HP）
//   - Nagai    : Boss（4 種の攻撃。当たったらシールド配分で軽減してダメージ）
//   - Miyamoto : 地形（terrain）とステージの円形の移動範囲
//   - Satou    : 攻撃予兆（Warning / WarningRenderer）。現状はボス攻撃と未接続のため ImGui から発動
//
//  ゲームループ: 自機の HP が 0 → 敗北 / ボス撃破 → 勝利 で ResultScene へ進み、そこからタイトルへ戻る。
//  確認用に ImGui の「Game」ウィンドウでループを OFF にでき、OFF の間は勝敗が付いてもステージに残る
//  （設定は Resources/GameLoop.json に保存。ImGui の無い Release ビルドでは常に ON）。
// =============================================================================
class GameScene : public IScene {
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
	// プレイヤーをステージの円の内側に収める
	void ClampPlayerToStage();
	// ボスの攻撃が当たったとき（シールド配分で軽減してから HP を減らす）
	void OnBossHit(float damage);
	// 予兆のテスト（Satou）。ボス中心から自機へ向けた形状で発動し、判定が出た瞬間に当たっていればダメージ
	void UpdateWarning(float dt);

	// ---- ゲームループ ----
	// 勝敗を確認し、付いていれば終了処理を始める（ループ OFF のときは何もしない）
	void CheckGameEnd();
	// 勝敗を確定して、少し待ってからフェードアウト → ResultScene へ進む
	void FinishGame(ResultScene::Outcome outcome);
	// 終了待ち → フェードアウト → シーン切り替え
	void UpdateGameEnd(float dt);
	// ループの ON/OFF を Resources/GameLoop.json から読む / 保存する
	static void LoadLoopSetting();
	static void SaveLoopSetting();

private:
	// ---- カメラ（Tsuboki） ----
	std::unique_ptr<TuboEngine::UniversalCamera> camera_;

	// ---- 地形（Miyamoto） ----
	std::unique_ptr<TuboEngine::Object3d> terrain_;

	// ---- プレイヤー（Onodera） + ブースター（Tsuboki） ----
	std::unique_ptr<Player> player_;
	std::unique_ptr<PlayerBooster> booster_;

	// ---- ボス（Nagai） ----
	std::unique_ptr<Boss> boss_;

	// ---- 攻撃予兆（Satou） ----
	BossHit::Warning warning_;
	BossHit::WarningRenderer warningRenderer_;
	int   warnType_ = 0;            // 0:円 1:帯 2:扇
	int   warnFanIdx_ = 3;          // 扇の角度プリセット（初期は 90°）
	float warnTelegraph_ = 2.0f;    // 広がりきるまでの秒数
	float warnHitSec_ = 0.15f;      // 判定が出ている秒数
	float warnDamage_ = 20.0f;      // 当たったときのダメージ
	bool  warnLastHit_ = false;

	// ---- レティクル（Tsuboki）。出力配分ゲージ付き、ロックオン中はボスへ寄る ----
	Reticle reticle_;
	float lockOnAimHeight_ = 0.0f; // ロックオン時に狙う高さ（ボスの中心からの距離）

	// ---- ステージ・調整値 ----
	float stageRadius_ = 20.0f;   // ボスの攻撃範囲 / プレイヤーの移動範囲（半径）
	float playerRadius_ = 1.0f;   // プレイヤーの当たり判定の半径（block は 2x2x2）
	float lastDamage_ = 0.0f;     // 直近に減った HP（シールドで吸収した分を除く）

	// ---- 装備（Onodera のシールド）。EquipmentManager はシングルトンなので Finalize で片付ける ----
	EquipmentData equipmentData_{};
	std::unique_ptr<EquipmentDataJson> equipmentDataJson_;

	// ---- ゲームループ ----
	static inline bool sLoopEnabled_ = true;      // false: 勝敗が付いてもリザルトへ進まない（確認用）
	static inline bool sLoopSettingLoaded_ = false;
	std::unique_ptr<FadeScreen> fadeScreen_;      // 入場フェードイン＋退場フェードアウト
	bool isFinishing_ = false;                    // 勝敗が付いて終了処理中
	ResultScene::Outcome outcome_ = ResultScene::Outcome::Lose;
	float finishTimer_ = 0.0f;                    // 勝敗が付いてからの経過（秒）
	float finishDelaySec_ = 1.5f;                 // 勝敗が付いてからフェードアウトを始めるまで（やられた様子を見せる）
	bool fadeStarted_ = false;
};
