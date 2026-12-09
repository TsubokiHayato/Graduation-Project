#include "GameTutorial.h"
#include "Player/MeleeFeature.h"
#include "Player/Player.h"
#include "../../Boss/Boss.h"
#include "Input.h"
#include "TextManager.h"
#include "TextObject.h"
#include <algorithm>
#include <cmath>
#include <string>
#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

using namespace TuboEngine;

namespace {
// ステップの id（テキストの name「step_<id>_title」「step_<id>_body」に使う。enum Step の並びと対応）
constexpr const char* kStepIds[] = {"move", "melee", "ranged", "power", "shield", "core"};

// ボスが待機に戻ってから、次の全方位爆撃を出すまでの時間（秒）
constexpr float kBossAttackInterval = 1.5f;
// 移動のステップを達成するのに動く距離（m）
constexpr float kMoveDistanceGoal = 15.0f;
// 出力の調整のステップを達成するのに変える配分の量（4 部位の差の合計）
constexpr float kEnergyChangeGoal = 30.0f;
// テキストのフェードインの長さ（秒）
constexpr float kTextFadeTime = 0.3f;

// 決定入力（Enter / A ボタン / START）のトリガー
bool TriggerDecide() {
	Input* in = Input::GetInstance();
	bool decide = in->TriggerKey(DIK_RETURN) || in->TriggerKey(DIK_NUMPADENTER);
	XINPUT_STATE cur{}, prev{};
	if (in->GetJoystickState(0, cur) && in->GetJoystickStatePrevious(0, prev)) {
		auto trigger = [&](WORD mask) { return (cur.Gamepad.wButtons & mask) && !(prev.Gamepad.wButtons & mask); };
		if (trigger(XINPUT_GAMEPAD_A) || trigger(XINPUT_GAMEPAD_START)) {
			decide = true;
		}
	}
	return decide;
}

// スキップ入力（ESC / パッドの BACK）のトリガー
bool TriggerSkip() {
	Input* in = Input::GetInstance();
	if (in->TriggerKey(DIK_ESCAPE)) {
		return true;
	}
	XINPUT_STATE cur{}, prev{};
	if (in->GetJoystickState(0, cur) && in->GetJoystickStatePrevious(0, prev)) {
		return (cur.Gamepad.wButtons & XINPUT_GAMEPAD_BACK) && !(prev.Gamepad.wButtons & XINPUT_GAMEPAD_BACK);
	}
	return false;
}
} // namespace

// =============================================================================
//  初期化・開始・終了
// =============================================================================
void GameTutorial::Initialize(Player* player, Boss* boss) {
	player_ = player;
	boss_ = boss;
	active_ = false;
	finished_ = false;
	step_ = kStepMove;
	RefreshTextRefs();
	UpdateTextVisual(); // 始まるまでは文字を隠しておく
}

void GameTutorial::Start() {
	active_ = true;
	finished_ = false;
	skipped_ = false;
	EnterStep(kStepMove);
}

void GameTutorial::Stop() {
	active_ = false;
	finished_ = false;
	skipped_ = false;
	UpdateTextVisual();
}

// =============================================================================
//  更新
// =============================================================================
void GameTutorial::Update(float deltaTime, bool acceptInput) {
	// ImGui の TextManager パネルでレイアウトを読み込み直したら、テキストを取り直す
	if (!textRefsLoaded_ || TextManager::GetInstance()->GetLayoutRevision() != textRevision_) {
		RefreshTextRefs();
	}
	if (!active_) {
		UpdateTextVisual();
		return;
	}
	stepTimer_ += deltaTime;
	UpdateBossForStep(deltaTime);

	if (acceptInput && !finished_ && TriggerSkip()) {
		// ESC でチュートリアルを飛ばす → 登場演出へ（GameScene が見る）
		finished_ = true;
		skipped_ = true;
	}
	if (acceptInput && !finished_) {
		UpdateStepProgress();
		if (step_ < kStepCount) {
			// 達成したら次へ。Enter キーはどのステップでも「次へ」（仮）
			if (IsStepCompleted(step_) || Input::GetInstance()->TriggerKey(DIK_RETURN)) {
				EnterStep(NextStep(step_, +1));
			}
		} else if (stepTimer_ >= kTextFadeTime && TriggerDecide()) {
			// 完了の表示中に決定 → 登場演出へ（GameScene が見る）
			finished_ = true;
		}
	}
	UpdateTextVisual();
}

