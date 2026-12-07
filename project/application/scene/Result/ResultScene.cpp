#include "ResultScene.h"
#include "GameScenes.h"
#include "SceneManager.h"
#include "TextManager.h"
#include "TextObject.h"
#include "Input.h"
#include "audio/AudioManager.h"
#include "Easing.h"
#include "GameTime.h"
#include <algorithm>
#include <cmath>
#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

using namespace TuboEngine;

namespace {
// 勝敗ごとの表示（文字列と色）
struct OutcomeLook {
	const char* title;
	const char* sub;
	Math::Vector4 titleColor;
};
constexpr OutcomeLook kWinLook = {"MISSION COMPLETE", "ボスを撃破した", {1.0f, 0.85f, 0.2f, 1.0f}};
constexpr OutcomeLook kLoseLook = {"MISSION FAILED", "機体が大破した", {1.0f, 0.25f, 0.2f, 1.0f}};

const char* const kLayoutPath = "Resources/Text/Result.json";

// --- 登場アニメのタイミング（秒）---
constexpr float kTitleDur = 0.6f;  // タイトル文字のフェード時間
constexpr float kSubStart = 0.4f;  // 一言が出始める時刻
constexpr float kSubDur = 0.5f;
constexpr float kHintStart = 1.0f; // ヒントが出始める時刻（＝決定を受け付け始める時刻）
constexpr float kHintDur = 0.4f;

const OutcomeLook& CurrentLook() { return ResultScene::GetOutcome() == ResultScene::Outcome::Win ? kWinLook : kLoseLook; }
} // namespace

void ResultScene::Initialize() {
	// タイトルと同じ、斜め上から見る固定カメラ
	camera_ = std::make_unique<TuboEngine::Camera>();
	camera_->SetTranslate({3.64f, 2.73f, 5.32f});
	camera_->setRotation({0.4f, 0.6f + 3.141592f, 0.0f});
	camera_->setScale({1.0f, 1.0f, 1.0f});
	camera_->Update();

	background_ = std::make_unique<TuboEngine::Object3d>();
	background_->Initialize("skyBox/skyBox.obj");

	// 見た目（位置・フォント・大きさ）は JSON で定義。ImGui の TextManager パネルで調整・Save できる
	TextManager::GetInstance()->LoadTextLayout(kLayoutPath);
	RefreshTextRefs();

	timer_ = 0.0f;
	pendingScene_ = -1;
	UpdateVisual(); // 1フレーム目から「まだ出ていない」状態にしておく

	AudioManager::GetInstance()->PlaySe("window_open.mp3");

	fadeScreen_ = std::make_unique<FadeScreen>();
	fadeScreen_->Initialize();
}

void ResultScene::RefreshTextRefs() {
	auto* tm = TextManager::GetInstance();
	// LoadTextLayout でテキストは作り直されるので、古いポインタは使わず名前で引き直す
	title_ = tm->GetTextByName("result_title");
	sub_ = tm->GetTextByName("result_sub");
	hint_ = tm->GetTextByName("result_hint");
	if (title_) { titleHome_ = title_->GetPosition(); }
	if (sub_) { subHome_ = sub_->GetPosition(); }
	textRevision_ = tm->GetLayoutRevision();
	ApplyOutcomeText();
}

void ResultScene::ApplyOutcomeText() {
	const OutcomeLook& look = CurrentLook();
	if (title_) { title_->SetText(look.title); }
	if (sub_) { sub_->SetText(look.sub); }
}

void ResultScene::Update() {
	// ImGui の TextManager パネルでレイアウトを読み込み直した等で、テキストが作り直されていたら取り直す
	if (TextManager::GetInstance()->GetLayoutRevision() != textRevision_) {
		RefreshTextRefs();
	}

	const float dt = Time::DeltaTime();
	timer_ += dt;

	camera_->Update();
	AudioManager::GetInstance()->UpdateFade(dt);

	// 決定、または一定時間でタイトルへ（フェードアウト中は受け付けない）
	if (pendingScene_ < 0) {
		if (timer_ >= inputDelaySec_ && TakeDecideInput()) {
			AudioManager::GetInstance()->PlaySe("decide.mp3");
			ReturnToTitle();
		} else if (autoReturnSec_ > 0.0f && timer_ >= autoReturnSec_) {
			ReturnToTitle();
		}
	}

	UpdateVisual();

	background_->SetCamera(camera_.get());
	background_->Update();

	TextManager::GetInstance()->UpdateAll();

	// フェード進行と、真っ黒になったら実際のシーン切り替え
	fadeScreen_->Update();
	if (pendingScene_ >= 0 && fadeScreen_->IsFadeOuting()) {
		SceneManager::GetInstance()->ChangeScene(pendingScene_);
	}
}

