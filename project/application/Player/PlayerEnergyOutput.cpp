#include "PlayerEnergyOutput.h"
#include "MeleeFeature.h"
#include "SliderInput.h"
#include "Input.h"
#include "GameTime.h"
#include <algorithm>
#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

// =============================================================================
//  Initialize
// =============================================================================
void PlayerEnergyOutput::Initialize(const PlayerEnergyData& energyData) {
    energyData_ = energyData;
    RemoveMeleeOutput();
}

// =============================================================================
//  Update
// =============================================================================
void PlayerEnergyOutput::Update() {
    heldMask_ = 0;
    if (IsSliderControlled()) {
        ApplySliderInput();
    } else if (useKeyHold_) {
        ApplyKeyHoldInput();
    }
    // ImGui で入れた値なども含めて、近距離を止めている間は 0 にしておく
    RemoveMeleeOutput();
}

// =============================================================================
//  近距離攻撃を止めている間（MeleeFeature.h）
// =============================================================================
void PlayerEnergyOutput::RemoveMeleeOutput() {
    if (kMeleeEnabled || energyData_.fight <= 0.0f) {
        return;
    }
    const float fight = energyData_.fight;
    const float others = energyData_.shield + energyData_.beam + energyData_.booster;
    if (others > 0.0001f) {
        const float scale = (others + fight) / others;
        energyData_.shield *= scale;
        energyData_.beam *= scale;
        energyData_.booster *= scale;
    } else {
        energyData_.shield = energyData_.beam = energyData_.booster = fight / 3.0f;
    }
    energyData_.fight = 0.0f;
}

// =============================================================================
//  1〜4 の長押し → エネルギー配分（企画書 v2「1-3. 配分の仮入力（長押し方式）」）
//  1:シールド 2:近距離攻撃 3:遠距離攻撃 4:ブースター
//  1 だけを押し続けると約 0.6 秒でシールド 100%、離すと均等（各 25%）に戻る
// =============================================================================
void PlayerEnergyOutput::ApplyKeyHoldInput() {
    TuboEngine::Input* input = TuboEngine::Input::GetInstance();
    static constexpr BYTE kKeys[4] = {DIK_1, DIK_2, DIK_3, DIK_4};
    for (int i = 0; i < 4; ++i) {
        if (i == 1 && !kMeleeEnabled) {
            continue; // 近距離を止めている間は 2 のキーを使わない
        }
        if (input->PushKey(kKeys[i])) {
            heldMask_ |= 1u << i;
        }
    }
    // 最初に押すまでは、JSON / ImGui で決めた配分のままにしておく
    if (heldMask_ != 0) {
        keyHoldActive_ = true;
    }
    if (!keyHoldActive_) {
        return;
    }

    const float dt = TuboEngine::Time::DeltaTime();
    for (int i = 0; i < 4; ++i) {
        float& v = keyValues_[i];
        if (i == 1 && !kMeleeEnabled) {
            v = 0.0f; // 近距離は 0 のまま（残りの 3 部位で 100%）
            continue;
        }
        if (heldMask_ & (1u << i)) {
            v = (std::min)(v + keyHold_.riseRate * dt, 1.0f);
        } else if (heldMask_ != 0) {
            v = (std::max)(v - keyHold_.fallRate * dt, 0.0f);
        } else if (v < keyHold_.neutral) {
            v = (std::min)(v + keyHold_.returnRate * dt, keyHold_.neutral);
        } else {
            v = (std::max)(v - keyHold_.returnRate * dt, keyHold_.neutral);
        }
    }

    // 配分 ＝ 各値 ÷ 合計（合計が 0 なら 4 等分）
    float sum = 0.0f;
    for (float v : keyValues_) {
        sum += v;
    }
    float rate[4];
    for (int i = 0; i < 4; ++i) {
        rate[i] = sum > 0.0001f ? keyValues_[i] / sum : 0.25f;
    }
    const float maxEnergy = energyData_.maxenergy;
    energyData_.shield = maxEnergy * rate[0];
    energyData_.fight = maxEnergy * rate[1];
    energyData_.beam = maxEnergy * rate[2];
    energyData_.booster = maxEnergy * rate[3];
}

bool PlayerEnergyOutput::IsSliderControlled() const {
    return useSlider_ && TuboEngine::SliderInput::GetInstance()->IsConnected();
}