void GameTutorial::NotifyRangedHit(bool core, bool bossRecovering) {
	if (!active_) {
		return;
	}
	rangedHit_ = true;
	if (core && bossRecovering) {
		coreHitInRecovery_ = true;
	}
}

void GameTutorial::NotifyPlayerHit(bool shieldAbsorbedAll) {
	if (active_ && shieldAbsorbedAll && step_ == kStepShieldGuard) {
		shieldGuarded_ = true;
	}
}

// =============================================================================
//  進行
// =============================================================================
int GameTutorial::NextStep(int step, int direction) {
	int next = step + direction;
	// 近距離攻撃を止めている間は、そのステップを飛ばす（MeleeFeature.h）
	if (next == kStepMelee && !kMeleeEnabled) {
		next += direction;
	}
	return std::clamp(next, 0, static_cast<int>(kStepComplete));
}

void GameTutorial::EnterStep(int step) {
	if (step == kStepMelee && !kMeleeEnabled) {
		step = kStepRanged;
	}
	step_ = std::clamp(step, 0, static_cast<int>(kStepComplete));
	stepTimer_ = 0.0f;

	// 判定用の値をリセット
	movedDistance_ = 0.0f;
	lastPlayerPos_ = player_->GetPlayerObject()->GetPosition();
	energyAtStepStart_ = player_->GetEnergyOutput()->GetEnergyData();
	energyChanged_ = 0.0f;
	shieldGuarded_ = false;
	rangedHit_ = false;
	coreHitInRecovery_ = false;
	bossIdleTimer_ = 0.0f;

	// 防御・弱点のステップ以外では、ボスは攻撃しない（出している攻撃も止めて待機に戻す）
	if (!IsBossAttackStep(step_)) {
		boss_->StopAttack();
	}
}

bool GameTutorial::HasRealCheck(int step) {
	return step == kStepMove || step == kStepRanged || step == kStepPowerLever || step == kStepShieldGuard || step == kStepCoreAttack;
}

void GameTutorial::UpdateStepProgress() {
	// 移動：XZ 平面で動いた距離を足していく
	const Math::Vector3 pos = player_->GetPlayerObject()->GetPosition();
	const float dx = pos.x - lastPlayerPos_.x;
	const float dz = pos.z - lastPlayerPos_.z;
	movedDistance_ += std::sqrt(dx * dx + dz * dz);
	lastPlayerPos_ = pos;

	// 出力の調整：ステップが始まったときの配分から、4 部位をどれだけ変えたか
	const PlayerEnergyData& now = player_->GetEnergyOutput()->GetEnergyData();
	energyChanged_ = std::abs(now.shield - energyAtStepStart_.shield) + std::abs(now.fight - energyAtStepStart_.fight) +
	                 std::abs(now.beam - energyAtStepStart_.beam) + std::abs(now.booster - energyAtStepStart_.booster);
}

bool GameTutorial::IsStepCompleted(int step) const {
	switch (step) {
	case kStepMove:
		// ボスの周りを動き回った
		return movedDistance_ >= kMoveDistanceGoal;
	case kStepMelee:
		// 案：近距離攻撃がボスに当たった（弾かれてもよい）。今は Enter キーで進む
		return false;
	case kStepRanged:
		// 遠距離攻撃（ビーム）がボスに当たった
		return rangedHit_;
	case kStepPowerLever:
		// 出力の配分を一定以上変えた
		return energyChanged_ >= kEnergyChangeGoal;
	case kStepShieldGuard:
		// 全方位爆撃をシールドだけで受けきり、ボスが硬直に入った（そのまま弱点のステップへつなげる）
		return shieldGuarded_ && boss_->IsRecovering();
	case kStepCoreAttack:
		// ボスの硬直中に、背中のコアへビームが当たった
		return coreHitInRecovery_;
	default:
		return false;
	}
}

void GameTutorial::UpdateBossForStep(float deltaTime) {
	if (!IsBossAttackStep(step_)) {
		return;
	}
	// 待機に戻ったら、少し間をあけて全方位爆撃を出す（防御の練習と、その後の硬直で弱点を狙う練習をくり返せるように）
	if (!boss_->IsIdle()) {
		bossIdleTimer_ = 0.0f;
		return;
	}
	bossIdleTimer_ += deltaTime;
	if (bossIdleTimer_ >= kBossAttackInterval) {
		boss_->RequestAttack(Boss::AttackType::OmniBomb);
		bossIdleTimer_ = 0.0f;
	}
}

