#pragma once
#include "UniversalCamera.h"
#include "Vector2.h"
#include "Vector3.h"
#include "Vector4.h"
#include <array>
#include <cstdint>

namespace TuboEngine {
class TextObject;
}
class Boss;

// =============================================================================
//  GameTitle
//  GameScene の中のタイトル画面（タイトル画面 絵コンテ v0.2）
//    T1 フェードイン → ロゴ → 配分リング → 「PRESS」の順に出る（黒からのフェードインは GameScene の FadeScreen）
//    T2 待機：停止中のボス（うなだれて暗い。目・コアが寝息のように明滅）の周りをカメラがゆっくり回る。
//             注視点を左へずらして、ボスを画面の右、ロゴと配分リングを左に置く
//    T3 配分を試す：1〜4 の長押し（PlayerEnergyOutput）。押している部位のキー表示を光らせる（GameScene が渡す）
//    T4a 決定（Enter / Space / A / START）：「PRESS」が白く点滅 → ロゴ・案内・配分リングが消える。周回はゆっくり止まる
//         decideTime たったら IsFinished() が true → GameScene が BossIntro::StartFromTitle で T4b（真上へ）へ
//    画面の右下に「ESC 長押しで終了」。ESC / BACK を exitHoldTime 押し続けるとアプリを終了する
//
//  ・カメラは UniversalCamera::SetManualView で直接動かす（イントロへそのまま引き継ぐ）
//  ・文字は Resources/Text/Game.json の title_* （TextManager の ImGui で位置・色を調整して保存できる）
//  ・配分リング（Reticle）の位置・大きさ・濃さは GameScene が GetRing* を見て入れる
// =============================================================================
class GameTitle {
public:
	struct Params {
		// ---- カメラ（周回）----
		float orbitRadius = 27.0f;       // ボスからの水平距離
		float orbitHeight = 7.0f;        // 高さ
		float orbitSpeedDeg = 6.0f;      // 回る速さ（°/秒。6 で 1 周 60 秒）
		float orbitStartDeg = -20.0f;    // 最初の角度（ボスの正面＝自機のいる向きからのずれ）
		float bobHeight = 0.4f;          // 高さのゆれ
		float bobSpeed = 0.5f;           // ゆれの速さ
		float lookHeight = 3.6f;         // 注視点の高さ
		float lookShift = 6.0f;          // 注視点を左へずらす量（ボスを画面の右へ寄せる）
		float fovDeg = 40.0f;
		// ---- ボス（停止中）----
		TuboEngine::Math::Vector4 bossColor = {0.45f, 0.47f, 0.52f, 1.0f}; // 停止中の色（暗め）
		float glowMin = 0.1f;            // 目・コアの光（寝息の暗いとき）
		float glowMax = 0.45f;           //                （明るいとき）
		float breathSpeed = 2.2f;        // 寝息の速さ
		// ---- 文字・リングの出方（秒）----
		float logoDelay = 0.6f;          // ロゴが出始める
		float logoTime = 0.9f;           // ロゴが出きるまで
		float logoSlide = 24.0f;         // ロゴが寄ってくる距離（px）
		float ringDelay = 1.0f;          // 配分リングが出始める
		float ringFadeIn = 0.6f;
		float pressDelay = 1.6f;         // 「PRESS」が出始める
		float pressBlinkSpeed = 3.2f;    // 「PRESS」の明滅の速さ
		float inputDelay = 0.8f;         // 開始を受け付けるまで
		// ---- 決定（T4a）----
		float decideTime = 0.5f;         // 決定からイントロ（真上へ上がる）まで
		float flashTime = 0.3f;          // 「PRESS」が白く点滅する時間
		float uiFadeOut = 0.35f;         // ロゴ・案内が消える時間
		float ringFadeOut = 0.4f;        // 配分リングが消える時間
		// ---- 配分リングの置き場所（タイトル中）----
		TuboEngine::Math::Vector2 ringCenter = {300.0f, 420.0f};
		float ringScale = 0.75f;
		// ---- 終了 ----
		float exitHoldTime = 1.0f;       // ESC / BACK をこの秒数押し続けると終了
	};

	void Initialize(TuboEngine::UniversalCamera* camera, Boss* boss);
	// タイトル画面を始める。frontPosition はボスの正面にしたい位置（自機の位置）
	void Enter(const TuboEngine::Math::Vector3& frontPosition);
	// タイトル画面を終える（文字を隠す）。イントロを始めたら呼ぶ
	void Finish();
	// 毎フレーム呼ぶ（タイトル中でなくても。文字を隠しておくため）。
	// heldPartMask は配分を変えている部位（bit0=シールド, bit1=近距離, bit2=遠距離, bit3=ブースター）
	void Update(float deltaTime, uint32_t heldPartMask);

	bool IsActive() const { return phase_ != Phase::Off; }
	// 決定した（T4a 中）
	bool IsDecided() const { return phase_ == Phase::Decided; }
	// 決定から decideTime たった → イントロへ
	bool IsFinished() const { return phase_ == Phase::Decided && phaseTime_ >= params_.decideTime; }

	// 今のカメラ（イントロへ引き継ぐ）
	const TuboEngine::UniversalCamera::View& GetView() const { return view_; }
	// 今のボスの色・光（イントロはここから点いていく）
	const TuboEngine::Math::Vector4& GetBossColor() const { return params_.bossColor; }
	float GetBossGlow() const { return bossGlow_; }
	// 配分リング（タイトル中の位置・大きさ・濃さ）
	const TuboEngine::Math::Vector2& GetRingCenter() const { return params_.ringCenter; }
	float GetRingScale() const { return params_.ringScale; }
	float GetRingAlpha() const { return ringAlpha_; }

	Params& GetParams() { return params_; }
	void DrawImGui();

private:
	enum class Phase { Off, Idle, Decided };

	void UpdateCamera(float deltaTime);
	void UpdateBoss();
	void UpdateText(uint32_t heldPartMask);
	void UpdateExit(float deltaTime);
	void RefreshTextRefs();
	void HideTexts();
	static bool TriggerDecideInput();
	static bool PushExitInput();

	TuboEngine::UniversalCamera* camera_ = nullptr;
	Boss* boss_ = nullptr;
	Params params_{};

	Phase phase_ = Phase::Off;
	float time_ = 0.0f;      // タイトルに入ってからの経過（秒）
	float phaseTime_ = 0.0f; // 今の Phase に入ってからの経過（秒）
	float frontAngle_ = 0.0f;
	float orbitAngle_ = 0.0f;
	float bossGlow_ = 0.1f;
	float ringAlpha_ = 0.0f;
	float exitHold_ = 0.0f;  // ESC を押し続けている時間（秒）
	TuboEngine::UniversalCamera::View view_{};

	// Game.json のテキスト（TextManager 所有。ここは参照用）。JSON の色・位置を覚えておき、濃さ・位置だけ動かす
	enum TextId { kLogo, kSub, kPress, kAllocHint, kKey1, kKey2, kKey3, kKey4, kExit, kTextCount };
	struct TextRef {
		TuboEngine::TextObject* object = nullptr;
		TuboEngine::Math::Vector4 color{};
		TuboEngine::Math::Vector2 position{};
		float scale = 1.0f;
	};
	std::array<TextRef, kTextCount> texts_{};
	uint32_t textRevision_ = 0;
};