// =============================================================================
//  スライダー → エネルギー配分（企画書：合計は常に 100%、スライダーの比率で配分）
//  マイコンが送る本数で割り当てが変わる
//    3本（A0, A2, A6）: 0:シールド 1:遠距離攻撃 2:ブースター（近距離は 0%）
//    4本（A0〜A2, A6）: 0:シールド 1:近距離攻撃 2:遠距離攻撃 3:ブースター
//  1本だけ上げる → その部位に 100%。全部同じ高さ → 均等。全部 0 → 均等。
// =============================================================================
void PlayerEnergyOutput::ApplySliderInput() {
    TuboEngine::SliderInput* slider = TuboEngine::SliderInput::GetInstance();

    // 並びは energyData_ と同じ 0:シールド 1:近距離 2:遠距離 3:ブースター
    float rate[4] = {};
    bool active[4] = {true, true, true, true};
    if (slider->GetAxisCount() >= 4) {
        for (int i = 0; i < 4; ++i) {
            rate[i] = slider->Get(i);
        }
    } else {
        rate[0] = slider->Get(0); // A0
        rate[2] = slider->Get(1); // A2
        rate[3] = slider->Get(2); // A6
        active[1] = false;        // 近距離のスライダーが無い
    }
    if (!kMeleeEnabled) {
        active[1] = false; // 近距離を止めている間は使わない
    }

    float sum = 0.0f;
    int activeCount = 0;
    for (int i = 0; i < 4; ++i) {
        if (!active[i]) {
            rate[i] = 0.0f;
            continue;
        }
        sum += rate[i];
        ++activeCount;
    }

    const float maxEnergy = energyData_.maxenergy;
    float* outputs[4] = {&energyData_.shield, &energyData_.fight, &energyData_.beam, &energyData_.booster};
    for (int i = 0; i < 4; ++i) {
        float share = 0.0f;
        if (active[i]) {
            // 全部 0 のときは使える部位で均等に分ける
            share = (sum > 0.0001f) ? rate[i] / sum : 1.0f / static_cast<float>(activeCount);
        }
        *outputs[i] = maxEnergy * share;
    }
}