// 登場アニメ: タイトル文字が大きめから縮みながらフェードイン → 一言が下から寄る → ヒントが明滅
void ResultScene::UpdateVisual() {
	const OutcomeLook& look = CurrentLook();

	if (title_) {
		float e = Easing::OutCubic((std::min)(timer_ / kTitleDur, 1.0f));
		title_->SetColor({look.titleColor.x, look.titleColor.y, look.titleColor.z, e});
		title_->SetScale(1.0f + (1.0f - e) * 0.4f);
		title_->SetPosition(titleHome_);
	}

	if (sub_) {
		float e = Easing::OutCubic(std::clamp((timer_ - kSubStart) / kSubDur, 0.0f, 1.0f));
		const Math::Vector4& c = sub_->GetColor();
		sub_->SetColor({c.x, c.y, c.z, e}); // JSON の色を保ちつつアルファだけ動かす
		sub_->SetPosition({subHome_.x, subHome_.y + (1.0f - e) * 20.0f});
	}

	if (hint_) {
		float e = Easing::OutCubic(std::clamp((timer_ - kHintStart) / kHintDur, 0.0f, 1.0f));
		float blink = 0.6f + 0.4f * std::sin(timer_ * 4.0f);
		const Math::Vector4& c = hint_->GetColor();
		hint_->SetColor({c.x, c.y, c.z, e * blink});
	}
}

bool ResultScene::TakeDecideInput() const {
	auto* in = Input::GetInstance();

	bool decide = in->TriggerKey(DIK_RETURN) || in->TriggerKey(DIK_NUMPADENTER) || in->TriggerKey(DIK_SPACE);

	XINPUT_STATE cur{}, prev{};
	if (in->GetJoystickState(0, cur) && in->GetJoystickStatePrevious(0, prev)) {
		auto trigger = [&](WORD mask) { return (cur.Gamepad.wButtons & mask) && !(prev.Gamepad.wButtons & mask); };
		if (trigger(XINPUT_GAMEPAD_A) || trigger(XINPUT_GAMEPAD_START)) { decide = true; }
	}

	return decide;
}

void ResultScene::ReturnToTitle() {
	// タイトル画面は GameScene の中にある（GameScene はタイトルから始まる）。旧 TitleScene は TITLE のまま残してある
	pendingScene_ = GAME;
	fadeScreen_->FadeOut();
}

void ResultScene::Finalize() {
	// リザルトの UI を次シーンへ持ち越さないよう片付ける
	TextManager::GetInstance()->ClearAllTexts();
	TextManager::GetInstance()->ClearAllSprites();
	title_ = nullptr;
	sub_ = nullptr;
	hint_ = nullptr;
}

void ResultScene::Object3DDraw() { background_->Draw(); }

void ResultScene::SpriteDraw() {
	TextManager::GetInstance()->DrawAll();
	fadeScreen_->Draw();
}

void ResultScene::ImGuiDraw() {
#ifdef USE_IMGUI
	ImGui::Begin("Result");
	// ステージからの遷移はまだ無いので、ここで勝敗を切り替えて見た目を確認する
	int outcome = sOutcome_ == Outcome::Win ? 0 : 1;
	bool changed = ImGui::RadioButton("Win", &outcome, 0);
	ImGui::SameLine();
	changed |= ImGui::RadioButton("Lose", &outcome, 1);
	if (changed) {
		sOutcome_ = outcome == 0 ? Outcome::Win : Outcome::Lose;
		ApplyOutcomeText();
	}
	if (ImGui::Button("Replay Intro")) { timer_ = 0.0f; }
	ImGui::SameLine();
	if (ImGui::Button("Return To Title") && pendingScene_ < 0) { ReturnToTitle(); }
	ImGui::DragFloat("Auto Return (s)", &autoReturnSec_, 0.1f, 0.0f, 120.0f, autoReturnSec_ > 0.0f ? "%.1f" : "off");
	ImGui::DragFloat("Input Delay (s)", &inputDelaySec_, 0.05f, 0.0f, 10.0f);
	ImGui::Text("time: %.1f", timer_);
	ImGui::End();
#endif
	TextManager::GetInstance()->DrawImGui();
}