// =============================================================================
//  テキスト
// =============================================================================
void GameTutorial::RefreshTextRefs() {
	TextManager* tm = TextManager::GetInstance();
	auto fetch = [tm](const std::string& name) {
		TextRef ref;
		ref.text = tm->GetTextByName(name);
		if (ref.text) {
			ref.baseColor = ref.text->GetColor();
		}
		return ref;
	};
	for (int i = 0; i < kStepCount; ++i) {
		stepTitles_[i] = fetch(std::string("step_") + kStepIds[i] + "_title");
		stepBodies_[i] = fetch(std::string("step_") + kStepIds[i] + "_body");
	}
	label_ = fetch("tutorial_label");
	skip_ = fetch("tutorial_skip");
	hint_ = fetch("hint");
	completeTitle_ = fetch("complete_title");
	completeBody_ = fetch("complete_body");
	textRevision_ = tm->GetLayoutRevision();
	textRefsLoaded_ = true;
}

void GameTutorial::UpdateTextVisual() {
	const float fade = std::clamp(stepTimer_ / kTextFadeTime, 0.0f, 1.0f);

	// visible なら JSON の色で表示（切り替え直後はフェードイン）、そうでなければ透明にする
	auto show = [](TextRef& ref, bool visible, float alpha) {
		if (!ref.text) {
			return;
		}
		Math::Vector4 color = ref.baseColor;
		color.w = visible ? ref.baseColor.w * alpha : 0.0f;
		ref.text->SetColor(color);
	};

	const bool complete = step_ >= kStepCount;
	for (int i = 0; i < kStepCount; ++i) {
		show(stepTitles_[i], active_ && i == step_, fade);
		show(stepBodies_[i], active_ && i == step_, fade);
	}
	show(label_, active_ && !complete, 1.0f);
	// 「ESC でスキップ」：チュートリアル中はずっと出す（完了の表示中・飛ばした後は消す）
	show(skip_, active_ && !complete && !finished_, 1.0f);
	// 「Enter で次へ」は判定がまだ無いステップだけ、ゆっくり明滅させて出す
	show(hint_, active_ && !complete && !HasRealCheck(step_), 0.55f + 0.45f * std::sin(stepTimer_ * 3.0f));
	show(completeTitle_, active_ && complete, fade);
	show(completeBody_, active_ && complete, fade);
}

// =============================================================================
//  ImGui
// =============================================================================
void GameTutorial::DrawImGui() {
#ifdef USE_IMGUI
	static const char* kStepNames[] = {"1. 移動", "2. 近距離攻撃", "3. 遠距離攻撃", "4. 出力の調整", "5. シールドで防御", "6. 弱点を攻撃", "完了"};
	if (!active_) {
		ImGui::TextDisabled("チュートリアル中ではありません");
		return;
	}
	ImGui::Text("Step : %s", kStepNames[step_]);
	switch (step_) {
	case kStepMove:
		ImGui::Text("移動した距離 : %.1f / %.1f m", movedDistance_, kMoveDistanceGoal);
		break;
	case kStepRanged:
		ImGui::Text("ビームが当たった : %s", rangedHit_ ? "YES" : "NO");
		break;
	case kStepPowerLever:
		ImGui::Text("配分を変えた量 : %.1f / %.1f", energyChanged_, kEnergyChangeGoal);
		break;
	case kStepShieldGuard:
		ImGui::Text("シールドで受けきった : %s", shieldGuarded_ ? "YES（硬直に入ったら次へ）" : "NO");
		break;
	case kStepCoreAttack:
		ImGui::Text("硬直中にコアへ当たった : %s", coreHitInRecovery_ ? "YES" : "NO");
		break;
	case kStepMelee:
		ImGui::TextDisabled("達成の判定は仮：Enter キーで次へ");
		break;
	default:
		break;
	}
	if (ImGui::Button("< 前へ") && step_ > 0) {
		EnterStep(NextStep(step_, -1));
	}
	ImGui::SameLine();
	if (ImGui::Button("次へ >") && step_ < kStepCount) {
		EnterStep(NextStep(step_, +1));
	}
	ImGui::SameLine();
	if (ImGui::Button("最初のステップから")) {
		EnterStep(kStepMove);
	}
#endif
}
