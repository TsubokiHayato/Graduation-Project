#pragma once
#include "Vector3.h"
#include "Vector4.h"
#include <cstdint>
#include <memory>

namespace TuboEngine {
class Camera;
class Sprite;
class TextObject;
}
class BossFxRenderer;

// =============================================================================
//  PlayerDefeat
//  自機が倒されたときの演出（GameScene が自機の HP が 0 になった瞬間に Start する）。
//    0 秒        : ヒットストップ（一瞬止まる）＋ 大きな爆発の光 ＋ 画面が赤く光る ＋ カメラが揺れる（揺れは GameScene）
//    〜 slowTime : スローから元の速さへ戻る（Time::SetTimeScale）。小さな爆発が続き、火花が飛ぶ
//    fallDelay〜 : 機体が前へ崩れ落ち（バウンドして止まる）、目・発光部がちらついて消え、色が暗くなる
//    textDelay〜 : 「DEFEATED」がドンと出る。画面がだんだん暗くなる
//    resultDelay : IsReadyForResult() が true → GameScene がフェードアウトしてリザルトへ
//
//  ・時間は実時間（Time::UnscaledDeltaTime）で進む。爆発・火花だけはスローに合わせてゲームの時間で動く
//  ・機体の傾き・沈み・発光・色は Get* で返し、GameScene が PlayerMech（MechModel）に入れる
//  ・文字は Resources/Text/Game.json の defeat_title / defeat_sub（TextManager の ImGui で調整して Save できる）
// =============================================================================
class PlayerDefeat {
public:
	struct Params {
		// ---- 時間の流れ（実時間・秒）----
		float hitStopTime = 0.12f;  // 一瞬止まる時間
		float hitStopScale = 0.03f; // 止まっている間の速さ
		float slowTime = 1.4f;      // スローから元の速さへ戻るまで
		float slowScale = 0.25f;    // スローの始めの速さ
		// ---- 機体 ----
		float fallDelay = 0.35f;    // 崩れ始める
		float fallTime = 0.9f;      // 倒れきるまで
		float fallPitchDeg = 78.0f; // 前へ倒れる角度
		float sinkDepth = 0.25f;    // 沈む深さ（m）
		float glowOffTime = 1.2f;   // 発光がちらついて消えるまで
		TuboEngine::Math::Vector4 deadTint = {0.38f, 0.36f, 0.36f, 1.0f}; // 倒れた後の色（暗く）
		// ---- 爆発 ----
		float bodyHeight = 1.3f;    // 爆発の中心の高さ（足元から）
		float flashRadius = 4.5f;   // 最初の大きな光の大きさ
		float flashLife = 0.45f;    // 最初の光が消えるまで（ゲーム時間）
		int popCount = 6;           // 続けて起きる小さな爆発の数
		float popInterval = 0.16f;  // 小さな爆発の間隔（ゲーム時間）
		float popRadius = 1.6f;
		float popLife = 0.35f;
		float popSpread = 1.0f;     // 小さな爆発の散らばり（m）
		int sparkCount = 22;        // 火花の数
		float sparkSpeed = 9.0f;    // 火花の速さ（m/秒）
		float sparkLife = 0.9f;
		float sparkGravity = 14.0f;
		float burnRadius = 0.7f;    // 倒れた後にくすぶる火の大きさ
		// ---- 画面 ----
		float shake = 1.0f;          // カメラの揺れ（GameScene が Start のときに入れる）
		float redFlashAlpha = 0.45f; // 画面が赤く光る濃さ
		float redFlashTime = 0.7f;
		float darkenDelay = 1.0f;    // 画面が暗くなり始める
		float darkenTime = 1.6f;
		float darkenAlpha = 0.45f;
		// ---- 文字 ----
		float textDelay = 0.9f;      // 「DEFEATED」が出る
		float textInTime = 0.35f;
		float textStartScale = 1.8f; // 大きく出て縮む
		float subDelay = 1.3f;       // 下の一言が出る
		float subInTime = 0.5f;
		// ---- 終わり ----
		float resultDelay = 3.4f;    // ここまで見せてからリザルトへ（実時間）
	};

	PlayerDefeat();
	~PlayerDefeat();

	void Initialize(TuboEngine::Camera* camera);
	// 倒された瞬間に呼ぶ（footPosition は自機の足元）
	void Start(const TuboEngine::Math::Vector3& footPosition);
	// 演出をやめて元に戻す（時間の速さも 1 に戻す）
	void Reset();
	// 毎フレーム呼ぶ（止めている間も呼んで、文字を隠しておく）。unscaledDeltaTime は実時間、deltaTime はゲームの時間
	void Update(float unscaledDeltaTime, float deltaTime);

	bool IsActive() const { return active_; }
	bool IsReadyForResult() const { return active_ && time_ >= params_.resultDelay; }

	// ---- 機体に入れる値 ----
	float GetFallPitch() const;  // 前への傾き（ラジアン）
	float GetSink() const;       // 沈む量（m）
	float GetGlowScale() const;  // 発光の倍率
	TuboEngine::Math::Vector4 GetTint() const;

	// ---- 描画 ----
	void DrawEffects(); // 爆発・火花（ParticleDraw）
	void DrawScreen();  // 赤い光・暗くなる画面（SpriteDraw。文字より奥）
	void DrawImGui();

	Params& GetParams() { return params_; }

private:
	void RefreshTextRefs();
	void UpdateTexts();
	// 0〜1 の疑似乱数（index と salt から決まる）
	static float Hash01(int index, int salt);

private:
	Params params_{};
	bool active_ = false;
	float time_ = 0.0f;   // 倒されてからの実時間
	float fxTime_ = 0.0f; // 倒されてからのゲームの時間（スローの影響を受ける）
	TuboEngine::Math::Vector3 foot_ = {0.0f, 0.0f, 0.0f};

	std::unique_ptr<BossFxRenderer> fx_;
	std::unique_ptr<TuboEngine::Sprite> redSprite_;
	std::unique_ptr<TuboEngine::Sprite> darkSprite_;

	struct TextRef {
		TuboEngine::TextObject* text = nullptr;
		TuboEngine::Math::Vector4 baseColor = {1.0f, 1.0f, 1.0f, 1.0f};
		float baseScale = 1.0f;
	};
	TextRef title_; // 「DEFEATED」
	TextRef sub_;   // 「機体大破」
	uint32_t textRevision_ = 0;
	bool textRefsLoaded_ = false;
};
