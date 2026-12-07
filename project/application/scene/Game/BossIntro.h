#pragma once
#include "Vector3.h"
#include "Vector4.h"
#include <cstdint>

namespace TuboEngine {
class UniversalCamera;
class TextObject;
}
class Boss;

// =============================================================================
//  BossIntro
//  ボスの登場演出（絵コンテ v0.1）。合計およそ 5.4 秒、決定入力でスキップできる。
//    C1 0.0-0.8  真上から頭上を映す。ボスは起動前で暗い
//    C2 0.8-3.0  ボスを中心に 1.5 回転しながら降りる。ボスの色が点いていく（起動）
//    C3 3.0-3.6  正面・少し見上げる位置で止まって間を置く
//    C4 3.6-4.6  リアクション：のけぞって吠える → 叩きつけて着地（発光・衝撃の輪・カメラの揺れ）
//    C5 4.6-5.4  自機の後ろ（追従・ボスにロックオン）へ戻り「MISSION START」
//    C6 5.4-     操作開始（ボスの攻撃開始を遅らせるのは GameScene 側）
//
//  ・カメラは演出中だけ UniversalCamera::SetManualView で直接動かし、C5 で ReleaseManual して追従へ戻す。
//  ・ボスの機体モデルは、モデルのアニメーションで動かす（Boss::SetModelOverride / SetModelGlow）
//      C1-C2 Recovery の姿勢で止める（うなだれて停止中）→ C2 の終わりに Idle へ（顔を上げて起動）
//      C4    Bomb_Telegraph を速回し（浮き上がってのけぞる）→ Bomb_Attack（叩きつけ。0.15 秒で着地）
//    モデルが読めなかったとき（block）は、Boss::SetHeight で 沈む → 跳ねる → 着地 を作る
//  ・色・向きは Boss::SetColor / SetFacingAngle で動かす。演出中はボスの攻撃を止めておくこと
//    （GameScene で Boss::SetAutoAttack(false)）。
//  ・テロップは Resources/Text/BossIntro.json の「intro_mission_start」。
// =============================================================================
class BossIntro {
public:
	// 調整値（ImGui で調整できる。長さの単位は m）。ボスの機体（高さ 7m）に合わせてある
	struct Params {
		float topHeight = 28.0f;   // C1 のカメラの高さ
		float startRadius = 0.5f;  // C1 のカメラのボスからの水平距離（0 だと真下を向く向きが決まらないので少しずらす）
		float endRadius = 14.0f;   // C2 終わり〜C4 のカメラのボスからの水平距離
		float endHeight = 1.2f;    // C2 終わり〜C4 のカメラの高さ（ボスを少し見上げる）
		float lookHeight = 4.0f;   // 注視点の高さ（ボスの足元から）
		float turns = 1.5f;        // C2 で回る回数
		float fovDeg = 45.0f;      // 演出中の画角
		float sinkDepth = 0.3f;    // C4 で沈む深さ
		float jumpHeight = 1.3f;   // C4 で跳ねる高さ
		float shake = 0.7f;        // 着地のカメラの揺れ（0〜1）
		float returnTime = 0.8f;   // C5 で追従へ戻るまでの時間（秒）
		float skipInputDelay = 0.3f; // 始まってからスキップを受け付けるまで（秒）
	};

	// レイアウト（テロップ）を読み込む。シーンの Initialize で一度呼ぶ
	void Initialize(TuboEngine::UniversalCamera* camera, Boss* boss);

	// 演出を最初から始める。frontPosition はボスの正面にしたい位置（自機の位置）
	void Start(const TuboEngine::Math::Vector3& frontPosition);

	// タイトル画面から続けて始める（タイトル画面の絵コンテ T4b）
	//   C1 は真上で止まる代わりに、今のカメラ（eye / lookAt / fovDeg）から真上へ上がる
	//   C2 で回る量は「今の角度 → 正面」に合わせて 1〜2 回転にする（見下ろしたまま画面が急に回らないように）
	//   ボスの色・光は、タイトルの停止中の色（fromColor / fromGlow）から点いていく
	void StartFromTitle(const TuboEngine::Math::Vector3& frontPosition, const TuboEngine::Math::Vector3& eye,
	                    const TuboEngine::Math::Vector3& lookAt, float fovDeg, const TuboEngine::Math::Vector4& fromColor, float fromGlow);

	// 毎フレーム呼ぶ（Boss::Update と UniversalCamera::Update の前）
	void Update(float deltaTime);

	// C5 へ飛ばす（カメラを戻してテロップを出す）
	void Skip();

	// 演出が動いているか（テロップが消えるまで）
	bool IsPlaying() const { return playing_; }
	// 自機の操作・ボスの行動を止めておく間か（C1〜C5）
	bool IsControlLocked() const;
	// レティクルなどの HUD を出してよいか（C5 から）
	bool IsHudVisible() const;
	// 今のカットの番号（1〜6、再生していなければ 0）
	int GetCutNumber() const;
	float GetTime() const { return time_; }

	Params& GetParams() { return params_; }
	void DrawImGui();

private:
	void UpdateCamera();
	void UpdateBoss();
	void UpdateBossModel(); // 機体モデル（アニメーションで動かす）
	void UpdateBossBlock(); // block（高さで動かす）
	// モデルを外から動かすのをやめて Idle に戻す
	void ReleaseBossModel(float blendTime);
	void UpdateShockRing();
	void UpdateText();
	void RefreshTextRef();
	// C5 に入ったときの処理（カメラを追従へ戻す。スキップでも呼ぶ）
	void EnterReturn();
	// 決定入力（Enter / Space / A / START）
	static bool TriggerSkipInput();

private:
	TuboEngine::UniversalCamera* camera_ = nullptr;
	Boss* boss_ = nullptr;
	Params params_{};

	bool playing_ = false;
	float time_ = 0.0f;
	float frontAngle_ = 0.0f;   // ボスから見た正面の方向（Boss::SetFacingAngle と同じ角度）
	bool returned_ = false;     // C5 に入った（ReleaseManual 済み）
	bool landed_ = false;       // C4 の着地（揺れ）を済ませた
	bool modelReleased_ = true; // ボスのモデルを Idle に戻した

	// タイトル画面から始めたとき（StartFromTitle）
	bool fromTitle_ = false;
	TuboEngine::Math::Vector3 fromEye_{};
	TuboEngine::Math::Vector3 fromLookAt_{};
	float fromFovDeg_ = 45.0f;
	float startAngle_ = 0.0f; // C1・C2 の始まりの角度
	TuboEngine::Math::Vector4 darkColor_ = {0.12f, 0.13f, 0.16f, 1.0f}; // 起動前の色
	float glowOff_ = 0.05f;   // 起動前の光

	TuboEngine::TextObject* missionText_ = nullptr;
	TuboEngine::Math::Vector4 missionColor_ = {1.0f, 1.0f, 1.0f, 1.0f}; // JSON の色
	uint32_t textRevision_ = 0;
};
