#pragma once
#include "IScene.h"
#include "Camera.h"
#include "UniversalCamera.h"
#include "Object3d.h"
#include "Player/Player.h"
#include "Player/PlayerBooster.h"
#include "Player/PlayerMech.h"
#include "../../Boss/Boss.h"
#include "BossWarning.h"
#include "BossWarningRenderer.h"
#include "ui/Reticle.h"
#include "Player/Equipment/EquipmentDataJson.h"
#include "../Result/ResultScene.h"
#include "FadeScreen.h"
#include "BossIntro.h"
#include "GameTitle.h"
#include "GameTutorial.h"
#include "PlayerDefeat.h"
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
//  流れ: タイトル（GameTitle）→ チュートリアル（GameTutorial）→ 登場演出（BossIntro）→ 戦闘 → ResultScene → このシーンのタイトル
//   - タイトル  : 停止中のボスの周りをカメラが回る。自機は動かせないが、1〜4 の長押しで配分を試せる。
//                 Enter / Space / A / START で決定 → 暗転してチュートリアルへ
//                 （チュートリアルを OFF にしたときは、カメラが真上へ上がって、そのまま登場演出の C2 へ）
//   - チュートリアル: シーンは切り替えず、このステージのまま TutorialScene と同じステップを行う。
//                 ボスはゆっくり・倒れない、自機も倒れない。完了して決定 → 暗転して、元の位置に戻って登場演出へ
//                 ESC（パッドは BACK）でいつでも飛ばせる（同じく暗転して登場演出へ）
//   - 登場演出  : 演出中は自機の操作とボスの攻撃を止め、終わってから少し待ってボスが攻撃を始める
//   - 配分リング: 決定でフェードアウトし、演出中は出さない。操作を始めたらフェードインする
//  ImGui の「Game」ウィンドウでタイトル・演出の ON/OFF・やり直しができる。
//
//  ゲームループ: 自機の HP が 0 → 敗北 / ボス撃破 → 勝利 で ResultScene へ進み、そこからこのシーン（タイトル）へ戻る。
//  敗北のときは、その場で止まって倒された演出（PlayerDefeat：爆発・崩れ落ちる・DEFEATED）を見せてから進む。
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

	// 次にこのシーンに入ったとき、タイトルを出さずにボスの登場演出から始める（TutorialScene を終えて戻るとき）
	static void RequestIntroOnEnter() { sStartWithIntro_ = true; }