// =============================================================================
//  ImGui（Debug ビルドのみ）
// =============================================================================
void PlayerEnergyOutput::DrawImGui() {
#ifdef USE_IMGUI
    // =========================================
    // エネルギー配分
    // =========================================
    if (ImGui::CollapsingHeader("エネルギー出力", ImGuiTreeNodeFlags_DefaultOpen)) {
        // =========================================
        // エネルギー合計
        // =========================================
        float totalEnergy = energyData_.shield + energyData_.fight + energyData_.beam + energyData_.booster;

        ImGui::Text("最大エネルギー：%.1f", energyData_.maxenergy);
        ImGui::Text("使用エネルギー：%.1f / %.1f", totalEnergy, energyData_.maxenergy);
        // =========================================
        // エネルギーゲージ
        // =========================================
        ImGui::Separator();
        ImGui::Text("エネルギー配分");
        float maxEnergy = energyData_.maxenergy;

        if (maxEnergy > 0.0f) {
            ImDrawList* drawList = ImGui::GetWindowDrawList();
            ImVec2 pos = ImGui::GetCursorScreenPos();
            float width = ImGui::GetContentRegionAvail().x;
            float height = 24.0f;
            const float values[4] = { energyData_.shield, energyData_.fight, energyData_.beam, energyData_.booster };

            const ImU32 colors[4] = {
                IM_COL32(60, 140, 255, 255),
                IM_COL32(255, 100, 80, 255),
                IM_COL32(255, 190, 50, 255),
                IM_COL32(80, 210, 120, 255)
            };

            float currentX = pos.x;

            for (int i = 0; i < 4; i++) {
                float segmentWidth = width * (values[i] / maxEnergy);
                if (segmentWidth > 0.0f) {
                    drawList->AddRectFilled(ImVec2(currentX, pos.y), ImVec2(currentX + segmentWidth, pos.y + height), colors[i]);
                }
                currentX += segmentWidth;
            }

            // 未使用エネルギー部分
            drawList->AddRect(pos, ImVec2(pos.x + width, pos.y + height), IM_COL32(200, 200, 200, 255));
            ImGui::Dummy(ImVec2(width, height));
        }

        // =========================================
        // 配分表示
        // =========================================   
        ImGui::Separator();
        ImGui::TextColored(ImVec4(0.25f, 0.55f, 1.0f, 1.0f), "シールド：%.1f", energyData_.shield);
        ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.25f, 1.0f), "近距離攻撃：%.1f", energyData_.fight);
        ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.2f, 1.0f), "遠距離攻撃：%.1f", energyData_.beam);
        ImGui::TextColored(ImVec4(0.3f, 0.85f, 0.45f, 1.0f), "ブースター：%.1f", energyData_.booster);
        // =========================================
        // エネルギー入力
        // =========================================
        // =========================================
        // スライダー（マイコン）操作
        // =========================================
        ImGui::Separator();
        ImGui::Checkbox("スライダー入力を使用する（3本：A0 シールド / A2 遠距離 / A6 ブースター）", &useSlider_);
        if (useSlider_) {
            if (TuboEngine::SliderInput::GetInstance()->IsConnected()) {
                ImGui::TextColored(ImVec4(0.3f, 1.0f, 0.3f, 1.0f), "スライダー：接続中（手動入力は無効）");
            } else {
                ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.3f, 1.0f), "スライダー：未接続（手動入力を使用）");
            }
        }

        // =========================================
        // 1〜4 の長押し（スライダーが無いときの仮入力。企画書 v2 1-3）
        // =========================================
        ImGui::Separator();
        if (ImGui::Checkbox("1〜4 の長押しで配分する（1：シールド 2：近距離 3：遠距離 4：ブースター）", &useKeyHold_) && !useKeyHold_) {
            keyHoldActive_ = false;
        }
        if (useKeyHold_) {
            ImGui::Text(keyHoldActive_ ? "長押し：使用中（手動入力は毎フレーム上書きされる）" : "長押し：キーを押すと始まる");
            ImGui::DragFloat("上がる速さ (/秒)", &keyHold_.riseRate, 0.01f, 0.0f, 10.0f);
            ImGui::DragFloat("下がる速さ (/秒)", &keyHold_.fallRate, 0.01f, 0.0f, 10.0f);
            ImGui::DragFloat("戻る値", &keyHold_.neutral, 0.01f, 0.0f, 1.0f);
            ImGui::DragFloat("戻る速さ (/秒)", &keyHold_.returnRate, 0.01f, 0.0f, 10.0f);
            if (keyHoldActive_ && ImGui::Button("長押しをやめて手動入力に戻す")) {
                keyHoldActive_ = false;
            }
        }

        ImGui::Separator();
        ImGui::Text("エネルギー配分の変更");
        // スライダー操作中は手入力しても毎フレーム上書きされるので触れないようにする
        ImGui::BeginDisabled(IsSliderControlled() || (useKeyHold_ && keyHoldActive_));

        // 入力前の値を保存
        float oldShield = energyData_.shield;
        float oldFight = energyData_.fight;
        float oldBeam = energyData_.beam;
        float oldBooster = energyData_.booster;

        // 入力
        bool shieldChanged = ImGui::InputFloat("シールド出力", &energyData_.shield, 0.1f, 1.0f, "%.1f");
        ImGui::BeginDisabled(!kMeleeEnabled);
        bool fightChanged = ImGui::InputFloat(kMeleeEnabled ? "近距離攻撃出力" : "近距離攻撃出力（停止中）", &energyData_.fight, 0.1f, 1.0f, "%.1f");
        ImGui::EndDisabled();
        bool beamChanged = ImGui::InputFloat("遠距離攻撃出力", &energyData_.beam, 0.1f, 1.0f, "%.1f");
        bool boosterChanged = ImGui::InputFloat("ブースター出力", &energyData_.booster, 0.1f, 1.0f, "%.1f");
        // =========================================
        // 合計値のチェック
        // =========================================
        if (shieldChanged || fightChanged || beamChanged || boosterChanged) {
            float newTotal = energyData_.shield + energyData_.fight + energyData_.beam + energyData_.booster;
            // 最大エネルギーを超えた場合は変更を取り消す
            if (newTotal > energyData_.maxenergy) {
                energyData_.shield = oldShield;
                energyData_.fight = oldFight;
                energyData_.beam = oldBeam;
                energyData_.booster = oldBooster;
                ImGui::TextColored(ImVec4(1.0f, 0.2f, 0.2f, 1.0f), "エネルギー上限を超えています！");
            }
        }
        ImGui::EndDisabled();
    }

#endif
}