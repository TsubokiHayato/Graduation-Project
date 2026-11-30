#pragma once
#include "IScene.h"
#include "Camera.h"
#include "Object3d.h"   // 背景スカイボックス
#include "Vector2.h"
#include "FadeScreen.h" // シーン遷移フェード
#include <cstdint>
#include <memory>

namespace TuboEngine {
class TextObject; // 前方宣言（テキストの生ポインタを保持するだけ）
}

// リザルト画面（企画書: 勝敗のみを表示して、タイトルに戻る）
// 勝敗はシーンを切り替える前に ResultScene::SetOutcome() で渡す。
//   例) ResultScene::SetOutcome(ResultScene::Outcome::Win);
//       SceneManager::GetInstance()->ChangeScene(RESULT);
// 決定入力、または一定時間たつとタイトルへ戻る（展示で次の来場者に交代するため）。
// 見た目・配置は Resources/Text/Result.json 側で定義する（文字列と色は勝敗に合わせてコードで入れる）。
class ResultScene : public IScene {
public:
	enum class Outcome { Win, Lose };

	// 次に表示する勝敗を設定する（ChangeScene(RESULT) の前に呼ぶ）
	static void SetOutcome(Outcome outcome) { sOutcome_ = outcome; }
	static Outcome GetOutcome() { return sOutcome_; }

	void Initialize() override;
	void Update() override;
	void Finalize() override;
	void Object3DDraw() override;
	void SpriteDraw() override;
	void ImGuiDraw() override;
	void ParticleDraw() override {}
	TuboEngine::Camera* GetMainCamera() const override { return camera_.get(); }

private:
	// TextManager からテキストを名前で取り直す（レイアウトを読み込み直した時も呼ぶ）
	void RefreshTextRefs();
	// 勝敗に合わせて文字列と色を入れる
	void ApplyOutcomeText();
	// 登場アニメ・明滅を毎フレーム更新する
	void UpdateVisual();
	// 決定入力（Enter/Space/Aボタン/START）のトリガー
	bool TakeDecideInput() const;
	// フェードアウトしてタイトルへ戻る
	void ReturnToTitle();

	// 前のシーンから渡された勝敗（シーンは作り直されるので static で持つ）
	static inline Outcome sOutcome_ = Outcome::Win;

	std::unique_ptr<TuboEngine::Camera> camera_;
	std::unique_ptr<TuboEngine::Object3d> background_; // 背景オブジェクト

	// Result.json からロードしたテキスト（TextManager 所有。ここは参照用の生ポインタ）
	TuboEngine::TextObject* title_ = nullptr; // 「MISSION COMPLETE / FAILED」
	TuboEngine::TextObject* sub_ = nullptr;   // 一言（ボスを撃破した / 機体が大破した）
	TuboEngine::TextObject* hint_ = nullptr;  // 操作ヒント
	TuboEngine::Math::Vector2 titleHome_{};   // タイトル文字の最終位置（登場アニメはここへ寄せる）
	TuboEngine::Math::Vector2 subHome_{};
	// 上のポインタを取った時の TextManager::GetLayoutRevision()。変わったら取り直す
	uint32_t textRevision_ = 0;

	float timer_ = 0.0f;          // シーンに入ってからの経過（秒）
	float autoReturnSec_ = 15.0f; // この秒数たったら自動でタイトルへ戻る（0 以下で無効）
	float inputDelaySec_ = 1.0f;  // 入った直後の誤操作で飛ばさないよう、決定を受け付けない時間

	std::unique_ptr<FadeScreen> fadeScreen_; // 入場フェードイン＋退場フェードアウト
	int pendingScene_ = -1;                  // フェードアウト完了後に切り替える先(-1=無し)
};