private:
	// プレイヤーをステージの円の内側に収める
	void ClampPlayerToStage();
	// ボスの攻撃が当たったとき（シールド配分で軽減してから HP を減らす）
	void OnBossHit(float damage);
	// 予兆のテスト（Satou）。ボス中心から自機へ向けた形状で発動し、判定が出た瞬間に当たっていればダメージ
	void UpdateWarning(float dt);
	// タイトル画面を始める（ボスの攻撃を止め、配分リングをタイトルの位置へ）
	void EnterTitle();
	// タイトルで決定してから、カメラを引き継いで登場演出を始める
	void StartIntroFromTitle();
	// ボスの登場演出を最初から再生する（ボスの攻撃は演出が終わるまで止める）
	void StartIntro();
	// チュートリアルを始める（暗転中に呼ぶ。カメラを追従に戻し、ボスをゆっくり・倒れないようにする）
	void StartTutorial();
	// チュートリアルをやめて、ボスの速さ・倒れない設定を元に戻す（チュートリアル中でなければ何もしない）
	void EndTutorial();
	// 自機を最初の位置・HP に戻す
	void ResetPlayer();
	// 暗転してから切り替える（真っ黒になったら action を実行してフェードイン。UpdateGameEnd）
	enum class FadeAction { None, ToTutorial, ToIntro };
	void BeginFadeAction(FadeAction action);
	// 配分リングを戦闘中の位置・大きさに戻す（濃さは 0 から、操作開始でフェードイン）
	void ResetReticleForBattle();
	// 配分リングの位置・濃さ・強調を入れて更新する（カメラ更新後）
	void UpdateReticle(float dt, bool controlLocked);
	// 演出が終わってから、少し待ってボスの攻撃を始める
	void UpdateBossStart(float dt);
	// 平行光源（太陽）と地面の反射の設定を反映する。平行光源は全 Object3d で共有なので、退場時に元へ戻す
	void ApplyLight();

	// ---- ゲームループ ----
	// 勝敗を確認し、付いていれば終了処理を始める（ループ OFF のときは何もしない）
	void CheckGameEnd();
	// 自機が倒された瞬間：その場で止めて、倒された演出（PlayerDefeat）を始める
	void StartDefeat();
	// 倒された演出をやめて、自機の見た目・時間の速さを元に戻す
	void ResetDefeat();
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
	PlayerMech playerMech_; // プレイヤー機の見た目（読めたら block の代わりに描く）

	// ---- ボス（Nagai） ----
	std::unique_ptr<Boss> boss_;

	// ---- 流れ ----
	enum class Flow { Title, Tutorial, Intro, Battle };
	Flow flow_ = Flow::Battle;

	// ---- BGM（Resources/Audio/ のファイル名。シーン開始＝タイトルから鳴らし、リザルトへ移るとき・Finalize で止める）----
	static constexpr const char* kGameBgm = "game.wav";

	// ---- タイトル（このシーンの中のタイトル画面）----
	GameTitle title_;
	static inline bool sTitleEnabled_ = true; // false: シーン開始時にタイトルを出さない（確認用）
	// 流れ：タイトル → チュートリアル（このシーンの中）→ 登場演出 → 戦闘
	//   true：タイトルで決定したら、暗転してこのステージのままチュートリアルへ。完了したら登場演出へ
	//   false：タイトルからそのまま登場演出へ（チュートリアルを飛ばす。確認用）
	static inline bool sTutorialAfterTitle_ = true;
	static inline bool sStartWithIntro_ = false; // RequestIntroOnEnter（1 回だけ）

	// ---- チュートリアル（このシーンの中）----
	GameTutorial tutorial_;

	// ---- 自機が倒されたときの演出（止まる → 爆発・崩れ落ちる → DEFEATED → リザルト）----
	PlayerDefeat defeat_;
	float tutorialBossSpeed_ = 0.6f; // チュートリアル中のボスの速さの倍率
	FadeAction fadeAction_ = FadeAction::None; // 暗転したら行う切り替え
	TuboEngine::Math::Vector3 playerStartPos_ = {0.0f, 0.0f, 0.0f}; // 自機の最初の位置（登場演出の前に戻す）

	// ---- ボスの登場演出 ----
	BossIntro intro_;
	static inline bool sIntroEnabled_ = true; // false: シーン開始時に演出を再生しない（確認用）
	bool waitingBossStart_ = false;           // 演出が終わってボスが攻撃を始めるのを待っている
	float bossStartTimer_ = 0.0f;             // 操作開始からの経過（秒）
	float bossStartDelaySec_ = 1.5f;          // 操作開始からボスが攻撃を始めるまで（いきなり当たらないように）

	// ---- ライト（平行光源＝太陽） ----
	// 真下向き（エンジンの初期値）だと、真上から見たとき地面の照り返しがボスに重なるので斜めから当てる
	TuboEngine::Math::Vector3 sunDirection_ = {-0.6f, -1.0f, 0.6f}; // 光の進む向き（ApplyLight で正規化）
	float sunIntensity_ = 1.1f;
	bool terrainSpecular_ = false; // 地面の照り返し（Phong の鏡面反射）を出すか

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
	TuboEngine::Math::Vector2 reticleHome_ = {640.0f, 360.0f}; // 戦闘中の中心（Reticle.json の Center）
	float hudAlpha_ = 1.0f;        // 戦闘中の配分リングの濃さ（演出中は 0、操作開始でフェードイン）
	float hudFadeInSec_ = 0.5f;    // 配分リングのフェードイン（秒）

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

	std::vector<std::unique_ptr<TuboEngine::Object3d>> pillars_;

	// 柱の設置設定
	int virticalPillarCount_ = 3; // 垂直方向の柱の数
	int horizontalPillarCount_ = 3; // 水平方向の柱の数
	float pillarSpacing_ = 20.0f; // 柱の間隔
	TuboEngine::Math::Vector3 centerPosition_ = { 0.0f, 0.0f, 0.0f }; // 中心位置
};
